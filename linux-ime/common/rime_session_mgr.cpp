#include "rime_session_mgr.h"
#include <rime_api.h>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>

namespace fs = std::filesystem;

namespace opime {

RimeSessionMgr& RimeSessionMgr::Instance() {
  static RimeSessionMgr inst;
  return inst;
}

RimeSessionMgr::~RimeSessionMgr() {
  Finalize();
}

void RimeSessionMgr::ResolvePathsLocked(const std::string& custom_shared_dir,
                                        const std::string& custom_user_dir) {
  if (!custom_shared_dir.empty()) {
    shared_dir_ = custom_shared_dir;
  } else if (const char* env_data = std::getenv("OFFLINE_PINYIN_DATA_DIR");
             env_data && *env_data) {
    shared_dir_ = env_data;
  } else if (fs::exists("/usr/share/offline-pinyin/data")) {
    shared_dir_ = "/usr/share/offline-pinyin/data";
  } else if (fs::exists("/usr/local/share/offline-pinyin/data")) {
    shared_dir_ = "/usr/local/share/offline-pinyin/data";
  } else {
    shared_dir_ = "/usr/share/offline-pinyin/data";
  }

  const char* home = std::getenv("HOME");
  std::string home_str = home ? home : "/tmp";

  if (!custom_user_dir.empty()) {
    user_dir_ = custom_user_dir;
  } else if (const char* xdg_data = std::getenv("XDG_DATA_HOME"); xdg_data && *xdg_data) {
    user_dir_ = (fs::path(xdg_data) / "offline-pinyin").string();
  } else {
    user_dir_ = (fs::path(home_str) / ".local" / "share" / "offline-pinyin").string();
  }

  if (const char* xdg_cache = std::getenv("XDG_CACHE_HOME"); xdg_cache && *xdg_cache) {
    log_dir_ = (fs::path(xdg_cache) / "offline-pinyin" / "logs").string();
  } else {
    log_dir_ = (fs::path(home_str) / ".cache" / "offline-pinyin" / "logs").string();
  }

  std::error_code ec;
  fs::create_directories(user_dir_, ec);
  fs::create_directories(log_dir_, ec);
}

void RimeSessionMgr::SeedPrebuiltBuildLocked() {
  std::error_code ec;
  fs::path src_build = fs::path(shared_dir_) / "build";
  fs::path dst_build = fs::path(user_dir_) / "build";
  fs::path src_table = src_build / "mspy.table.bin";
  fs::path dst_table = dst_build / "mspy.table.bin";

  if (!fs::exists(src_table, ec)) return;

  bool need_seed = !fs::exists(dst_table, ec);
  if (!need_seed) {
    auto src_t = fs::last_write_time(src_table, ec);
    auto dst_t = fs::last_write_time(dst_table, ec);
    if (!ec && src_t > dst_t) need_seed = true;
  }
  if (!need_seed) return;

  fs::create_directories(dst_build, ec);
  for (const auto& entry : fs::directory_iterator(src_build, ec)) {
    if (entry.is_regular_file(ec)) {
      fs::copy_file(entry.path(), dst_build / entry.path().filename(),
                    fs::copy_options::overwrite_existing, ec);
    }
  }
}

bool RimeSessionMgr::InitLocked(bool full_deploy) {
  if (!full_deploy) {
    SeedPrebuiltBuildLocked();
  }

  RimeApi* api = rime_get_api();
  if (!api) return false;

  RIME_STRUCT(RimeTraits, traits);
  traits.shared_data_dir = shared_dir_.c_str();
  traits.user_data_dir = user_dir_.c_str();
  traits.log_dir = log_dir_.c_str();
  traits.distribution_name = "OfflinePinyin";
  traits.distribution_code_name = "OfflinePinyin";
  traits.distribution_version = "1.1.1";
  traits.app_name = "rime.offline_pinyin";

  api->setup(&traits);
  api->initialize(&traits);
  if (api->start_maintenance(full_deploy ? True : False)) {
    api->join_maintenance_thread();
  }
  initialized_ = true;
  init_failed_ = false;
  return true;
}

bool RimeSessionMgr::Initialize(bool full_deploy, const std::string& custom_shared_dir,
                                const std::string& custom_user_dir) {
  std::unique_lock<std::mutex> lock(mu_);
  if (initialized_) return true;
  ResolvePathsLocked(custom_shared_dir, custom_user_dir);
  bool ok = InitLocked(full_deploy);
  if (!ok) init_failed_ = true;
  ready_cv_.notify_all();
  return ok;
}

void RimeSessionMgr::StartInitializeAsync(bool full_deploy, const std::string& custom_shared_dir,
                                          const std::string& custom_user_dir) {
  std::unique_lock<std::mutex> lock(mu_);
  if (initialized_ || initializing_) return;
  ResolvePathsLocked(custom_shared_dir, custom_user_dir);
  initializing_ = true;
  init_failed_ = false;
  lock.unlock();

  if (init_thread_.joinable()) {
    init_thread_.join();
  }
  init_thread_ = std::thread([this, full_deploy]() {
    std::unique_lock<std::mutex> lk(mu_);
    bool ok = InitLocked(full_deploy);
    initializing_ = false;
    if (!ok) init_failed_ = true;
    lk.unlock();
    ready_cv_.notify_all();
  });
}

bool RimeSessionMgr::WaitReadyLocked(std::unique_lock<std::mutex>& lock, uint32_t timeout_ms) {
  if (initialized_) return true;
  if (init_failed_ || !initializing_) return false;
  ready_cv_.wait_for(lock, std::chrono::milliseconds(timeout_ms),
                     [this]() { return initialized_ || init_failed_ || !initializing_; });
  return initialized_;
}

void RimeSessionMgr::Finalize() {
  if (init_thread_.joinable()) {
    init_thread_.join();
  }
  std::lock_guard<std::mutex> lock(mu_);
  if (!initialized_) return;
  RimeApi* api = rime_get_api();
  if (api) api->finalize();
  initialized_ = false;
  initializing_ = false;
}

bool RimeSessionMgr::Redeploy() {
  if (init_thread_.joinable()) {
    init_thread_.join();
  }
  std::lock_guard<std::mutex> lock(mu_);
  RimeApi* api = rime_get_api();
  if (!api) return false;
  if (initialized_) {
    api->finalize();
    initialized_ = false;
  }
  bool ok = InitLocked(true);
  ready_cv_.notify_all();
  return ok;
}

uintptr_t RimeSessionMgr::CreateSession() {
  std::unique_lock<std::mutex> lock(mu_);
  if (!WaitReadyLocked(lock, 15000)) return 0;
  RimeApi* api = rime_get_api();
  if (!api) return 0;
  RimeSessionId sid = api->create_session();
  if (sid != 0) {
    api->select_schema(sid, "mspy");
  }
  return static_cast<uintptr_t>(sid);
}

void RimeSessionMgr::DestroySession(uintptr_t session_id) {
  std::lock_guard<std::mutex> lock(mu_);
  if (!initialized_ || session_id == 0) return;
  RimeApi* api = rime_get_api();
  if (api) api->destroy_session(static_cast<RimeSessionId>(session_id));
}

void RimeSessionMgr::FillStateLocked(uintptr_t sid_val, bool handled,
                                     const std::string& commit_text,
                                     LinuxEngineState& out) {
  out = LinuxEngineState{};
  out.handled = handled;
  out.commit_text = commit_text;

  RimeApi* api = rime_get_api();
  auto sid = static_cast<RimeSessionId>(sid_val);
  if (!api || !api->find_session(sid)) return;

  RIME_STRUCT(RimeStatus, status);
  if (api->get_status(sid, &status)) {
    out.is_composing = (status.is_composing != False);
    out.ascii_mode = (status.is_ascii_mode != False);
    out.ascii_punct = (status.is_ascii_punct != False);
    out.full_shape = (status.is_full_shape != False);
    out.traditional = (status.is_traditional != False);
    api->free_status(&status);
  }
  out.traditional = (api->get_option(sid, "traditionalization") != False);

  if (const char* raw = api->get_input(sid)) {
    out.raw_input = raw;
  }

  RIME_STRUCT(RimeContext, ctx);
  if (api->get_context(sid, &ctx)) {
    if (ctx.composition.preedit) {
      out.preedit = ctx.composition.preedit;
      out.caret_pos = ctx.composition.cursor_pos;
    }
    out.page_size = ctx.menu.page_size > 0 ? ctx.menu.page_size : 5;
    out.page_no = ctx.menu.page_no;
    out.is_last_page = (ctx.menu.is_last_page != False);
    out.highlighted_index = ctx.menu.highlighted_candidate_index;
    out.candidates.reserve(static_cast<size_t>(ctx.menu.num_candidates));
    for (int i = 0; i < ctx.menu.num_candidates; ++i) {
      LinuxCandidate c;
      if (ctx.menu.candidates[i].text) c.text = ctx.menu.candidates[i].text;
      if (ctx.menu.candidates[i].comment) c.comment = ctx.menu.candidates[i].comment;
      out.candidates.push_back(std::move(c));
    }
    api->free_context(&ctx);
  }
}

bool RimeSessionMgr::ProcessKey(uintptr_t session_id, int32_t keycode, int32_t mask,
                                LinuxEngineState& out) {
  std::unique_lock<std::mutex> lock(mu_);
  if (!WaitReadyLocked(lock, 15000) || session_id == 0) return false;
  RimeApi* api = rime_get_api();
  auto sid = static_cast<RimeSessionId>(session_id);
  if (!api || !api->find_session(sid)) return false;

  Bool handled = api->process_key(sid, keycode, mask);
  std::string commit_text;
  RIME_STRUCT(RimeCommit, commit);
  if (api->get_commit(sid, &commit)) {
    if (commit.text) commit_text = commit.text;
    api->free_commit(&commit);
  }
  FillStateLocked(session_id, handled != False, commit_text, out);
  return true;
}

bool RimeSessionMgr::QueryState(uintptr_t session_id, LinuxEngineState& out) {
  std::unique_lock<std::mutex> lock(mu_);
  if (!WaitReadyLocked(lock, 15000) || session_id == 0) return false;
  FillStateLocked(session_id, false, {}, out);
  return true;
}

bool RimeSessionMgr::SelectCandidateOnCurrentPage(uintptr_t session_id, int32_t index,
                                                  LinuxEngineState& out) {
  std::lock_guard<std::mutex> lock(mu_);
  if (!initialized_ || session_id == 0) return false;
  RimeApi* api = rime_get_api();
  auto sid = static_cast<RimeSessionId>(session_id);
  if (!api || !api->find_session(sid)) return false;

  Bool ok = api->select_candidate_on_current_page(sid, static_cast<size_t>(index));
  std::string commit_text;
  RIME_STRUCT(RimeCommit, commit);
  if (api->get_commit(sid, &commit)) {
    if (commit.text) commit_text = commit.text;
    api->free_commit(&commit);
  }
  FillStateLocked(session_id, ok != False, commit_text, out);
  return ok != False;
}

bool RimeSessionMgr::ChangePage(uintptr_t session_id, bool backward, LinuxEngineState& out) {
  std::lock_guard<std::mutex> lock(mu_);
  if (!initialized_ || session_id == 0) return false;
  RimeApi* api = rime_get_api();
  auto sid = static_cast<RimeSessionId>(session_id);
  if (!api || !api->find_session(sid)) return false;

  Bool ok = api->change_page(sid, backward ? True : False);
  FillStateLocked(session_id, ok != False, {}, out);
  return ok != False;
}

bool RimeSessionMgr::ClearComposition(uintptr_t session_id, LinuxEngineState& out) {
  std::lock_guard<std::mutex> lock(mu_);
  if (!initialized_ || session_id == 0) return false;
  RimeApi* api = rime_get_api();
  auto sid = static_cast<RimeSessionId>(session_id);
  if (!api || !api->find_session(sid)) return false;

  api->clear_composition(sid);
  FillStateLocked(session_id, true, {}, out);
  return true;
}

bool RimeSessionMgr::CommitComposition(uintptr_t session_id, LinuxEngineState& out) {
  std::lock_guard<std::mutex> lock(mu_);
  if (!initialized_ || session_id == 0) return false;
  RimeApi* api = rime_get_api();
  auto sid = static_cast<RimeSessionId>(session_id);
  if (!api || !api->find_session(sid)) return false;

  api->commit_composition(sid);
  std::string commit_text;
  RIME_STRUCT(RimeCommit, commit);
  if (api->get_commit(sid, &commit)) {
    if (commit.text) commit_text = commit.text;
    api->free_commit(&commit);
  }
  FillStateLocked(session_id, true, commit_text, out);
  return true;
}

bool RimeSessionMgr::ToggleOption(uintptr_t session_id, const char* option, bool& new_value) {
  std::lock_guard<std::mutex> lock(mu_);
  if (!initialized_ || session_id == 0) return false;
  RimeApi* api = rime_get_api();
  auto sid = static_cast<RimeSessionId>(session_id);
  if (!api || !api->find_session(sid)) return false;

  bool cur = (api->get_option(sid, option) != False);
  new_value = !cur;
  api->set_option(sid, option, new_value ? True : False);
  return true;
}

bool RimeSessionMgr::RunSmokeTest(const std::string& custom_shared_dir,
                                  const std::string& custom_user_dir) {
  if (!Initialize(true, custom_shared_dir, custom_user_dir)) {
    std::fprintf(stderr, "[LINUX SMOKE] Failed to initialize librime\n");
    return false;
  }
  uintptr_t sid = CreateSession();
  if (!sid) {
    std::fprintf(stderr, "[LINUX SMOKE] Failed to create Rime session\n");
    return false;
  }

  auto feed = [&](const char* str, LinuxEngineState& st) {
    for (const char* p = str; *p; ++p) {
      ProcessKey(sid, static_cast<unsigned char>(*p), 0, st);
    }
  };

  LinuxEngineState st{};
  feed("jintiantianqizhenhao", st);
  if (st.candidates.empty() || st.candidates[0].text != "今天天气真好") {
    std::fprintf(stderr, "[LINUX SMOKE] Sentence decode failed\n");
    DestroySession(sid);
    return false;
  }
  std::printf("[LINUX SMOKE PASS] jintiantianqizhenhao -> %s\n", st.candidates[0].text.c_str());

  ClearComposition(sid, st);
  feed("v1234", st);
  if (st.candidates.size() < 3 || st.candidates[2].text != "壹仟贰佰叁拾肆元整") {
    std::fprintf(stderr, "[LINUX SMOKE] V-mode Lua test failed\n");
    DestroySession(sid);
    return false;
  }
  std::printf("[LINUX SMOKE PASS] v1234 -> %s / %s\n",
              st.candidates[0].text.c_str(), st.candidates[2].text.c_str());

  ClearComposition(sid, st);
  feed("uriyue", st);
  bool found = false;
  for (const auto& c : st.candidates) {
    if (c.text == "明") found = true;
  }
  if (!found) {
    std::fprintf(stderr, "[LINUX SMOKE] U-mode radical lookup failed\n");
    DestroySession(sid);
    return false;
  }
  std::printf("[LINUX SMOKE PASS] uriyue -> 明\n");

  DestroySession(sid);
  Finalize();
  return true;
}

}  // namespace opime
