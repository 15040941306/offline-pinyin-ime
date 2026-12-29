#pragma once

#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <vector>
#include "protocol.h"

namespace opime {

// 纯 Direct2D + DirectWrite 渲染的 Windows 11 Fluent 风格横排候选栏（零第三方 UI 框架）
class CandidateWindow {
 public:
  CandidateWindow() = default;
  ~CandidateWindow();

  bool Create(HINSTANCE hinst);
  void Destroy();

  void UpdateState(const EngineStateReply& state);
  void UpdateCaretRect(const RECT& caret_rc);
  void Hide();

 private:
  static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
  LRESULT HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam);

  bool EnsureDeviceResources();
  void DiscardDeviceResources();
  bool IsSystemDarkMode() const;
  void RecalcLayoutAndPosition();
  void Render();
  void InjectCandidateClick(int index);
  void InjectPageKey(bool prev_page);

  HWND hwnd_ = nullptr;
  ID2D1Factory* d2d_factory_ = nullptr;
  IDWriteFactory* dwrite_factory_ = nullptr;
  ID2D1HwndRenderTarget* target_ = nullptr;
  IDWriteTextFormat* preedit_fmt_ = nullptr;
  IDWriteTextFormat* cand_fmt_ = nullptr;
  IDWriteTextFormat* label_fmt_ = nullptr;
  IDWriteTextFormat* comment_fmt_ = nullptr;

  EngineStateReply state_{};
  RECT caret_rc_{200, 200, 202, 224};
  bool has_caret_ = false;
  bool visible_ = false;
  int hovered_index_ = -1;

  struct HitBox {
    D2D1_RECT_F rect;
    int index;  // 0..4 候选，-10 上一页，-11 下一页
  };
  std::vector<HitBox> hit_boxes_;
  float win_w_dip_ = 280.0f;
  float win_h_dip_ = 68.0f;
};

}  // namespace opime
