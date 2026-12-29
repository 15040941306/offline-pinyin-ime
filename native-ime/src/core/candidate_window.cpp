#include "candidate_window.h"
#include "common/utf_util.h"
#include <algorithm>
#include <cmath>
#include <string>

namespace opime {
namespace {

constexpr wchar_t kCandidateWndClass[] = L"OfflinePinyinCandidateWnd_v1";

struct FluentPalette {
  D2D1_COLOR_F bg;
  D2D1_COLOR_F border;
  D2D1_COLOR_F preedit;
  D2D1_COLOR_F text;
  D2D1_COLOR_F label;
  D2D1_COLOR_F comment;
  D2D1_COLOR_F hilite_bg;
  D2D1_COLOR_F hover_bg;
  D2D1_COLOR_F accent;
  D2D1_COLOR_F page_arrow;
  D2D1_COLOR_F page_arrow_dim;
};

D2D1_COLOR_F RgbColor(uint32_t hex, float a = 1.0f) {
  return D2D1::ColorF(
      static_cast<float>((hex >> 16) & 0xFF) / 255.0f,
      static_cast<float>((hex >> 8) & 0xFF) / 255.0f,
      static_cast<float>(hex & 0xFF) / 255.0f,
      a);
}

FluentPalette GetPalette(bool dark) {
  if (dark) {
    return {
        RgbColor(0x2C2C2C),  // bg
        RgbColor(0x454545),  // border
        RgbColor(0xE8E8E8),  // preedit
        RgbColor(0xF5F5F5),  // text
        RgbColor(0xA6A6A6),  // label
        RgbColor(0x9A9A9A),  // comment
        RgbColor(0x3D3D3D),  // hilite_bg
        RgbColor(0x353535),  // hover_bg
        RgbColor(0x60CDFF),  // accent (Win11 Dark Fluent Cyan)
        RgbColor(0xD0D0D0),  // page_arrow
        RgbColor(0x606060),  // page_arrow_dim
    };
  }
  return {
      RgbColor(0xF9F9F9),  // bg
      RgbColor(0xE2E2E2),  // border
      RgbColor(0x202020),  // preedit
      RgbColor(0x1A1A1A),  // text
      RgbColor(0x5C5C5C),  // label
      RgbColor(0x6B6B6B),  // comment
      RgbColor(0xEDEDED),  // hilite_bg
      RgbColor(0xF2F2F2),  // hover_bg
      RgbColor(0x0067C0),  // accent (Win11 Light Fluent Blue)
      RgbColor(0x444444),  // page_arrow
      RgbColor(0xC0C0C0),  // page_arrow_dim
  };
}

void ApplyWin11RoundedCorners(HWND hwnd, bool dark) {
  HMODULE dwm = LoadLibraryW(L"dwmapi.dll");
  if (!dwm) return;
  using DwmSetAttrFn = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
  auto fn = reinterpret_cast<DwmSetAttrFn>(GetProcAddress(dwm, "DwmSetWindowAttribute"));
  if (fn) {
    DWORD corner = 2;  // DWMWCP_ROUND
    fn(hwnd, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &corner, sizeof(corner));
    BOOL use_dark = dark ? TRUE : FALSE;
    fn(hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &use_dark, sizeof(use_dark));
  }
  FreeLibrary(dwm);
}

float GetWindowDpiScale(HWND hwnd) {
  HMODULE u32 = GetModuleHandleW(L"user32.dll");
  if (u32) {
    using GetDpiForWindowFn = UINT(WINAPI*)(HWND);
    auto fn = reinterpret_cast<GetDpiForWindowFn>(GetProcAddress(u32, "GetDpiForWindow"));
    if (fn && hwnd) {
      UINT dpi = fn(hwnd);
      if (dpi > 0) return static_cast<float>(dpi) / 96.0f;
    }
  }
  HDC hdc = GetDC(hwnd);
  int dpi = hdc ? GetDeviceCaps(hdc, LOGPIXELSX) : 96;
  if (hdc) ReleaseDC(hwnd, hdc);
  return static_cast<float>(dpi) / 96.0f;
}

void SendVirtualKey(WORD vk) {
  INPUT inputs[2] = {};
  inputs[0].type = INPUT_KEYBOARD;
  inputs[0].ki.wVk = vk;
  inputs[1].type = INPUT_KEYBOARD;
  inputs[1].ki.wVk = vk;
  inputs[1].ki.dwFlags = KEYEVENTF_KEYUP;
  SendInput(2, inputs, sizeof(INPUT));
}

}  // namespace

CandidateWindow::~CandidateWindow() {
  Destroy();
}

bool CandidateWindow::Create(HINSTANCE hinst) {
  if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &d2d_factory_))) {
    return false;
  }
  if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                 reinterpret_cast<IUnknown**>(&dwrite_factory_)))) {
    return false;
  }

  dwrite_factory_->CreateTextFormat(L"Microsoft YaHei UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL,
                                    DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                                    13.0f, L"zh-CN", &preedit_fmt_);
  dwrite_factory_->CreateTextFormat(L"Microsoft YaHei UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL,
                                    DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                                    15.0f, L"zh-CN", &cand_fmt_);
  dwrite_factory_->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL,
                                    DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                                    13.0f, L"en-US", &label_fmt_);
  dwrite_factory_->CreateTextFormat(L"Microsoft YaHei UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL,
                                    DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                                    12.0f, L"zh-CN", &comment_fmt_);

  if (preedit_fmt_) preedit_fmt_->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
  if (cand_fmt_) cand_fmt_->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
  if (label_fmt_) label_fmt_->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
  if (comment_fmt_) comment_fmt_->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);

  WNDCLASSEXW wc{};
  wc.cbSize = sizeof(wc);
  wc.style = CS_HREDRAW | CS_VREDRAW | CS_DROPSHADOW;
  wc.lpfnWndProc = WndProc;
  wc.hInstance = hinst;
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.lpszClassName = kCandidateWndClass;
  RegisterClassExW(&wc);

  hwnd_ = CreateWindowExW(
      WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
      kCandidateWndClass, L"", WS_POPUP,
      0, 0, 280, 68, nullptr, nullptr, hinst, this);
  if (!hwnd_) return false;

  ApplyWin11RoundedCorners(hwnd_, IsSystemDarkMode());
  return true;
}

void CandidateWindow::Destroy() {
  DiscardDeviceResources();
  if (preedit_fmt_) { preedit_fmt_->Release(); preedit_fmt_ = nullptr; }
  if (cand_fmt_) { cand_fmt_->Release(); cand_fmt_ = nullptr; }
  if (label_fmt_) { label_fmt_->Release(); label_fmt_ = nullptr; }
  if (comment_fmt_) { comment_fmt_->Release(); comment_fmt_ = nullptr; }
  if (dwrite_factory_) { dwrite_factory_->Release(); dwrite_factory_ = nullptr; }
  if (d2d_factory_) { d2d_factory_->Release(); d2d_factory_ = nullptr; }
  if (hwnd_) {
    DestroyWindow(hwnd_);
    hwnd_ = nullptr;
  }
}

bool CandidateWindow::IsSystemDarkMode() const {
  DWORD val = 1;
  DWORD sz = sizeof(val);
  if (RegGetValueW(HKEY_CURRENT_USER,
                   L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                   L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &val, &sz) == ERROR_SUCCESS) {
    return val == 0;
  }
  return false;
}

bool CandidateWindow::EnsureDeviceResources() {
  if (target_) return true;
  if (!hwnd_ || !d2d_factory_) return false;
  RECT rc{};
  GetClientRect(hwnd_, &rc);
  D2D1_SIZE_U sz = D2D1::SizeU(
      static_cast<UINT32>(std::max<LONG>(1, rc.right - rc.left)),
      static_cast<UINT32>(std::max<LONG>(1, rc.bottom - rc.top)));
  HRESULT hr = d2d_factory_->CreateHwndRenderTarget(
      D2D1::RenderTargetProperties(),
      D2D1::HwndRenderTargetProperties(hwnd_, sz, D2D1_PRESENT_OPTIONS_IMMEDIATELY),
      &target_);
  if (SUCCEEDED(hr) && target_) {
    target_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_CLEARTYPE);
    return true;
  }
  return false;
}

void CandidateWindow::DiscardDeviceResources() {
  if (target_) {
    target_->Release();
    target_ = nullptr;
  }
}

void CandidateWindow::UpdateState(const EngineStateReply& state) {
  state_ = state;
  hovered_index_ = -1;
  if (!state_.is_composing || (state_.preedit.empty() && state_.candidates.empty())) {
    Hide();
    return;
  }
  RecalcLayoutAndPosition();
  if (!visible_) {
    ApplyWin11RoundedCorners(hwnd_, IsSystemDarkMode());
    ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
    visible_ = true;
  }
  Render();
}

void CandidateWindow::UpdateCaretRect(const RECT& caret_rc) {
  caret_rc_ = caret_rc;
  has_caret_ = true;
  if (visible_) {
    RecalcLayoutAndPosition();
    Render();
  }
}

void CandidateWindow::Hide() {
  if (hwnd_ && visible_) {
    ShowWindow(hwnd_, SW_HIDE);
  }
  visible_ = false;
  hovered_index_ = -1;
}

void CandidateWindow::RecalcLayoutAndPosition() {
  if (!hwnd_ || !dwrite_factory_) return;

  auto measure = [&](const std::wstring& s, IDWriteTextFormat* fmt) -> float {
    if (s.empty() || !fmt) return 0.0f;
    IDWriteTextLayout* layout = nullptr;
    if (FAILED(dwrite_factory_->CreateTextLayout(
            s.c_str(), static_cast<UINT32>(s.size()), fmt, 1200.0f, 40.0f, &layout)) || !layout) {
      return 0.0f;
    }
    DWRITE_TEXT_METRICS m{};
    layout->GetMetrics(&m);
    layout->Release();
    return std::ceil(m.widthIncludingTrailingWhitespace);
  };

  constexpr float kPadX = 10.0f;
  constexpr float kPadY = 8.0f;
  constexpr float kPreeditH = 22.0f;
  constexpr float kCandH = 30.0f;
  constexpr float kRowGap = 4.0f;
  constexpr float kCandGap = 6.0f;
  constexpr float kItemPadX = 10.0f;

  bool is_v_alpha = state_.raw_input.size() >= 2 && state_.raw_input[0] == 'v' &&
                    ((state_.raw_input[1] >= '0' && state_.raw_input[1] <= '9') ||
                     state_.raw_input[1] == '(');

  float preedit_w = measure(Utf8ToWide(state_.preedit), preedit_fmt_);
  hit_boxes_.clear();

  float cur_x = kPadX;
  float cand_top = kPadY + kPreeditH + kRowGap;
  for (size_t i = 0; i < state_.candidates.size(); ++i) {
    std::wstring lbl = is_v_alpha ? std::wstring(1, static_cast<wchar_t>(L'a' + i))
                                  : std::to_wstring(i + 1);
    std::wstring txt = Utf8ToWide(state_.candidates[i].text);
    std::wstring cmt = Utf8ToWide(state_.candidates[i].comment);

    float w_lbl = measure(lbl, label_fmt_);
    float w_txt = measure(txt, cand_fmt_);
    float w_cmt = cmt.empty() ? 0.0f : (measure(cmt, comment_fmt_) + 5.0f);
    float item_w = kItemPadX + w_lbl + 6.0f + w_txt + w_cmt + kItemPadX;

    hit_boxes_.push_back({D2D1::RectF(cur_x, cand_top, cur_x + item_w, cand_top + kCandH),
                          static_cast<int>(i)});
    cur_x += item_w + kCandGap;
  }

  // 右侧翻页按钮 < >
  float arrow_w = 18.0f;
  hit_boxes_.push_back({D2D1::RectF(cur_x + 2.0f, cand_top, cur_x + 2.0f + arrow_w, cand_top + kCandH), -10});
  cur_x += arrow_w + 4.0f;
  hit_boxes_.push_back({D2D1::RectF(cur_x, cand_top, cur_x + arrow_w, cand_top + kCandH), -11});
  cur_x += arrow_w + kPadX;

  win_w_dip_ = std::max<float>({cur_x, preedit_w + kPadX * 2.0f + 24.0f, 180.0f});
  win_h_dip_ = kPadY + kPreeditH + kRowGap + kCandH + kPadY;

  float scale = GetWindowDpiScale(hwnd_);
  int px_w = static_cast<int>(std::ceil(win_w_dip_ * scale));
  int px_h = static_cast<int>(std::ceil(win_h_dip_ * scale));

  // 计算停靠位置并在多显示器工作区内防裁切
  POINT anchor{caret_rc_.left, caret_rc_.bottom};
  if (!has_caret_) {
    GetCursorPos(&anchor);
  }
  HMONITOR mon = MonitorFromPoint(anchor, MONITOR_DEFAULTTONEAREST);
  MONITORINFO mi{};
  mi.cbSize = sizeof(mi);
  RECT work{0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
  if (mon && GetMonitorInfoW(mon, &mi)) {
    work = mi.rcWork;
  }

  int gap_px = static_cast<int>(6.0f * scale);
  int x = anchor.x;
  int y = anchor.y + gap_px;
  if (y + px_h > work.bottom) {
    y = caret_rc_.top - px_h - gap_px;
  }
  if (y < work.top) y = work.top;
  if (x + px_w > work.right) x = work.right - px_w;
  if (x < work.left) x = work.left;

  SetWindowPos(hwnd_, HWND_TOPMOST, x, y, px_w, px_h, SWP_NOACTIVATE | SWP_NOOWNERZORDER);
  if (target_) {
    target_->Resize(D2D1::SizeU(static_cast<UINT32>(px_w), static_cast<UINT32>(px_h)));
  }
}

void CandidateWindow::Render() {
  if (!EnsureDeviceResources() || !target_) return;

  bool dark = IsSystemDarkMode();
  FluentPalette pal = GetPalette(dark);

  ID2D1SolidColorBrush* br_border = nullptr;
  ID2D1SolidColorBrush* br_preedit = nullptr;
  ID2D1SolidColorBrush* br_text = nullptr;
  ID2D1SolidColorBrush* br_label = nullptr;
  ID2D1SolidColorBrush* br_comment = nullptr;
  ID2D1SolidColorBrush* br_hilite = nullptr;
  ID2D1SolidColorBrush* br_hover = nullptr;
  ID2D1SolidColorBrush* br_accent = nullptr;
  ID2D1SolidColorBrush* br_arrow = nullptr;
  ID2D1SolidColorBrush* br_arrow_dim = nullptr;

  target_->CreateSolidColorBrush(pal.border, &br_border);
  target_->CreateSolidColorBrush(pal.preedit, &br_preedit);
  target_->CreateSolidColorBrush(pal.text, &br_text);
  target_->CreateSolidColorBrush(pal.label, &br_label);
  target_->CreateSolidColorBrush(pal.comment, &br_comment);
  target_->CreateSolidColorBrush(pal.hilite_bg, &br_hilite);
  target_->CreateSolidColorBrush(pal.hover_bg, &br_hover);
  target_->CreateSolidColorBrush(pal.accent, &br_accent);
  target_->CreateSolidColorBrush(pal.page_arrow, &br_arrow);
  target_->CreateSolidColorBrush(pal.page_arrow_dim, &br_arrow_dim);

  target_->BeginDraw();
  target_->Clear(pal.bg);

  // 外框细边
  D2D1_ROUNDED_RECT outer = D2D1::RoundedRect(
      D2D1::RectF(0.5f, 0.5f, win_w_dip_ - 0.5f, win_h_dip_ - 0.5f), 8.0f, 8.0f);
  if (br_border) target_->DrawRoundedRectangle(outer, br_border, 1.0f);

  // 顶部预编辑编码行
  std::wstring wpre = Utf8ToWide(state_.preedit);
  if (!wpre.empty() && preedit_fmt_ && br_preedit) {
    D2D1_RECT_F pre_rc = D2D1::RectF(12.0f, 8.0f, win_w_dip_ - 12.0f, 30.0f);
    target_->DrawText(wpre.c_str(), static_cast<UINT32>(wpre.size()), preedit_fmt_, pre_rc, br_preedit);
  }

  bool is_v_alpha = state_.raw_input.size() >= 2 && state_.raw_input[0] == 'v' &&
                    ((state_.raw_input[1] >= '0' && state_.raw_input[1] <= '9') ||
                     state_.raw_input[1] == '(');

  // 候选项与翻页箭头
  for (const auto& hb : hit_boxes_) {
    if (hb.index >= 0 && hb.index < static_cast<int>(state_.candidates.size())) {
      bool is_hi = (hb.index == state_.highlighted_index);
      bool is_hov = (!is_hi && hb.index == hovered_index_);
      if (is_hi && br_hilite) {
        target_->FillRoundedRectangle(D2D1::RoundedRect(hb.rect, 5.0f, 5.0f), br_hilite);
        // Windows 11 标志性左侧蓝色强调竖条
        if (br_accent) {
          D2D1_ROUNDED_RECT pill = D2D1::RoundedRect(
              D2D1::RectF(hb.rect.left + 2.0f, hb.rect.top + 6.0f,
                          hb.rect.left + 5.0f, hb.rect.bottom - 6.0f),
              1.5f, 1.5f);
          target_->FillRoundedRectangle(pill, br_accent);
        }
      } else if (is_hov && br_hover) {
        target_->FillRoundedRectangle(D2D1::RoundedRect(hb.rect, 5.0f, 5.0f), br_hover);
      }

      std::wstring lbl = is_v_alpha ? std::wstring(1, static_cast<wchar_t>(L'a' + hb.index))
                                    : std::to_wstring(hb.index + 1);
      std::wstring txt = Utf8ToWide(state_.candidates[hb.index].text);
      std::wstring cmt = Utf8ToWide(state_.candidates[hb.index].comment);

      float x = hb.rect.left + 10.0f;
      if (label_fmt_ && br_label) {
        IDWriteTextLayout* ll = nullptr;
        if (SUCCEEDED(dwrite_factory_->CreateTextLayout(
                lbl.c_str(), static_cast<UINT32>(lbl.size()), label_fmt_, 40.0f, 24.0f, &ll)) && ll) {
          DWRITE_TEXT_METRICS m{};
          ll->GetMetrics(&m);
          target_->DrawTextLayout(D2D1::Point2F(x, hb.rect.top + 6.0f), ll,
                                  is_hi && br_accent ? br_accent : br_label);
          x += std::ceil(m.widthIncludingTrailingWhitespace) + 6.0f;
          ll->Release();
        }
      }
      if (cand_fmt_ && br_text) {
        IDWriteTextLayout* tl = nullptr;
        if (SUCCEEDED(dwrite_factory_->CreateTextLayout(
                txt.c_str(), static_cast<UINT32>(txt.size()), cand_fmt_, 400.0f, 26.0f, &tl)) && tl) {
          DWRITE_TEXT_METRICS m{};
          tl->GetMetrics(&m);
          target_->DrawTextLayout(D2D1::Point2F(x, hb.rect.top + 4.5f), tl, br_text);
          x += std::ceil(m.widthIncludingTrailingWhitespace) + 5.0f;
          tl->Release();
        }
      }
      if (!cmt.empty() && comment_fmt_ && br_comment) {
        target_->DrawText(cmt.c_str(), static_cast<UINT32>(cmt.size()), comment_fmt_,
                          D2D1::RectF(x, hb.rect.top + 7.0f, hb.rect.right - 4.0f, hb.rect.bottom),
                          br_comment);
      }
    } else if (hb.index == -10 || hb.index == -11) {
      bool enabled = (hb.index == -10) ? (state_.page_no > 0) : (!state_.is_last_page);
      const wchar_t* glyph = (hb.index == -10) ? L"‹" : L"›";
      ID2D1SolidColorBrush* br = enabled ? br_arrow : br_arrow_dim;
      if (cand_fmt_ && br) {
        target_->DrawText(glyph, 1, cand_fmt_,
                          D2D1::RectF(hb.rect.left + 4.0f, hb.rect.top + 4.0f, hb.rect.right, hb.rect.bottom),
                          br);
      }
    }
  }

  HRESULT hr = target_->EndDraw();
  if (hr == static_cast<HRESULT>(D2DERR_RECREATE_TARGET)) {
    DiscardDeviceResources();
  }

  if (br_border) br_border->Release();
  if (br_preedit) br_preedit->Release();
  if (br_text) br_text->Release();
  if (br_label) br_label->Release();
  if (br_comment) br_comment->Release();
  if (br_hilite) br_hilite->Release();
  if (br_hover) br_hover->Release();
  if (br_accent) br_accent->Release();
  if (br_arrow) br_arrow->Release();
  if (br_arrow_dim) br_arrow_dim->Release();
}

void CandidateWindow::InjectCandidateClick(int index) {
  if (index < 0 || index >= 5) return;
  bool is_v_alpha = state_.raw_input.size() >= 2 && state_.raw_input[0] == 'v' &&
                    ((state_.raw_input[1] >= '0' && state_.raw_input[1] <= '9') ||
                     state_.raw_input[1] == '(');
  WORD vk = is_v_alpha ? static_cast<WORD>('A' + index) : static_cast<WORD>('1' + index);
  SendVirtualKey(vk);
}

void CandidateWindow::InjectPageKey(bool prev_page) {
  SendVirtualKey(prev_page ? VK_PRIOR : VK_NEXT);
}

LRESULT CALLBACK CandidateWindow::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
  CandidateWindow* self = nullptr;
  if (msg == WM_NCCREATE) {
    auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
    self = static_cast<CandidateWindow*>(cs->lpCreateParams);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    self->hwnd_ = hwnd;
  } else {
    self = reinterpret_cast<CandidateWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  }
  return self ? self->HandleMessage(msg, wParam, lParam)
              : DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT CandidateWindow::HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam) {
  switch (msg) {
    case WM_MOUSEACTIVATE:
      return MA_NOACTIVATE;
    case WM_PAINT: {
      PAINTSTRUCT ps{};
      BeginPaint(hwnd_, &ps);
      Render();
      EndPaint(hwnd_, &ps);
      return 0;
    }
    case WM_MOUSEMOVE: {
      float scale = GetWindowDpiScale(hwnd_);
      float mx = static_cast<float>(static_cast<short>(LOWORD(lParam))) / scale;
      float my = static_cast<float>(static_cast<short>(HIWORD(lParam))) / scale;
      int found = -1;
      for (const auto& hb : hit_boxes_) {
        if (hb.index >= 0 && mx >= hb.rect.left && mx <= hb.rect.right &&
            my >= hb.rect.top && my <= hb.rect.bottom) {
          found = hb.index;
          break;
        }
      }
      if (found != hovered_index_) {
        hovered_index_ = found;
        Render();
      }
      return 0;
    }
    case WM_LBUTTONDOWN: {
      float scale = GetWindowDpiScale(hwnd_);
      float mx = static_cast<float>(static_cast<short>(LOWORD(lParam))) / scale;
      float my = static_cast<float>(static_cast<short>(HIWORD(lParam))) / scale;
      for (const auto& hb : hit_boxes_) {
        if (mx >= hb.rect.left && mx <= hb.rect.right &&
            my >= hb.rect.top && my <= hb.rect.bottom) {
          if (hb.index >= 0) {
            InjectCandidateClick(hb.index);
          } else if (hb.index == -10 && state_.page_no > 0) {
            InjectPageKey(true);
          } else if (hb.index == -11 && !state_.is_last_page) {
            InjectPageKey(false);
          }
          break;
        }
      }
      return 0;
    }
    case WM_MOUSEWHEEL: {
      short delta = GET_WHEEL_DELTA_WPARAM(wParam);
      if (delta > 0 && state_.page_no > 0) InjectPageKey(true);
      else if (delta < 0 && !state_.is_last_page) InjectPageKey(false);
      return 0;
    }
    default:
      return DefWindowProcW(hwnd_, msg, wParam, lParam);
  }
}

}  // namespace opime
