#import <Foundation/Foundation.h>
#include "rime_engine.h"
#include <rime_api.h>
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

    NSString* home = NSHomeDirectory();
    user_dir_ = std::string([[home stringByAppendingPathComponent:@"Library/OfflinePinyin"] UTF8String]);
    log_dir_ = std::string([[home stringByAppendingPathComponent:@"Library/Logs/OfflinePinyin"] UTF8String]);

    std::error_code ec;
    fs::create_directories(user_dir_, ec);
    fs::create_directories(log_dir_, ec);
  }
}

bool MacRimeEngine::InitLocked(bool full_deploy) {
  ResolvePathsLocked();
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
  traits.distribution_version = "1.1.0";
  traits.app_name = "rime.offline_pinyin";

  api->setup(&traits);
  api->initialize(&traits);
  if (api->start_maintenance(full_deploy ? True : False)) {
    api->join_maintenance_thread();
  }
  initialized_ = true;
  return true;
}

bool MacRimeEngine::Initialize(bool full_deploy) {
  std::lock_guard<std::mutex> lock(mu_);
  if (initialized_) return true;
  return InitLocked(full_deploy);
}

void MacRimeEngine::Finalize() {
  std::lock_guard<std::mutex> lock(mu_);
  if (!initialized_) return;
  RimeApi* api = rime_get_api();
  if (api) api->finalize();
  initialized_ = false;
}

bool MacRimeEngine::Redeploy() {
  std::lock_guard<std::mutex> lock(mu_);
  RimeApi* api = rime_get_api();
  if (!api) return false;
  if (initialized_) {
    api->finalize();
    initialized_ = false;
  }
  return InitLocked(true);
}

uintptr_t MacRimeEngine::CreateSession() {
  std::lock_guard<std::mutex> lock(mu_);
  if (!initialized_) return 0;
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
  std::lock_guard<std::mutex> lock(mu_);
  if (!initialized_ || session_id == 0) return false;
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
  std::lock_guard<std::mutex> lock(mu_);
  if (!initialized_ || session_id == 0) return false;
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
