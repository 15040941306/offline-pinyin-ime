#pragma once

#include <windows.h>
#include <cstdint>
#include <string>
#include "protocol.h"

namespace opime {

// TSF DLL 侧轻量级 Named Pipe 客户端（支持 AppContainer/LPAC 沙箱、断线自动重连与自动拉起 Core 服务）
class IpcClient {
 public:
  IpcClient() = default;
  ~IpcClient();

  IpcClient(const IpcClient&) = delete;
  IpcClient& operator=(const IpcClient&) = delete;

  void SetPipeNameForTest(const std::wstring& pipe_name) { custom_pipe_name_ = pipe_name; }
  bool EnsureConnected();
  void Disconnect();

  uint64_t CreateSession();
  void DestroySession(uint64_t session_id);
  bool ProcessKey(uint64_t session_id, int32_t keycode, int32_t mask, EngineStateReply& reply);
  bool UpdateCaret(uint64_t session_id, int32_t left, int32_t top, int32_t right, int32_t bottom);
  bool FocusIn(uint64_t session_id, EngineStateReply& reply);
  void FocusOut(uint64_t session_id);
  bool ClearComposition(uint64_t session_id, EngineStateReply& reply);
  bool CommitComposition(uint64_t session_id, EngineStateReply& reply);

 private:
  bool SendRequest(MsgType type, const void* payload, uint32_t payload_len, EngineStateReply* reply);
  bool ReadExact(void* dst, uint32_t len);
  bool WriteExact(const void* src, uint32_t len);
  bool TryLaunchCoreProcess();
  std::wstring BuildPipeName() const;

  HANDLE pipe_ = INVALID_HANDLE_VALUE;
  DWORD last_launch_tick_ = 0;
  DWORD last_err_log_tick_ = 0;
  std::wstring custom_pipe_name_;
};

}  // namespace opime
