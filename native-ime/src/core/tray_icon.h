#pragma once

#include <windows.h>
#include <shellapi.h>

namespace opime {

inline constexpr UINT kWmTrayNotify = WM_APP + 100;
inline constexpr UINT kWmEngineState = WM_APP + 101;
inline constexpr UINT kWmCaretRect = WM_APP + 102;
inline constexpr UINT kWmHideUi = WM_APP + 103;
inline constexpr UINT kWmShutdown = WM_APP + 104;

inline constexpr UINT kCmdToggleAscii = 2001;
inline constexpr UINT kCmdTogglePunct = 2002;
inline constexpr UINT kCmdToggleTrad = 2003;
inline constexpr UINT kCmdRedeploy = 2004;
inline constexpr UINT kCmdOpenUserDir = 2005;
inline constexpr UINT kCmdOpenLogDir = 2008;
inline constexpr UINT kCmdAbout = 2006;
inline constexpr UINT kCmdExit = 2007;

class TrayIcon {
 public:
  TrayIcon() = default;
  ~TrayIcon();

  bool Create(HWND owner, HINSTANCE hinst);
  void Destroy();
  void SetAsciiMode(bool ascii_mode);
  void ShowContextMenu();

 private:
  HWND owner_ = nullptr;
  HICON icon_zh_ = nullptr;
  HICON icon_en_ = nullptr;
  NOTIFYICONDATAW nid_{};
  bool added_ = false;
  bool ascii_mode_ = false;
};

}  // namespace opime
