#pragma once

#include <cstdint>

namespace opime {

inline constexpr int32_t kMacRimeShiftMask = 1 << 0;
inline constexpr int32_t kMacRimeLockMask = 1 << 1;
inline constexpr int32_t kMacRimeControlMask = 1 << 2;
inline constexpr int32_t kMacRimeAltMask = 1 << 3;
inline constexpr int32_t kMacRimeSuperMask = 1 << 6;
inline constexpr int32_t kMacRimeReleaseMask = 1 << 30;

struct MacKeyInput {
  uint16_t keycode = 0;         // macOS CGKeyCode / NSEvent.keyCode
  uint32_t ch = 0;              // NSEvent.characters 首字符（ASCII 可打印字符或 0）
  uint32_t ch_ignoring_mod = 0; // NSEvent.charactersIgnoringModifiers 首字符
  bool is_key_up = false;
  bool shift_down = false;
  bool ctrl_down = false;
  bool alt_down = false;
  bool cmd_down = false;
  bool caps_lock_on = false;
};

struct MacRimeKeyOut {
  int32_t keycode = 0;
  int32_t mask = 0;
  bool valid = false;
};

// 将 macOS 键盘事件转换为 librime X11 KeySym + Mask
MacRimeKeyOut TranslateMacKeyToRime(const MacKeyInput& in);

}  // namespace opime
