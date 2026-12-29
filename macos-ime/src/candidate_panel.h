#pragma once

#import <Cocoa/Cocoa.h>
#include <functional>
#include "rime_engine.h"

namespace opime {

// 原生 Cocoa NSPanel + NSVisualEffectView 磨砂 Fluent 横排 5 候选栏（零鼠须管代码）
class MacCandidatePanel {
 public:
  static MacCandidatePanel& Shared();

  void Update(const MacEngineState& state, NSRect caret_rect,
              std::function<void(int)> on_select,
              std::function<void(bool)> on_page);
  void Hide();

 private:
  MacCandidatePanel();
  void EnsureWindow();

  NSPanel* panel_ = nil;
  NSView* content_view_ = nil;
};

}  // namespace opime
