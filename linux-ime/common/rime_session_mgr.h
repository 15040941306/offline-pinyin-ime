#pragma once

#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace opime {

struct LinuxCandidate {
  std::string text;
  std::string comment;
};

struct LinuxEngineState {
  bool handled = false;
  bool is_composing = false;
  bool ascii_mode = false;
  bool ascii_punct = false;
  bool full_shape = false;
  bool traditional = false;
  bool is_last_page = true;
  int32_t caret_pos = 0;  // UTF-8 byte offset
  int32_t page_size = 5;
  int32_t page_no = 0;
  int32_t highlighted_index = 0;
  std::string commit_text;
  std::string preedit;
  std::string raw_input;
  std::vector<LinuxCandidate> candidates;
};

// Linux 共享 librime 引擎宿主（供原生 IBus 引擎、原生 Fcitx5 插件与 CLI 共用，零 ibus-rime/fcitx5-rime 代码）
class RimeSessionMgr {
 public:
  static RimeSessionMgr& Instance();

  bool Initialize(bool full_deploy = false, const std::string& custom_shared_dir = {},
                  const std::string& custom_user_dir = {});
  // 异步预热，避免 IBus/Fcitx5 首次启动因词库部署超时而中止引擎
  void StartInitializeAsync(bool full_deploy = false, const std::string& custom_shared_dir = {},
                            const std::string& custom_user_dir = {});
  void Finalize();
  bool Redeploy();

  uintptr_t CreateSession();
  void DestroySession(uintptr_t session_id);
  bool ProcessKey(uintptr_t session_id, int32_t keycode, int32_t mask, LinuxEngineState& out);
  bool QueryState(uintptr_t session_id, LinuxEngineState& out);
  bool SelectCandidateOnCurrentPage(uintptr_t session_id, int32_t index, LinuxEngineState& out);
  bool ChangePage(uintptr_t session_id, bool backward, LinuxEngineState& out);
  bool ClearComposition(uintptr_t session_id, LinuxEngineState& out);
  bool CommitComposition(uintptr_t session_id, LinuxEngineState& out);
  bool ToggleOption(uintptr_t session_id, const char* option, bool& new_value);

  std::string GetSharedDataDir() const { return shared_dir_; }
  std::string GetUserDataDir() const { return user_dir_; }

  bool RunSmokeTest(const std::string& custom_shared_dir = {},
                    const std::string& custom_user_dir = {});

 private:
  RimeSessionMgr() = default;
  ~RimeSessionMgr();

  bool InitLocked(bool full_deploy);
  bool WaitReadyLocked(std::unique_lock<std::mutex>& lock, uint32_t timeout_ms);
  void SeedPrebuiltBuildLocked();
  void ResolvePathsLocked(const std::string& custom_shared_dir, const std::string& custom_user_dir);
  void FillStateLocked(uintptr_t sid_val, bool handled, const std::string& commit_text,
                       LinuxEngineState& out);

  bool initialized_ = false;
  bool initializing_ = false;
  bool init_failed_ = false;
  std::string shared_dir_;
  std::string user_dir_;
  std::string log_dir_;
  std::thread init_thread_;
  mutable std::mutex mu_;
  std::condition_variable ready_cv_;
};

}  // namespace opime
