#include "mac_keymap.h"

namespace opime {
namespace {

// 标准 X11 KeySym
constexpr int32_t kXkBackSpace = 0xFF08;
constexpr int32_t kXkTab = 0xFF09;
constexpr int32_t kXkReturn = 0xFF0D;
constexpr int32_t kXkEscape = 0xFF1B;
constexpr int32_t kXkHome = 0xFF50;
constexpr int32_t kXkLeft = 0xFF51;
constexpr int32_t kXkUp = 0xFF52;
constexpr int32_t kXkRight = 0xFF53;
constexpr int32_t kXkDown = 0xFF54;
constexpr int32_t kXkPrior = 0xFF55;
constexpr int32_t kXkNext = 0xFF56;
constexpr int32_t kXkEnd = 0xFF57;
constexpr int32_t kXkKpEnter = 0xFF8D;
constexpr int32_t kXkKpMultiply = 0xFFAA;
constexpr int32_t kXkKpAdd = 0xFFAB;
constexpr int32_t kXkKpSubtract = 0xFFAD;
constexpr int32_t kXkKpDecimal = 0xFFAE;
constexpr int32_t kXkKpDivide = 0xFFAF;
constexpr int32_t kXkKp0 = 0xFFB0;
constexpr int32_t kXkF1 = 0xFFBE;
constexpr int32_t kXkShiftL = 0xFFE1;
constexpr int32_t kXkShiftR = 0xFFE2;
constexpr int32_t kXkControlL = 0xFFE3;
constexpr int32_t kXkControlR = 0xFFE4;
constexpr int32_t kXkCapsLock = 0xFFE5;
constexpr int32_t kXkAltL = 0xFFE9;
constexpr int32_t kXkAltR = 0xFFEA;
constexpr int32_t kXkDelete = 0xFFFF;

int32_t MapMacAnsiFallback(uint16_t kc, bool shift) {
  switch (kc) {
    case 0x2F: return shift ? '>' : '.';
    case 0x2B: return shift ? '<' : ',';
    case 0x32: return shift ? '~' : '`';
    case 0x1B: return shift ? '_' : '-';
    case 0x18: return shift ? '+' : '=';
    case 0x21: return shift ? '{' : '[';
    case 0x1E: return shift ? '}' : ']';
    case 0x2A: return shift ? '|' : '\\';
    case 0x29: return shift ? ':' : ';';
    case 0x27: return shift ? '"' : '\'';
    case 0x2C: return shift ? '?' : '/';
    case 0x03: return shift ? 'F' : 'f';
    default: return 0;
  }
}

}  // namespace

MacRimeKeyOut TranslateMacKeyToRime(const MacKeyInput& in) {
  MacRimeKeyOut out{};

  // Command 快捷键始终交给 macOS 系统（Cmd+C/V/Space/Q 等）
  if (in.cmd_down) {
    return out;
  }

  int32_t mask = 0;
  if (in.shift_down) mask |= kMacRimeShiftMask;
  if (in.caps_lock_on) mask |= kMacRimeLockMask;
  if (in.ctrl_down) mask |= kMacRimeControlMask;
  if (in.alt_down) mask |= kMacRimeAltMask;
  if (in.is_key_up) mask |= kMacRimeReleaseMask;
  out.mask = mask;

  // 1. 修饰键（支持左右 Shift 单击切中英、CapsLock 锁定）
  switch (in.keycode) {
    case 0x38: out.keycode = kXkShiftL; out.valid = true; return out;
    case 0x3C: out.keycode = kXkShiftR; out.valid = true; return out;
    case 0x3B: out.keycode = kXkControlL; out.valid = true; return out;
    case 0x3E: out.keycode = kXkControlR; out.valid = true; return out;
    case 0x3A: out.keycode = kXkAltL; out.valid = true; return out;
    case 0x3D: out.keycode = kXkAltR; out.valid = true; return out;
    case 0x39: out.keycode = kXkCapsLock; out.valid = true; return out;
    default: break;
  }

  // 2. 编辑、导航、功能与小键盘键
  switch (in.keycode) {
    case 0x24: out.keycode = kXkReturn; out.valid = true; return out;
    case 0x4C: out.keycode = kXkKpEnter; out.valid = true; return out;
    case 0x30: out.keycode = kXkTab; out.valid = true; return out;
    case 0x31: out.keycode = 0x20; out.valid = true; return out;
    case 0x33: out.keycode = kXkBackSpace; out.valid = true; return out;
    case 0x75: out.keycode = kXkDelete; out.valid = true; return out;
    case 0x35: out.keycode = kXkEscape; out.valid = true; return out;
    case 0x7B: out.keycode = kXkLeft; out.valid = true; return out;
    case 0x7C: out.keycode = kXkRight; out.valid = true; return out;
    case 0x7D: out.keycode = kXkDown; out.valid = true; return out;
    case 0x7E: out.keycode = kXkUp; out.valid = true; return out;
    case 0x73: out.keycode = kXkHome; out.valid = true; return out;
    case 0x77: out.keycode = kXkEnd; out.valid = true; return out;
    case 0x74: out.keycode = kXkPrior; out.valid = true; return out;
    case 0x79: out.keycode = kXkNext; out.valid = true; return out;
    // F1 - F12
    case 0x7A: out.keycode = kXkF1 + 0; out.valid = true; return out;
    case 0x78: out.keycode = kXkF1 + 1; out.valid = true; return out;
    case 0x63: out.keycode = kXkF1 + 2; out.valid = true; return out;
    case 0x76: out.keycode = kXkF1 + 3; out.valid = true; return out;
    case 0x60: out.keycode = kXkF1 + 4; out.valid = true; return out;
    case 0x61: out.keycode = kXkF1 + 5; out.valid = true; return out;
    case 0x62: out.keycode = kXkF1 + 6; out.valid = true; return out;
    case 0x64: out.keycode = kXkF1 + 7; out.valid = true; return out;
    case 0x65: out.keycode = kXkF1 + 8; out.valid = true; return out;
    case 0x6D: out.keycode = kXkF1 + 9; out.valid = true; return out;
    case 0x67: out.keycode = kXkF1 + 10; out.valid = true; return out;
    case 0x6F: out.keycode = kXkF1 + 11; out.valid = true; return out;
    // Keypad
    case 0x52: out.keycode = kXkKp0 + 0; out.valid = true; return out;
    case 0x53: out.keycode = kXkKp0 + 1; out.valid = true; return out;
    case 0x54: out.keycode = kXkKp0 + 2; out.valid = true; return out;
    case 0x55: out.keycode = kXkKp0 + 3; out.valid = true; return out;
    case 0x56: out.keycode = kXkKp0 + 4; out.valid = true; return out;
    case 0x57: out.keycode = kXkKp0 + 5; out.valid = true; return out;
    case 0x58: out.keycode = kXkKp0 + 6; out.valid = true; return out;
    case 0x59: out.keycode = kXkKp0 + 7; out.valid = true; return out;
    case 0x5B: out.keycode = kXkKp0 + 8; out.valid = true; return out;
    case 0x5C: out.keycode = kXkKp0 + 9; out.valid = true; return out;
    case 0x41: out.keycode = kXkKpDecimal; out.valid = true; return out;
    case 0x43: out.keycode = kXkKpMultiply; out.valid = true; return out;
    case 0x45: out.keycode = kXkKpAdd; out.valid = true; return out;
    case 0x4B: out.keycode = kXkKpDivide; out.valid = true; return out;
    case 0x4E: out.keycode = kXkKpSubtract; out.valid = true; return out;
    default: break;
  }

  // 3. Ctrl / Option 组合键（优先 charactersIgnoringModifiers，如 Ctrl+. / Ctrl+Shift+F / Ctrl+`）
  if (in.ctrl_down || in.alt_down) {
    if (in.ch_ignoring_mod >= 0x20 && in.ch_ignoring_mod <= 0x7E) {
      int32_t c = static_cast<int32_t>(in.ch_ignoring_mod);
      if (in.shift_down && c >= 'a' && c <= 'z') c -= 32;
      out.keycode = c;
      out.valid = true;
      return out;
    }
    int32_t fb = MapMacAnsiFallback(in.keycode, in.shift_down);
    if (fb != 0) {
      out.keycode = fb;
      out.valid = true;
      return out;
    }
    return out;
  }

  // 4. 普通可打印 ASCII 字符
  if (in.ch >= 0x20 && in.ch <= 0x7E) {
    out.keycode = static_cast<int32_t>(in.ch);
    out.valid = true;
    return out;
  }
  if (in.ch_ignoring_mod >= 0x20 && in.ch_ignoring_mod <= 0x7E) {
    out.keycode = static_cast<int32_t>(in.ch_ignoring_mod);
    out.valid = true;
    return out;
  }

  return out;
}

}  // namespace opime
