#pragma once

#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace opime {

struct MacCandidate {
  std::string text;
  std::string comment;
};

struct MacEngineState {
  bool handled = false;
  bool is_composing = false;
  bool ascii_mode = false;
  bool ascii_punct = false;
  bool full_shape = false;
  bool is_last_page = true;
  int32_t caret_pos = 0;  // UTF-8 byte offset
  int32_t page_size = 5;
  int32_t page_no = 0;
  int32_t highlighted_index = 0;
  std::string commit_text;
  std::string preedit;
  std::string raw_input;
  std::vector<MacCandidate> candidates;
};

// macOS 原生 librime 引擎宿主（直接调用 librime C API，零鼠须管代码）
class MacRimeEngine {
 public:
  static MacRimeEngine& Instance();

  bool Initialize(bool full_deploy = false);
  // 异步初始化，确保 IMKServer 在毫秒级建立 Mach 连接，避免 macOS HIToolbox 超时
  void StartInitializeAsync(bool full_deploy = false);
  void Finalize();
  bool Redeploy();

  uintptr_t CreateSession();
  void DestroySession(uintptr_t session_id);
  bool ProcessKey(uintptr_t session_id, int32_t keycode, int32_t mask, MacEngineState& out);
  bool QueryState(uintptr_t session_id, MacEngineState& out);
  bool SelectCandidateOnCurrentPage(uintptr_t session_id, int32_t index, MacEngineState& out);
  bool ChangePage(uintptr_t session_id, bool backward, MacEngineState& out);
  bool ClearComposition(uintptr_t session_id, MacEngineState& out);
  bool CommitComposition(uintptr_t session_id, MacEngineState& out);
  bool ToggleOption(uintptr_t session_id, const char* option, bool& new_value);

  std::string GetUserDataDir() const { return user_dir_; }
  bool RunSmokeTest();

 private:
  MacRimeEngine() = default;
  ~MacRimeEngine();

  bool InitLocked(bool full_deploy);
  bool WaitReadyLocked(std::unique_lock<std::mutex>& lock, uint32_t timeout_ms);
  void SeedPrebuiltBuildLocked();
  void ResolvePathsLocked();
  void FillStateLocked(uintptr_t sid, bool handled, const std::string& commit_text,
                       MacEngineState& out);

  bool initialized_ = false;
  bool initializing_ = false;
  bool init_failed_ = false;
  std::string shared_dir_;
  std::string user_dir_;
  std::string log_dir_;
  std::string plugins_dir_;
  std::thread init_thread_;
  mutable std::mutex mu_;
  std::condition_variable ready_cv_;
};

}  // namespace opime
