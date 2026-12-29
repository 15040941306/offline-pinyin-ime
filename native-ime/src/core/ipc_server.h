#pragma once

#include <windows.h>
#include <atomic>
#include <functional>
#include <string>
#include <thread>
#include "protocol.h"
#include "rime_host.h"

namespace opime {

// 多线程 Named Pipe 服务端（严格遵循 D:...S:... SDDL，支持 Medium/Low/AppContainer/LPAC 应用访问）
class IpcServer {
 public:
  struct Callbacks {
    std::function<void(const EngineStateReply&)> on_state_changed;
    std::function<void(const RECT&)> on_caret_moved;
    std::function<void()> on_hide_ui;
    std::function<void()> on_shutdown;
  };

  IpcServer(RimeHost& host, Callbacks callbacks, const std::wstring& custom_pipe_name = {});
  ~IpcServer();

  bool Start();
  void Stop();

  // 构造可被普通应用、AppContainer (AC) 与 Win11 LPAC (S-1-15-2-2) 连接的管道安全描述符
  // 调用方需用 LocalFree(*out_sd) 释放
  static bool BuildPipeSecurityDescriptor(PSECURITY_DESCRIPTOR* out_sd);

  // 向已运行的同会话实例发送优雅退出请求（供安装程序升级/卸载调用）
  static bool SendShutdownToRunningInstance();

 private:
  static std::wstring BuildPipeName();
  void AcceptLoop();
  void HandleClient(HANDLE pipe);
  bool ReadExact(HANDLE pipe, void* dst, uint32_t len);
  bool WriteExact(HANDLE pipe, const void* src, uint32_t len);

  RimeHost& host_;
  Callbacks cb_;
  std::atomic<bool> running_{false};
  std::thread accept_thread_;
  std::wstring pipe_name_;
};

}  // namespace opime
