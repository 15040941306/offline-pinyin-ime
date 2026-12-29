#include "tray_icon.h"
#include "app_ids.h"
#include <cstdlib>
#include <cwchar>

namespace opime {

TrayIcon::~TrayIcon() {
  Destroy();
}

bool TrayIcon::Create(HWND owner, HINSTANCE hinst) {
  owner_ = owner;
  icon_zh_ = static_cast<HICON>(LoadImageW(hinst, MAKEINTRESOURCEW(2), IMAGE_ICON, 16, 16, LR_DEFAULTCOLOR));
  icon_en_ = static_cast<HICON>(LoadImageW(hinst, MAKEINTRESOURCEW(3), IMAGE_ICON, 16, 16, LR_DEFAULTCOLOR));
  if (!icon_zh_) icon_zh_ = LoadIconW(hinst, MAKEINTRESOURCEW(1));
  if (!icon_en_) icon_en_ = icon_zh_;

  nid_.cbSize = sizeof(nid_);
  nid_.hWnd = owner_;
  nid_.uID = 1;
  nid_.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
  nid_.uCallbackMessage = kWmTrayNotify;
  nid_.hIcon = icon_zh_;
  wcsncpy(nid_.szTip, L"离线拼音（中文模式）", _countof(nid_.szTip) - 1);

  added_ = Shell_NotifyIconW(NIM_ADD, &nid_) != FALSE;
  return added_;
}

void TrayIcon::Destroy() {
  if (added_) {
    Shell_NotifyIconW(NIM_DELETE, &nid_);
    added_ = false;
  }
  if (icon_en_ && icon_en_ != icon_zh_) {
    DestroyIcon(icon_en_);
  }
  if (icon_zh_) {
    DestroyIcon(icon_zh_);
  }
  icon_zh_ = nullptr;
  icon_en_ = nullptr;
}

void TrayIcon::SetAsciiMode(bool ascii_mode) {
  if (!added_ || ascii_mode_ == ascii_mode) return;
  ascii_mode_ = ascii_mode;
  nid_.hIcon = ascii_mode_ ? icon_en_ : icon_zh_;
  wcsncpy(nid_.szTip, ascii_mode_ ? L"离线拼音（英文模式）" : L"离线拼音（中文模式）",
          _countof(nid_.szTip) - 1);
  Shell_NotifyIconW(NIM_MODIFY, &nid_);
}

void TrayIcon::ShowContextMenu() {
  if (!owner_) return;
  HMENU menu = CreatePopupMenu();
  if (!menu) return;

  AppendMenuW(menu, MF_STRING, kCmdToggleAscii,
              ascii_mode_ ? L"切换到中文模式 (Shift)" : L"切换到英文模式 (Shift)");
  AppendMenuW(menu, MF_STRING, kCmdTogglePunct, L"切换中/英文标点 (Ctrl+.)");
  AppendMenuW(menu, MF_STRING, kCmdToggleTrad, L"切换简/繁体中文 (Ctrl+Shift+F)");
  AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(menu, MF_STRING, kCmdRedeploy, L"重新部署离线词库");
  AppendMenuW(menu, MF_STRING, kCmdOpenUserDir, L"打开用户配置文件夹");
  AppendMenuW(menu, MF_STRING, kCmdOpenLogDir, L"打开诊断日志文件夹");
  AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(menu, MF_STRING, kCmdAbout, L"关于 离线拼音");
  AppendMenuW(menu, MF_STRING, kCmdExit, L"退出服务");

  POINT pt{};
  GetCursorPos(&pt);
  SetForegroundWindow(owner_);
  TrackPopupMenu(menu, TPM_RIGHTBUTTON | TPM_BOTTOMALIGN, pt.x, pt.y, 0, owner_, nullptr);
  PostMessageW(owner_, WM_NULL, 0, 0);
  DestroyMenu(menu);
}

}  // namespace opime
