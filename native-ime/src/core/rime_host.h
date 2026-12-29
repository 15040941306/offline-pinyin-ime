#pragma once

#include <windows.h>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include "protocol.h"
#include "rime_api.h"

namespace opime {

// 直接基于 librime C API 的单实例引擎宿主（动态加载 rime.dll，零 Weasel 依赖）
class RimeHost {
 public:
  RimeHost() = default;
  ~RimeHost();

  RimeHost(const RimeHost&) = delete;
  RimeHost& operator=(const RimeHost&) = delete;

  // 仅加载 rime.dll 与解析目录（极快，便于在启动 Named Pipe 前验证核心 DLL 可用）
  bool LoadRimeDll(const std::wstring& custom_shared_dir = {},
                   const std::wstring& custom_user_dir = {});
  // 同步初始化（供 --deploy 与集成测试使用）
  bool Initialize(bool full_deploy = false,
                  const std::wstring& custom_shared_dir = {},
                  const std::wstring& custom_user_dir = {});
  // 异步初始化（供常驻服务使用，确保命名管道在毫秒级就绪，不阻塞系统 IME 连接）
  bool StartInitializeAsync(bool full_deploy = false);
  bool WaitUntilReady(uint32_t timeout_ms = 20000);
  void Finalize();
  bool Redeploy();

  uint64_t CreateSession();
  void DestroySession(uint64_t session_id);
  bool ProcessKey(uint64_t session_id, int32_t keycode, int32_t mask, EngineStateReply& reply);
  bool QuerySessionState(uint64_t session_id, EngineStateReply& reply);
  bool ClearComposition(uint64_t session_id, EngineStateReply& reply);
  bool CommitComposition(uint64_t session_id, EngineStateReply& reply);

  bool ToggleOptionOnActive(const char* option_name, bool& new_value);
  bool GetActiveAsciiMode();
  std::wstring GetUserDataDir() const { return user_data_dir_; }
  std::wstring GetSharedDataDir() const { return shared_data_dir_; }
  std::wstring GetLogDir() const { return log_dir_; }

 private:
  void FillStateLocked(uint64_t session_id, bool handled, const std::string& commit_text,
                       EngineStateReply& reply);
  bool InitRimeLocked(bool full_deploy);
  bool LoadRimeDllLocked(const std::wstring& custom_shared_dir,
                         const std::wstring& custom_user_dir);
  bool WaitReadyLocked(std::unique_lock<std::mutex>& lock, uint32_t timeout_ms);
  void SeedPrebuiltBuildLocked();
  void ResolveDirectories(const std::wstring& custom_shared_dir,
                          const std::wstring& custom_user_dir);

  HMODULE rime_dll_ = nullptr;
  RimeApi* api_ = nullptr;
  bool initialized_ = false;
  bool initializing_ = false;
  bool init_failed_ = false;
  uint64_t last_active_session_ = 0;

  std::wstring shared_data_dir_;
  std::wstring user_data_dir_;
  std::wstring log_dir_;
  std::string shared_dir_utf8_;
  std::string user_dir_utf8_;
  std::string log_dir_utf8_;

  std::thread init_thread_;
  mutable std::mutex mu_;
  std::condition_variable ready_cv_;
};

}  // namespace opime
