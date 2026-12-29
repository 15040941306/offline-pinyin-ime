#import <Foundation/Foundation.h>
#include "rime_engine.h"
#include <rime_api.h>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>

namespace fs = std::filesystem;

namespace opime {

MacRimeEngine& MacRimeEngine::Instance() {
  static MacRimeEngine inst;
  return inst;
}

MacRimeEngine::~MacRimeEngine() {
  Finalize();
}

void MacRimeEngine::ResolvePathsLocked() {
  @autoreleasepool {
    NSBundle* bundle = [NSBundle mainBundle];
    NSString* resPath = [bundle resourcePath];
    NSString* fwPath = [bundle privateFrameworksPath];

    if (resPath) {
      shared_dir_ = std::string([[resPath stringByAppendingPathComponent:@"data"] UTF8String]);
    }
    if (fwPath) {
      plugins_dir_ = std::string([[fwPath stringByAppendingPathComponent:@"rime-plugins"] UTF8String]);
    }

    if (const char* env_user = std::getenv("OFFLINE_PINYIN_USER_DIR"); env_user && *env_user) {
      user_dir_ = env_user;
    } else {
      NSString* home = NSHomeDirectory();
      user_dir_ = std::string([[home stringByAppendingPathComponent:@"Library/OfflinePinyin"] UTF8String]);
    }
    NSString* home = NSHomeDirectory();
    log_dir_ = std::string([[home stringByAppendingPathComponent:@"Library/Logs/OfflinePinyin"] UTF8String]);

    std::error_code ec;
    fs::create_directories(user_dir_, ec);
    fs::create_directories(log_dir_, ec);
  }
}

void MacRimeEngine::SeedPrebuiltBuildLocked() {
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

bool MacRimeEngine::InitLocked(bool full_deploy) {
  ResolvePathsLocked();
  if (!full_deploy) {
    SeedPrebuiltBuildLocked();
  }
  if (!plugins_dir_.empty() && fs::exists(plugins_dir_)) {
    setenv("RIME_PLUGINS_DIR", plugins_dir_.c_str(), 1);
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

bool MacRimeEngine::Initialize(bool full_deploy) {
  std::unique_lock<std::mutex> lock(mu_);
  if (initialized_) return true;
  bool ok = InitLocked(full_deploy);
  if (!ok) init_failed_ = true;
  ready_cv_.notify_all();
  return ok;
}

void MacRimeEngine::StartInitializeAsync(bool full_deploy) {
  std::unique_lock<std::mutex> lock(mu_);
  if (initialized_ || initializing_) return;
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

bool MacRimeEngine::WaitReadyLocked(std::unique_lock<std::mutex>& lock, uint32_t timeout_ms) {
  if (initialized_) return true;
  if (init_failed_ || !initializing_) return false;
  ready_cv_.wait_for(lock, std::chrono::milliseconds(timeout_ms),
                     [this]() { return initialized_ || init_failed_ || !initializing_; });
  return initialized_;
}

void MacRimeEngine::Finalize() {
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

bool MacRimeEngine::Redeploy() {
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

uintptr_t MacRimeEngine::CreateSession() {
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

void MacRimeEngine::DestroySession(uintptr_t session_id) {
  std::lock_guard<std::mutex> lock(mu_);
  if (!initialized_ || session_id == 0) return;
  RimeApi* api = rime_get_api();
  if (api) api->destroy_session(static_cast<RimeSessionId>(session_id));
}

void MacRimeEngine::FillStateLocked(uintptr_t sid_val, bool handled,
                                    const std::string& commit_text,
                                    MacEngineState& out) {
  out = MacEngineState{};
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
    api->free_status(&status);
  }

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
      MacCandidate c;
      if (ctx.menu.candidates[i].text) c.text = ctx.menu.candidates[i].text;
      if (ctx.menu.candidates[i].comment) c.comment = ctx.menu.candidates[i].comment;
      out.candidates.push_back(std::move(c));
    }
    api->free_context(&ctx);
  }
}

bool MacRimeEngine::ProcessKey(uintptr_t session_id, int32_t keycode, int32_t mask,
                               MacEngineState& out) {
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

bool MacRimeEngine::QueryState(uintptr_t session_id, MacEngineState& out) {
  std::unique_lock<std::mutex> lock(mu_);
  if (!WaitReadyLocked(lock, 15000) || session_id == 0) return false;
  FillStateLocked(session_id, false, {}, out);
  return true;
}

bool MacRimeEngine::SelectCandidateOnCurrentPage(uintptr_t session_id, int32_t index,
                                                 MacEngineState& out) {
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

bool MacRimeEngine::ChangePage(uintptr_t session_id, bool backward, MacEngineState& out) {
  std::lock_guard<std::mutex> lock(mu_);
  if (!initialized_ || session_id == 0) return false;
  RimeApi* api = rime_get_api();
  auto sid = static_cast<RimeSessionId>(session_id);
  if (!api || !api->find_session(sid)) return false;

  Bool ok = api->change_page(sid, backward ? True : False);
  FillStateLocked(session_id, ok != False, {}, out);
  return ok != False;
}

bool MacRimeEngine::ClearComposition(uintptr_t session_id, MacEngineState& out) {
  std::lock_guard<std::mutex> lock(mu_);
  if (!initialized_ || session_id == 0) return false;
  RimeApi* api = rime_get_api();
  auto sid = static_cast<RimeSessionId>(session_id);
  if (!api || !api->find_session(sid)) return false;

  api->clear_composition(sid);
  FillStateLocked(session_id, true, {}, out);
  return true;
}

bool MacRimeEngine::CommitComposition(uintptr_t session_id, MacEngineState& out) {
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

bool MacRimeEngine::ToggleOption(uintptr_t session_id, const char* option, bool& new_value) {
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

bool MacRimeEngine::RunSmokeTest() {
  if (!Initialize(true)) {
    std::fprintf(stderr, "[SMOKE] Failed to initialize librime on macOS\n");
    return false;
  }
  uintptr_t sid = CreateSession();
  if (!sid) {
    std::fprintf(stderr, "[SMOKE] Failed to create Rime session\n");
    return false;
  }

  auto feed = [&](const char* str, MacEngineState& st) {
    for (const char* p = str; *p; ++p) {
      ProcessKey(sid, static_cast<unsigned char>(*p), 0, st);
    }
  };

  MacEngineState st{};
  // 1. 整句 + Octagram 语法模型测试
  feed("jintiantianqizhenhao", st);
  if (st.candidates.empty() || st.candidates[0].text != "今天天气真好") {
    std::fprintf(stderr, "[SMOKE] Sentence test failed: got '%s'\n",
                 st.candidates.empty() ? "(empty)" : st.candidates[0].text.c_str());
    DestroySession(sid);
    return false;
  }
  std::printf("[SMOKE PASS] jintiantianqizhenhao -> %s\n", st.candidates[0].text.c_str());

  // 2. V 模式 Lua 插件测试
  ClearComposition(sid, st);
  feed("v1234", st);
  if (st.candidates.size() < 3 || st.candidates[2].text != "壹仟贰佰叁拾肆元整") {
    std::fprintf(stderr, "[SMOKE] V-mode Lua test failed (candidates=%zu)\n", st.candidates.size());
    DestroySession(sid);
    return false;
  }
  std::printf("[SMOKE PASS] v1234 -> %s / %s\n",
              st.candidates[0].text.c_str(), st.candidates[2].text.c_str());

  // 3. U 模式拆字反查测试
  ClearComposition(sid, st);
  feed("uriyue", st);
  bool found_ming = false;
  for (const auto& c : st.candidates) {
    if (c.text == "明") found_ming = true;
  }
  if (!found_ming) {
    std::fprintf(stderr, "[SMOKE] U-mode radical test failed\n");
    DestroySession(sid);
    return false;
  }
  std::printf("[SMOKE PASS] uriyue -> 明\n");

  DestroySession(sid);
  Finalize();
  return true;
}

}  // namespace opime
