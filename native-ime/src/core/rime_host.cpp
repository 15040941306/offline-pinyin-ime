#include "rime_host.h"
#include "app_ids.h"
#include "common/diag_log.h"
#include "common/utf_util.h"
#include <shlobj.h>
#include <chrono>
#include <filesystem>

namespace fs = std::filesystem;

namespace opime {

namespace {
using RimeGetApiFn = RimeApi* (*)();
}

RimeHost::~RimeHost() {
  Finalize();
}

void RimeHost::ResolveDirectories(const std::wstring& custom_shared_dir,
                                  const std::wstring& custom_user_dir) {
  wchar_t exe_path[MAX_PATH] = {0};
  GetModuleFileNameW(nullptr, exe_path, MAX_PATH);
  fs::path exe_dir = fs::path(exe_path).parent_path();

  if (!custom_shared_dir.empty()) {
    shared_data_dir_ = custom_shared_dir;
  } else {
    shared_data_dir_ = (exe_dir / L"data").wstring();
  }

  if (!custom_user_dir.empty()) {
    user_data_dir_ = custom_user_dir;
  } else {
    wchar_t appdata[MAX_PATH] = {0};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, appdata))) {
      user_data_dir_ = (fs::path(appdata) / kUserDataFolderName).wstring();
    } else {
      user_data_dir_ = (exe_dir / L"user").wstring();
    }
  }

  wchar_t localappdata[MAX_PATH] = {0};
  if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, localappdata))) {
    log_dir_ = (fs::path(localappdata) / kUserDataFolderName / L"logs").wstring();
  } else {
    log_dir_ = (fs::path(user_data_dir_) / L"logs").wstring();
  }

  std::error_code ec;
  fs::create_directories(user_data_dir_, ec);
  fs::create_directories(log_dir_, ec);

  shared_dir_utf8_ = WideToUtf8(shared_data_dir_);
  user_dir_utf8_ = WideToUtf8(user_data_dir_);
  log_dir_utf8_ = WideToUtf8(log_dir_);
}

void RimeHost::SeedPrebuiltBuildLocked() {
  std::error_code ec;
  fs::path src_build = fs::path(shared_data_dir_) / L"build";
  fs::path dst_build = fs::path(user_data_dir_) / L"build";
  fs::path src_table = src_build / L"mspy.table.bin";
  fs::path dst_table = dst_build / L"mspy.table.bin";

  if (!fs::exists(src_table, ec)) {
    return;
  }

  bool need_seed = !fs::exists(dst_table, ec);
  if (!need_seed) {
    auto src_t = fs::last_write_time(src_table, ec);
    auto dst_t = fs::last_write_time(dst_table, ec);
    if (!ec && src_t > dst_t) {
      need_seed = true;
    }
  }
  if (!need_seed) return;

  fs::create_directories(dst_build, ec);
  for (const auto& entry : fs::directory_iterator(src_build, ec)) {
    if (entry.is_regular_file(ec)) {
      fs::copy_file(entry.path(), dst_build / entry.path().filename(),
                    fs::copy_options::overwrite_existing, ec);
    }
  }
  DiagLog(L"core", "Seeded prebuilt Rime build/ cache into user_data_dir");
}

bool RimeHost::LoadRimeDllLocked(const std::wstring& custom_shared_dir,
                                 const std::wstring& custom_user_dir) {
  if (api_) return true;

  ResolveDirectories(custom_shared_dir, custom_user_dir);

  wchar_t exe_path[MAX_PATH] = {0};
  GetModuleFileNameW(nullptr, exe_path, MAX_PATH);
  fs::path dll_path = fs::path(exe_path).parent_path() / L"rime.dll";

  rime_dll_ = LoadLibraryW(dll_path.c_str());
  if (!rime_dll_) {
    DWORD err1 = GetLastError();
    rime_dll_ = LoadLibraryW(L"rime.dll");
    if (!rime_dll_) {
      DiagLog(L"core", "LoadLibraryW(rime.dll) failed: err1=%lu err2=%lu", err1, GetLastError());
      return false;
    }
  }

  auto get_api = reinterpret_cast<RimeGetApiFn>(GetProcAddress(rime_dll_, "rime_get_api"));
  if (!get_api) {
    DiagLog(L"core", "GetProcAddress(rime_get_api) failed: err=%lu", GetLastError());
    FreeLibrary(rime_dll_);
    rime_dll_ = nullptr;
    return false;
  }

  api_ = get_api();
  if (!api_) {
    DiagLog(L"core", "rime_get_api() returned null");
    FreeLibrary(rime_dll_);
    rime_dll_ = nullptr;
    return false;
  }
  return true;
}

bool RimeHost::LoadRimeDll(const std::wstring& custom_shared_dir,
                           const std::wstring& custom_user_dir) {
  std::lock_guard<std::mutex> lock(mu_);
  return LoadRimeDllLocked(custom_shared_dir, custom_user_dir);
}

bool RimeHost::InitRimeLocked(bool full_deploy) {
  if (!api_) return false;
  if (!full_deploy) {
    SeedPrebuiltBuildLocked();
  }

  DWORD t0 = GetTickCount();
  RIME_STRUCT(RimeTraits, traits);
  traits.shared_data_dir = shared_dir_utf8_.c_str();
  traits.user_data_dir = user_dir_utf8_.c_str();
  traits.log_dir = log_dir_utf8_.c_str();
  traits.distribution_name = kProductCodeName;
  traits.distribution_code_name = kProductCodeName;
  traits.distribution_version = kProductVersion;
  traits.app_name = "rime.offline_pinyin";

  api_->setup(&traits);
  api_->initialize(&traits);
  if (api_->start_maintenance(full_deploy ? True : False)) {
    api_->join_maintenance_thread();
  }
  initialized_ = true;
  init_failed_ = false;
  DiagLog(L"core", "Rime initialized (full_deploy=%d, elapsed=%lums)",
          full_deploy ? 1 : 0, static_cast<unsigned long>(GetTickCount() - t0));
  return true;
}

bool RimeHost::Initialize(bool full_deploy,
                          const std::wstring& custom_shared_dir,
                          const std::wstring& custom_user_dir) {
  std::unique_lock<std::mutex> lock(mu_);
  if (initialized_) return true;
  if (!LoadRimeDllLocked(custom_shared_dir, custom_user_dir)) {
    init_failed_ = true;
    ready_cv_.notify_all();
    return false;
  }
  bool ok = InitRimeLocked(full_deploy);
  if (!ok) init_failed_ = true;
  ready_cv_.notify_all();
  return ok;
}

bool RimeHost::StartInitializeAsync(bool full_deploy) {
  std::unique_lock<std::mutex> lock(mu_);
  if (initialized_) return true;
  if (initializing_) return true;
  if (!LoadRimeDllLocked({}, {})) {
    init_failed_ = true;
    ready_cv_.notify_all();
    return false;
  }
  initializing_ = true;
  init_failed_ = false;
  lock.unlock();

  if (init_thread_.joinable()) {
    init_thread_.join();
  }
  init_thread_ = std::thread([this, full_deploy]() {
    std::unique_lock<std::mutex> lk(mu_);
    bool ok = InitRimeLocked(full_deploy);
    initializing_ = false;
    if (!ok) init_failed_ = true;
    lk.unlock();
    ready_cv_.notify_all();
  });
  return true;
}

bool RimeHost::WaitReadyLocked(std::unique_lock<std::mutex>& lock, uint32_t timeout_ms) {
  if (initialized_) return true;
  if (init_failed_ || !initializing_) return false;
  ready_cv_.wait_for(lock, std::chrono::milliseconds(timeout_ms),
                     [this]() { return initialized_ || init_failed_ || !initializing_; });
  return initialized_;
}

bool RimeHost::WaitUntilReady(uint32_t timeout_ms) {
  std::unique_lock<std::mutex> lock(mu_);
  return WaitReadyLocked(lock, timeout_ms);
}

void RimeHost::Finalize() {
  if (init_thread_.joinable()) {
    init_thread_.join();
  }
  std::lock_guard<std::mutex> lock(mu_);
  if (initialized_ && api_) {
    api_->finalize();
    initialized_ = false;
  }
  initializing_ = false;
  api_ = nullptr;
  if (rime_dll_) {
    FreeLibrary(rime_dll_);
    rime_dll_ = nullptr;
  }
  last_active_session_ = 0;
}

bool RimeHost::Redeploy() {
  if (init_thread_.joinable()) {
    init_thread_.join();
  }
  std::lock_guard<std::mutex> lock(mu_);
  if (!api_) return false;
  if (initialized_) {
    api_->finalize();
    initialized_ = false;
  }
  last_active_session_ = 0;
  bool ok = InitRimeLocked(true);
  ready_cv_.notify_all();
  return ok;
}

uint64_t RimeHost::CreateSession() {
  std::unique_lock<std::mutex> lock(mu_);
  if (!WaitReadyLocked(lock, 15000) || !api_) return 0;
  RimeSessionId sid = api_->create_session();
  if (sid != 0) {
    api_->select_schema(sid, "mspy");
    last_active_session_ = static_cast<uint64_t>(sid);
  }
  return static_cast<uint64_t>(sid);
}

void RimeHost::DestroySession(uint64_t session_id) {
  std::lock_guard<std::mutex> lock(mu_);
  if (!initialized_ || !api_ || session_id == 0) return;
  api_->destroy_session(static_cast<RimeSessionId>(session_id));
  if (last_active_session_ == session_id) {
    last_active_session_ = 0;
  }
}

void RimeHost::FillStateLocked(uint64_t session_id, bool handled, const std::string& commit_text,
                               EngineStateReply& reply) {
  reply = EngineStateReply{};
  reply.session_id = session_id;
  reply.handled = handled;
  reply.commit_text = commit_text;

  auto sid = static_cast<RimeSessionId>(session_id);
  if (!api_ || !api_->find_session(sid)) {
    return;
  }

  RIME_STRUCT(RimeStatus, status);
  if (api_->get_status(sid, &status)) {
    reply.is_composing = (status.is_composing != False);
    reply.ascii_mode = (status.is_ascii_mode != False);
    reply.ascii_punct = (status.is_ascii_punct != False);
    reply.full_shape = (status.is_full_shape != False);
    api_->free_status(&status);
  }

  const char* raw = api_->get_input(sid);
  if (raw) {
    reply.raw_input = raw;
  }

  RIME_STRUCT(RimeContext, ctx);
  if (api_->get_context(sid, &ctx)) {
    if (ctx.composition.preedit) {
      reply.preedit = ctx.composition.preedit;
      reply.caret_pos = ctx.composition.cursor_pos;
    }
    reply.page_size = ctx.menu.page_size > 0 ? ctx.menu.page_size : 5;
    reply.page_no = ctx.menu.page_no;
    reply.is_last_page = (ctx.menu.is_last_page != False);
    reply.highlighted_index = ctx.menu.highlighted_candidate_index;
    reply.candidates.reserve(static_cast<size_t>(ctx.menu.num_candidates));
    for (int i = 0; i < ctx.menu.num_candidates; ++i) {
      CandidateItem item;
      if (ctx.menu.candidates[i].text) item.text = ctx.menu.candidates[i].text;
      if (ctx.menu.candidates[i].comment) item.comment = ctx.menu.candidates[i].comment;
      reply.candidates.push_back(std::move(item));
    }
    api_->free_context(&ctx);
  }
}

bool RimeHost::ProcessKey(uint64_t session_id, int32_t keycode, int32_t mask,
                          EngineStateReply& reply) {
  std::unique_lock<std::mutex> lock(mu_);
  if (!WaitReadyLocked(lock, 15000) || !api_) return false;
  auto sid = static_cast<RimeSessionId>(session_id);
  if (!api_->find_session(sid)) return false;

  last_active_session_ = session_id;
  Bool handled = api_->process_key(sid, keycode, mask);

  std::string commit_text;
  RIME_STRUCT(RimeCommit, commit);
  if (api_->get_commit(sid, &commit)) {
    if (commit.text) commit_text = commit.text;
    api_->free_commit(&commit);
  }

  FillStateLocked(session_id, handled != False, commit_text, reply);
  return true;
}

bool RimeHost::QuerySessionState(uint64_t session_id, EngineStateReply& reply) {
  std::unique_lock<std::mutex> lock(mu_);
  if (!WaitReadyLocked(lock, 15000) || !api_) return false;
  auto sid = static_cast<RimeSessionId>(session_id);
  if (!api_->find_session(sid)) return false;
  last_active_session_ = session_id;
  FillStateLocked(session_id, false, {}, reply);
  return true;
}

bool RimeHost::ClearComposition(uint64_t session_id, EngineStateReply& reply) {
  std::lock_guard<std::mutex> lock(mu_);
  if (!initialized_ || !api_) return false;
  auto sid = static_cast<RimeSessionId>(session_id);
  if (!api_->find_session(sid)) return false;
  api_->clear_composition(sid);
  FillStateLocked(session_id, true, {}, reply);
  return true;
}

bool RimeHost::CommitComposition(uint64_t session_id, EngineStateReply& reply) {
  std::lock_guard<std::mutex> lock(mu_);
  if (!initialized_ || !api_) return false;
  auto sid = static_cast<RimeSessionId>(session_id);
  if (!api_->find_session(sid)) return false;
  api_->commit_composition(sid);
  std::string commit_text;
  RIME_STRUCT(RimeCommit, commit);
  if (api_->get_commit(sid, &commit)) {
    if (commit.text) commit_text = commit.text;
    api_->free_commit(&commit);
  }
  FillStateLocked(session_id, true, commit_text, reply);
  return true;
}

bool RimeHost::ToggleOptionOnActive(const char* option_name, bool& new_value) {
  std::lock_guard<std::mutex> lock(mu_);
  if (!initialized_ || !api_ || last_active_session_ == 0) return false;
  auto sid = static_cast<RimeSessionId>(last_active_session_);
  if (!api_->find_session(sid)) return false;
  bool cur = (api_->get_option(sid, option_name) != False);
  new_value = !cur;
  api_->set_option(sid, option_name, new_value ? True : False);
  return true;
}

bool RimeHost::GetActiveAsciiMode() {
  std::lock_guard<std::mutex> lock(mu_);
  if (!initialized_ || !api_ || last_active_session_ == 0) return false;
  auto sid = static_cast<RimeSessionId>(last_active_session_);
  if (!api_->find_session(sid)) return false;
  return api_->get_option(sid, "ascii_mode") != False;
}

}  // namespace opime
