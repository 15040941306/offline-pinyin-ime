#pragma once

#include <cstdint>

namespace opime {

// Rime X11 修饰键掩码（与 librime/key_event.h 一致）
inline constexpr int32_t kRimeShiftMask = 1 << 0;
inline constexpr int32_t kRimeLockMask = 1 << 1;
inline constexpr int32_t kRimeControlMask = 1 << 2;
inline constexpr int32_t kRimeAltMask = 1 << 3;
inline constexpr int32_t kRimeSuperMask = 1 << 6;
inline constexpr int32_t kRimeReleaseMask = 1 << 30;

struct WinKeyInput {
  uint32_t vk = 0;           // Windows 虚拟键码（已区分 VK_LSHIFT/VK_RSHIFT 等）
  uint32_t scan_code = 0;    // 扫描码
  uint32_t unicode_char = 0; // ToUnicodeEx 产出的 ASCII 字符（0 表示非可打印字符）
  bool is_key_up = false;
  bool shift_down = false;
  bool ctrl_down = false;
  bool alt_down = false;
  bool win_down = false;
  bool caps_lock_on = false;
};

struct RimeKeyOut {
  int32_t keycode = 0;
  int32_t mask = 0;
  bool valid = false;
};

// 将 Windows 键盘事件转换为 librime 可识别的 X11 KeySym 与 Mask
RimeKeyOut TranslateWinKeyToRime(const WinKeyInput& in);

}  // namespace opime
