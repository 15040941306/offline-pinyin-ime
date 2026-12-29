#pragma once

#include <windows.h>
#include <atomic>
#include <functional>
#include <thread>
#include "protocol.h"
#include "rime_host.h"

namespace opime {

// 多线程 Named Pipe 服务端（带 Windows AppContainer / UWP 沙箱可访问权限，确保 Edge/Chrome/Win11 记事本正常连接）
class IpcServer {
 public:
  struct Callbacks {
    std::function<void(const EngineStateReply&)> on_state_changed;
    std::function<void(const RECT&)> on_caret_moved;
    std::function<void()> on_hide_ui;
    std::function<void()> on_shutdown;
  };

  IpcServer(RimeHost& host, Callbacks callbacks);
  ~IpcServer();

  bool Start();
  void Stop();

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
