#include <cstdio>
#include <cstdlib>
#include "mac_keymap.h"

using namespace opime;

static int g_pass = 0;

static void Check(bool cond, const char* name) {
  if (!cond) {
    std::fprintf(stderr, "[FAIL] %s\n", name);
    std::exit(1);
  }
  ++g_pass;
}

int main() {
  // 1. Cmd 组合键放行给 macOS 系统
  {
    MacKeyInput in{};
    in.keycode = 0x08;  // C
    in.ch = 'c';
    in.cmd_down = true;
    auto r = TranslateMacKeyToRime(in);
    Check(!r.valid, "Cmd+C passes through to macOS");
  }

  // 2. 左右 Shift 按下与抬起（支持 Shift 单击切中英）
  {
    MacKeyInput in{};
    in.keycode = 0x38;  // Left Shift
    auto r = TranslateMacKeyToRime(in);
    Check(r.valid && r.keycode == 0xFFE1 && r.mask == 0, "macOS Left Shift down -> XK_Shift_L");

    in.keycode = 0x3C;  // Right Shift
    in.is_key_up = true;
    in.shift_down = true;
    r = TranslateMacKeyToRime(in);
    Check(r.valid && r.keycode == 0xFFE2 && (r.mask & kMacRimeReleaseMask) && (r.mask & kMacRimeShiftMask),
          "macOS Right Shift up -> XK_Shift_R | Release");
  }

  // 3. Ctrl + . 切换中英标点
  {
    MacKeyInput in{};
    in.keycode = 0x2F;
    in.ch_ignoring_mod = '.';
    in.ctrl_down = true;
    auto r = TranslateMacKeyToRime(in);
    Check(r.valid && r.keycode == '.' && (r.mask & kMacRimeControlMask), "Ctrl+. -> '.' | Control");
  }

  // 4. Ctrl + Shift + F 切换简繁
  {
    MacKeyInput in{};
    in.keycode = 0x03;
    in.ch_ignoring_mod = 'f';
    in.ctrl_down = true;
    in.shift_down = true;
    auto r = TranslateMacKeyToRime(in);
    Check(r.valid && r.keycode == 'F' && (r.mask & kMacRimeControlMask) && (r.mask & kMacRimeShiftMask),
          "Ctrl+Shift+F -> 'F' | Ctrl | Shift");
  }

  // 5. Shift + Space 切换全半角
  {
    MacKeyInput in{};
    in.keycode = 0x31;
    in.shift_down = true;
    auto r = TranslateMacKeyToRime(in);
    Check(r.valid && r.keycode == 0x20 && (r.mask & kMacRimeShiftMask), "Shift+Space -> 0x20 | Shift");
  }

  // 6. macOS Delete(BackSpace) / ForwardDelete / Return / F4 / 小键盘
  {
    MacKeyInput bs{}; bs.keycode = 0x33;
    Check(TranslateMacKeyToRime(bs).keycode == 0xFF08, "macOS Delete(0x33) -> XK_BackSpace");

    MacKeyInput del{}; del.keycode = 0x75;
    Check(TranslateMacKeyToRime(del).keycode == 0xFFFF, "macOS ForwardDelete(0x75) -> XK_Delete");

    MacKeyInput ret{}; ret.keycode = 0x24;
    Check(TranslateMacKeyToRime(ret).keycode == 0xFF0D, "macOS Return(0x24) -> XK_Return");

    MacKeyInput f4{}; f4.keycode = 0x76;
    Check(TranslateMacKeyToRime(f4).keycode == 0xFFC1, "macOS F4(0x76) -> XK_F4");

    MacKeyInput kp9{}; kp9.keycode = 0x5C;
    Check(TranslateMacKeyToRime(kp9).keycode == 0xFFB9, "macOS KP_9 -> XK_KP_9");
  }

  std::printf("macOS IME keymap unit tests: %d passed, 0 failed\n", g_pass);
  return 0;
}
