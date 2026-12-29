#include <windows.h>
#include <objbase.h>
#include <shellapi.h>
#include <cstring>
#include <memory>
#include <string>
#include "app_ids.h"
#include "candidate_window.h"
#include "ipc_server.h"
#include "rime_host.h"
#include "tray_icon.h"

namespace opime {
namespace {

constexpr wchar_t kControlWndClass[] = L"OfflinePinyinControlWnd_v1";

struct AppContext {
  RimeHost* host = nullptr;
  CandidateWindow* cand_wnd = nullptr;
  TrayIcon* tray = nullptr;
};

void EnablePerMonitorDpiAwareness() {
  HMODULE u32 = GetModuleHandleW(L"user32.dll");
  if (!u32) return;
  using SetDpiCtxFn = BOOL(WINAPI*)(HANDLE);
  auto fn = reinterpret_cast<SetDpiCtxFn>(GetProcAddress(u32, "SetProcessDpiAwarenessContext"));
  if (fn) {
    // DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2 = (HANDLE)-4
    fn(reinterpret_cast<HANDLE>(static_cast<intptr_t>(-4)));
  }
}

LRESULT CALLBACK ControlWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
  auto* ctx = reinterpret_cast<AppContext*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  if (msg == WM_NCCREATE) {
    auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
    return DefWindowProcW(hwnd, msg, wParam, lParam);
  }
  if (!ctx) return DefWindowProcW(hwnd, msg, wParam, lParam);

  switch (msg) {
    case kWmEngineState: {
      std::unique_ptr<EngineStateReply> st(reinterpret_cast<EngineStateReply*>(lParam));
      if (st) {
        if (ctx->tray) ctx->tray->SetAsciiMode(st->ascii_mode);
        if (ctx->cand_wnd) ctx->cand_wnd->UpdateState(*st);
      }
      return 0;
    }
    case kWmCaretRect: {
      std::unique_ptr<RECT> rc(reinterpret_cast<RECT*>(lParam));
      if (rc && ctx->cand_wnd) {
        ctx->cand_wnd->UpdateCaretRect(*rc);
      }
      return 0;
    }
    case kWmHideUi: {
      if (ctx->cand_wnd) ctx->cand_wnd->Hide();
      return 0;
    }
    case kWmShutdown: {
      PostQuitMessage(0);
      return 0;
    }
    case kWmTrayNotify: {
      if (lParam == WM_RBUTTONUP || lParam == WM_CONTEXTMENU) {
        if (ctx->tray) ctx->tray->ShowContextMenu();
      } else if (lParam == WM_LBUTTONUP) {
        bool new_val = false;
        if (ctx->host && ctx->host->ToggleOptionOnActive("ascii_mode", new_val)) {
          if (ctx->tray) ctx->tray->SetAsciiMode(new_val);
        }
      }
      return 0;
    }
    case WM_COMMAND: {
      switch (LOWORD(wParam)) {
        case kCmdToggleAscii: {
          bool val = false;
          if (ctx->host && ctx->host->ToggleOptionOnActive("ascii_mode", val) && ctx->tray) {
            ctx->tray->SetAsciiMode(val);
          }
          break;
        }
        case kCmdTogglePunct: {
          bool val = false;
          if (ctx->host) ctx->host->ToggleOptionOnActive("ascii_punct", val);
          break;
        }
        case kCmdToggleTrad: {
          bool val = false;
          if (ctx->host) ctx->host->ToggleOptionOnActive("traditionalization", val);
          break;
        }
        case kCmdRedeploy: {
          if (ctx->cand_wnd) ctx->cand_wnd->Hide();
          if (ctx->host) ctx->host->Redeploy();
          MessageBoxW(nullptr, L"离线词库与方案已重新部署完成。", kProductNameZh,
                      MB_OK | MB_ICONINFORMATION);
          break;
        }
        case kCmdOpenUserDir: {
          if (ctx->host) {
            ShellExecuteW(nullptr, L"explore", ctx->host->GetUserDataDir().c_str(),
                          nullptr, nullptr, SW_SHOWNORMAL);
          }
          break;
        }
        case kCmdOpenLogDir: {
          if (ctx->host) {
            ShellExecuteW(nullptr, L"explore", ctx->host->GetLogDir().c_str(),
                          nullptr, nullptr, SW_SHOWNORMAL);
          }
          break;
        }
        case kCmdAbout: {
          MessageBoxW(nullptr,
                      L"离线拼音输入法 (Offline Pinyin) v1.1.1\n\n"
                      L"• 100% 本地离线运行，零云端上传与遥测\n"
                      L"• 原生 Windows TSF + Direct2D Fluent 界面\n"
                      L"• 核心引擎：librime + 雾凇词库 + 万象离线语法模型\n"
                      L"• 快捷键：Shift 切中英 | Enter 上屏原码 | Ctrl+. 切标点 | Ctrl+Shift+F 切简繁\n"
                      L"• 扩展模式：V 模式（数字/大写金额/日期/算式/Unicode）| U 模式（笔画/拆字/符号）",
                      L"关于 离线拼音", MB_OK | MB_ICONINFORMATION);
          break;
        }
        case kCmdExit:
          PostQuitMessage(0);
          break;
        default:
          break;
      }
      return 0;
    }
    default:
      return DefWindowProcW(hwnd, msg, wParam, lParam);
  }
}

}  // namespace
}  // namespace opime

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE /*hPrev*/, LPWSTR lpCmdLine, int /*nCmdShow*/) {
  opime::EnablePerMonitorDpiAwareness();

  std::wstring cmd = lpCmdLine ? lpCmdLine : L"";
  if (cmd.find(L"--quit") != std::wstring::npos) {
    opime::IpcServer::SendShutdownToRunningInstance();
    return 0;
  }

  if (cmd.find(L"--deploy") != std::wstring::npos) {
    // 同步预编译全部离线词库与语法模型索引（由安装程序或命令行调用）
    opime::RimeHost host;
    bool ok = host.Initialize(true);
    host.Finalize();
    return ok ? 0 : 1;
  }

  // 单实例保护
  HANDLE mutex = CreateMutexW(nullptr, TRUE, opime::kMutexName);
  if (mutex && GetLastError() == ERROR_ALREADY_EXISTS) {
    CloseHandle(mutex);
    return 0;
  }

  CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

  opime::RimeHost host;
  if (!host.LoadRimeDll()) {
    MessageBoxW(nullptr, L"无法加载核心引擎 rime.dll，请重新运行安装程序。",
                opime::kProductNameZh, MB_OK | MB_ICONERROR);
    if (mutex) CloseHandle(mutex);
    CoUninitialize();
    return 1;
  }

  opime::CandidateWindow cand_wnd;
  cand_wnd.Create(hInstance);

  opime::TrayIcon tray;
  opime::AppContext app_ctx{&host, &cand_wnd, &tray};

  WNDCLASSEXW wc{};
  wc.cbSize = sizeof(wc);
  wc.lpfnWndProc = opime::ControlWndProc;
  wc.hInstance = hInstance;
  wc.lpszClassName = opime::kControlWndClass;
  RegisterClassExW(&wc);

  HWND ctrl_hwnd = CreateWindowExW(0, opime::kControlWndClass, opime::kProductNameZh,
                                   0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, hInstance, &app_ctx);
  tray.Create(ctrl_hwnd, hInstance);

  opime::IpcServer::Callbacks cbs;
  cbs.on_state_changed = [ctrl_hwnd](const opime::EngineStateReply& st) {
    auto* copy = new opime::EngineStateReply(st);
    if (!PostMessageW(ctrl_hwnd, opime::kWmEngineState, 0, reinterpret_cast<LPARAM>(copy))) {
      delete copy;
    }
  };
  cbs.on_caret_moved = [ctrl_hwnd](const RECT& rc) {
    auto* copy = new RECT(rc);
    if (!PostMessageW(ctrl_hwnd, opime::kWmCaretRect, 0, reinterpret_cast<LPARAM>(copy))) {
      delete copy;
    }
  };
  cbs.on_hide_ui = [ctrl_hwnd]() {
    PostMessageW(ctrl_hwnd, opime::kWmHideUi, 0, 0);
  };
  cbs.on_shutdown = [ctrl_hwnd]() {
    PostMessageW(ctrl_hwnd, opime::kWmShutdown, 0, 0);
  };

  // 先立即启动 Named Pipe 监听（毫秒级就绪），再异步预热 Rime 词库与语法模型
  opime::IpcServer server(host, std::move(cbs));
  server.Start();
  host.StartInitializeAsync(false);

  MSG msg{};
  while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }

  server.Stop();
  tray.Destroy();
  cand_wnd.Destroy();
  if (ctrl_hwnd) DestroyWindow(ctrl_hwnd);
  host.Finalize();

  if (mutex) CloseHandle(mutex);
  CoUninitialize();
  return 0;
}
