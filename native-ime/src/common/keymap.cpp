#include "keymap.h"

namespace opime {
namespace {

// 平台无关 Windows VK 常量，确保在 Linux 也能完整编译单元测试
constexpr uint32_t kVkBack = 0x08;
constexpr uint32_t kVkTab = 0x09;
constexpr uint32_t kVkReturn = 0x0D;
constexpr uint32_t kVkShift = 0x10;
constexpr uint32_t kVkControl = 0x11;
constexpr uint32_t kVkMenu = 0x12;
constexpr uint32_t kVkCapital = 0x14;
constexpr uint32_t kVkEscape = 0x1B;
constexpr uint32_t kVkSpace = 0x20;
constexpr uint32_t kVkPrior = 0x21;
constexpr uint32_t kVkNext = 0x22;
constexpr uint32_t kVkEnd = 0x23;
constexpr uint32_t kVkHome = 0x24;
constexpr uint32_t kVkLeft = 0x25;
constexpr uint32_t kVkUp = 0x26;
constexpr uint32_t kVkRight = 0x27;
constexpr uint32_t kVkDown = 0x28;
constexpr uint32_t kVkInsert = 0x2D;
constexpr uint32_t kVkDelete = 0x2E;
constexpr uint32_t kVkNumpad0 = 0x60;
constexpr uint32_t kVkNumpad9 = 0x69;
constexpr uint32_t kVkMultiply = 0x6A;
constexpr uint32_t kVkAdd = 0x6B;
constexpr uint32_t kVkSubtract = 0x6D;
constexpr uint32_t kVkDecimal = 0x6E;
constexpr uint32_t kVkDivide = 0x6F;
constexpr uint32_t kVkF1 = 0x70;
constexpr uint32_t kVkF12 = 0x7B;
constexpr uint32_t kVkLShift = 0xA0;
constexpr uint32_t kVkRShift = 0xA1;
constexpr uint32_t kVkLControl = 0xA2;
constexpr uint32_t kVkRControl = 0xA3;
constexpr uint32_t kVkLMenu = 0xA4;
constexpr uint32_t kVkRMenu = 0xA5;
constexpr uint32_t kVkOem1 = 0xBA;       // ; :
constexpr uint32_t kVkOemPlus = 0xBB;    // = +
constexpr uint32_t kVkOemComma = 0xBC;   // , <
constexpr uint32_t kVkOemMinus = 0xBD;   // - _
constexpr uint32_t kVkOemPeriod = 0xBE;  // . >
constexpr uint32_t kVkOem2 = 0xBF;       // / ?
constexpr uint32_t kVkOem3 = 0xC0;       // ` ~
constexpr uint32_t kVkOem4 = 0xDB;       // [ {
constexpr uint32_t kVkOem5 = 0xDC;       // \ |
constexpr uint32_t kVkOem6 = 0xDD;       // ] }
constexpr uint32_t kVkOem7 = 0xDE;       // ' "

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
constexpr int32_t kXkInsert = 0xFF63;
constexpr int32_t kXkDelete = 0xFFFF;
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

int32_t MapOemVk(uint32_t vk, bool shift) {
  switch (vk) {
    case kVkOem1:      return shift ? ':' : ';';
    case kVkOemPlus:   return shift ? '+' : '=';
    case kVkOemComma:  return shift ? '<' : ',';
    case kVkOemMinus:  return shift ? '_' : '-';
    case kVkOemPeriod: return shift ? '>' : '.';
    case kVkOem2:      return shift ? '?' : '/';
    case kVkOem3:      return shift ? '~' : '`';
    case kVkOem4:      return shift ? '{' : '[';
    case kVkOem5:      return shift ? '|' : '\\';
    case kVkOem6:      return shift ? '}' : ']';
    case kVkOem7:      return shift ? '"' : '\'';
    default:           return 0;
  }
}

int32_t MapDigitVk(uint32_t vk, bool shift) {
  static constexpr char kShiftedDigits[10] = {')', '!', '@', '#', '$', '%', '^', '&', '*', '('};
  int d = static_cast<int>(vk - '0');
  if (d < 0 || d > 9) return 0;
  return shift ? static_cast<int32_t>(kShiftedDigits[d]) : static_cast<int32_t>('0' + d);
}

}  // namespace

RimeKeyOut TranslateWinKeyToRime(const WinKeyInput& in) {
  RimeKeyOut out{};
  int32_t mask = 0;
  if (in.shift_down) mask |= kRimeShiftMask;
  if (in.caps_lock_on) mask |= kRimeLockMask;
  if (in.ctrl_down) mask |= kRimeControlMask;
  if (in.alt_down) mask |= kRimeAltMask;
  if (in.win_down) mask |= kRimeSuperMask;
  if (in.is_key_up) mask |= kRimeReleaseMask;
  out.mask = mask;

  // 1. 修饰键（通过扫描码精确区分左右 Shift/Ctrl/Alt）
  if (in.vk == kVkLShift || (in.vk == kVkShift && in.scan_code != 0x36)) {
    out.keycode = kXkShiftL;
    out.valid = true;
    return out;
  }
  if (in.vk == kVkRShift || (in.vk == kVkShift && in.scan_code == 0x36)) {
    out.keycode = kXkShiftR;
    out.valid = true;
    return out;
  }
  if (in.vk == kVkLControl || in.vk == kVkControl) {
    out.keycode = kXkControlL;
    out.valid = true;
    return out;
  }
  if (in.vk == kVkRControl) {
    out.keycode = kXkControlR;
    out.valid = true;
    return out;
  }
  if (in.vk == kVkLMenu || in.vk == kVkMenu) {
    out.keycode = kXkAltL;
    out.valid = true;
    return out;
  }
  if (in.vk == kVkRMenu) {
    out.keycode = kXkAltR;
    out.valid = true;
    return out;
  }
  if (in.vk == kVkCapital) {
    out.keycode = kXkCapsLock;
    out.valid = true;
    return out;
  }

  // 2. 控制与导航键
  switch (in.vk) {
    case kVkBack:     out.keycode = kXkBackSpace; out.valid = true; return out;
    case kVkTab:      out.keycode = kXkTab; out.valid = true; return out;
    case kVkReturn:   out.keycode = kXkReturn; out.valid = true; return out;
    case kVkEscape:   out.keycode = kXkEscape; out.valid = true; return out;
    case kVkSpace:    out.keycode = 0x20; out.valid = true; return out;
    case kVkPrior:    out.keycode = kXkPrior; out.valid = true; return out;
    case kVkNext:     out.keycode = kXkNext; out.valid = true; return out;
    case kVkEnd:      out.keycode = kXkEnd; out.valid = true; return out;
    case kVkHome:     out.keycode = kXkHome; out.valid = true; return out;
    case kVkLeft:     out.keycode = kXkLeft; out.valid = true; return out;
    case kVkUp:       out.keycode = kXkUp; out.valid = true; return out;
    case kVkRight:    out.keycode = kXkRight; out.valid = true; return out;
    case kVkDown:     out.keycode = kXkDown; out.valid = true; return out;
    case kVkInsert:   out.keycode = kXkInsert; out.valid = true; return out;
    case kVkDelete:   out.keycode = kXkDelete; out.valid = true; return out;
    case kVkMultiply: out.keycode = kXkKpMultiply; out.valid = true; return out;
    case kVkAdd:      out.keycode = kXkKpAdd; out.valid = true; return out;
    case kVkSubtract: out.keycode = kXkKpSubtract; out.valid = true; return out;
    case kVkDecimal:  out.keycode = kXkKpDecimal; out.valid = true; return out;
    case kVkDivide:   out.keycode = kXkKpDivide; out.valid = true; return out;
    default: break;
  }

  // 3. 小键盘数字与功能键 F1..F12
  if (in.vk >= kVkNumpad0 && in.vk <= kVkNumpad9) {
    out.keycode = kXkKp0 + static_cast<int32_t>(in.vk - kVkNumpad0);
    out.valid = true;
    return out;
  }
  if (in.vk >= kVkF1 && in.vk <= kVkF12) {
    out.keycode = kXkF1 + static_cast<int32_t>(in.vk - kVkF1);
    out.valid = true;
    return out;
  }

  // 4. 组合快捷键（含 Ctrl/Alt 时直接基于 VK 映射，避免 Ctrl 吞掉 ToUnicodeEx 字符）
  if (in.ctrl_down || in.alt_down) {
    if (in.vk >= 'A' && in.vk <= 'Z') {
      bool upper = in.shift_down;
      out.keycode = upper ? static_cast<int32_t>(in.vk) : static_cast<int32_t>(in.vk + 32);
      out.valid = true;
      return out;
    }
    if (in.vk >= '0' && in.vk <= '9') {
      out.keycode = MapDigitVk(in.vk, in.shift_down);
      out.valid = true;
      return out;
    }
    int32_t oem = MapOemVk(in.vk, in.shift_down);
    if (oem != 0) {
      out.keycode = oem;
      out.valid = true;
      return out;
    }
  }

  // 5. 常规可打印 ASCII 字符（优先采用 ToUnicodeEx 结果，其次回退标准 US 布局映射）
  if (in.unicode_char >= 0x20 && in.unicode_char <= 0x7E) {
    out.keycode = static_cast<int32_t>(in.unicode_char);
    out.valid = true;
    return out;
  }
  if (in.vk >= 'A' && in.vk <= 'Z') {
    bool upper = in.shift_down ^ in.caps_lock_on;
    out.keycode = upper ? static_cast<int32_t>(in.vk) : static_cast<int32_t>(in.vk + 32);
    out.valid = true;
    return out;
  }
  if (in.vk >= '0' && in.vk <= '9') {
    out.keycode = MapDigitVk(in.vk, in.shift_down);
    out.valid = true;
    return out;
  }
  int32_t oem = MapOemVk(in.vk, in.shift_down);
  if (oem != 0) {
    out.keycode = oem;
    out.valid = true;
    return out;
  }

  return out;
}

}  // namespace opime
