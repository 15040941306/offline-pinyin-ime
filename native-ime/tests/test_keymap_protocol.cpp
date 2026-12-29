// native-ime/tests/test_keymap_protocol.cpp
// 单元测试：验证 Windows VK -> X11 KeySym 映射（Shift_L/R、Ctrl+.、Shift+Space、Ctrl+Shift+F、标点、小键盘）
// 以及原创二进制 Named Pipe 协议编解码一致性
#include <cassert>
#include <cstdio>
#include <iostream>
#include "keymap.h"
#include "protocol.h"

using namespace opime;

static int g_pass = 0;

static void Check(bool cond, const char* name) {
  if (!cond) {
    std::fprintf(stderr, "[FAIL] %s\n", name);
    std::exit(1);
  }
  ++g_pass;
}

static void TestKeymap() {
  // 1. Shift_L / Shift_R 精确区分 + Release 掩码
  {
    WinKeyInput in{};
    in.vk = 0x10;  // VK_SHIFT
    in.scan_code = 0x2A;  // Left Shift
    auto r = TranslateWinKeyToRime(in);
    Check(r.valid && r.keycode == 0xFFE1 && r.mask == 0, "VK_SHIFT sc=0x2A -> XK_Shift_L");
  }
  {
    WinKeyInput in{};
    in.vk = 0x10;  // VK_SHIFT
    in.scan_code = 0x36;  // Right Shift
    in.is_key_up = true;
    in.shift_down = true;
    auto r = TranslateWinKeyToRime(in);
    Check(r.valid && r.keycode == 0xFFE2 && (r.mask & kRimeReleaseMask) && (r.mask & kRimeShiftMask),
          "VK_SHIFT sc=0x36 keyup -> XK_Shift_R | Release");
  }

  // 2. Ctrl + . (切换中英标点)
  {
    WinKeyInput in{};
    in.vk = 0xBE;  // VK_OEM_PERIOD
    in.ctrl_down = true;
    auto r = TranslateWinKeyToRime(in);
    Check(r.valid && r.keycode == '.' && (r.mask & kRimeControlMask), "Ctrl+. -> '.' | Control");
  }

  // 3. Shift + Space (切换全半角)
  {
    WinKeyInput in{};
    in.vk = 0x20;
    in.shift_down = true;
    auto r = TranslateWinKeyToRime(in);
    Check(r.valid && r.keycode == 0x20 && (r.mask & kRimeShiftMask), "Shift+Space -> 0x20 | Shift");
  }

  // 4. Ctrl + Shift + F (切换简繁)
  {
    WinKeyInput in{};
    in.vk = 'F';
    in.ctrl_down = true;
    in.shift_down = true;
    auto r = TranslateWinKeyToRime(in);
    Check(r.valid && r.keycode == 'F' && (r.mask & kRimeControlMask) && (r.mask & kRimeShiftMask),
          "Ctrl+Shift+F -> 'F' | Ctrl | Shift");
  }

  // 5. - / = 翻页键与 Enter / BackSpace / Escape
  {
    WinKeyInput m{}; m.vk = 0xBD;  // VK_OEM_MINUS
    auto rm = TranslateWinKeyToRime(m);
    Check(rm.valid && rm.keycode == '-', "VK_OEM_MINUS -> '-'");

    WinKeyInput eq{}; eq.vk = 0xBB;  // VK_OEM_PLUS (=)
    auto req = TranslateWinKeyToRime(eq);
    Check(req.valid && req.keycode == '=', "VK_OEM_PLUS -> '='");

    WinKeyInput ent{}; ent.vk = 0x0D;
    auto rent = TranslateWinKeyToRime(ent);
    Check(rent.valid && rent.keycode == 0xFF0D, "VK_RETURN -> XK_Return");
  }

  // 6. Shift + ; -> ':' (用于 12:30 智能半角冒号)
  {
    WinKeyInput in{};
    in.vk = 0xBA;  // VK_OEM_1
    in.shift_down = true;
    in.unicode_char = ':';
    auto r = TranslateWinKeyToRime(in);
    Check(r.valid && r.keycode == ':' && (r.mask & kRimeShiftMask), "Shift+; -> ':'");
  }

  // 7. 小键盘数字与小数点
  {
    WinKeyInput kp5{}; kp5.vk = 0x65;  // VK_NUMPAD5
    auto r5 = TranslateWinKeyToRime(kp5);
    Check(r5.valid && r5.keycode == 0xFFB5, "VK_NUMPAD5 -> XK_KP_5");

    WinKeyInput kpd{}; kpd.vk = 0x6E;  // VK_DECIMAL
    auto rd = TranslateWinKeyToRime(kpd);
    Check(rd.valid && rd.keycode == 0xFFAE, "VK_DECIMAL -> XK_KP_Decimal");
  }
}

static void TestProtocolRoundTrip() {
  EngineStateReply orig{};
  orig.session_id = 0x123456789ABCDEF0ull;
  orig.handled = true;
  orig.is_composing = true;
  orig.ascii_mode = false;
  orig.ascii_punct = true;
  orig.full_shape = false;
  orig.is_last_page = false;
  orig.caret_pos = 7;
  orig.page_size = 5;
  orig.page_no = 2;
  orig.highlighted_index = 1;
  orig.commit_text = "今天天气真好";
  orig.preedit = "v1234";
  orig.raw_input = "v1234";
  orig.candidates = {
      {"一千二百三十四", "[a] 中文数字"},
      {"壹仟贰佰叁拾肆", "[b] 中文大写"},
      {"壹仟贰佰叁拾肆元整", "[c] 人民币大写"},
  };

  auto wire = SerializeReply(orig);
  EngineStateReply dec{};
  Check(DeserializeReply(wire.data(), wire.size(), dec), "DeserializeReply succeeds");
  Check(dec.session_id == orig.session_id, "session_id matches");
  Check(dec.handled == orig.handled && dec.is_composing == orig.is_composing, "flags match");
  Check(dec.ascii_mode == orig.ascii_mode && dec.ascii_punct == orig.ascii_punct &&
            dec.full_shape == orig.full_shape && dec.is_last_page == orig.is_last_page,
        "mode flags match");
  Check(dec.caret_pos == orig.caret_pos && dec.page_size == orig.page_size &&
            dec.page_no == orig.page_no && dec.highlighted_index == orig.highlighted_index,
        "cursor & pagination match");
  Check(dec.commit_text == orig.commit_text && dec.preedit == orig.preedit &&
            dec.raw_input == orig.raw_input,
        "UTF-8 strings match");
  Check(dec.candidates.size() == 3 && dec.candidates[2].text == "壹仟贰佰叁拾肆元整" &&
            dec.candidates[2].comment == "[c] 人民币大写",
        "candidates match");

  // 截断载荷防御测试
  EngineStateReply bad{};
  Check(!DeserializeReply(wire.data(), wire.size() / 2, bad), "truncated buffer rejected");
}

int main() {
  TestKeymap();
  TestProtocolRoundTrip();
  std::printf("Native IME C++ unit tests: %d passed, 0 failed\n", g_pass);
  return 0;
}
