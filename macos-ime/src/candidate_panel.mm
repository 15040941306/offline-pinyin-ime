#import "candidate_panel.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace {

struct MacHitBox {
  NSRect rect;
  int index;  // 0..4 候选，-10 上一页，-11 下一页
};

static NSColor* ColorHex(uint32_t hex, CGFloat alpha = 1.0) {
  return [NSColor colorWithSRGBRed:((hex >> 16) & 0xFF) / 255.0
                             green:((hex >> 8) & 0xFF) / 255.0
                              blue:(hex & 0xFF) / 255.0
                             alpha:alpha];
}

static BOOL IsDarkAppearance(NSView* view) {
  NSAppearance* app = view ? view.effectiveAppearance : NSApp.effectiveAppearance;
  NSAppearanceName match = [app bestMatchFromAppearancesWithNames:@[
    NSAppearanceNameAqua,
    NSAppearanceNameDarkAqua,
  ]];
  return [match isEqualToString:NSAppearanceNameDarkAqua];
}

}  // namespace

@interface OPCandidateView : NSView {
 @public
  opime::MacEngineState _state;
  std::vector<MacHitBox> _hitBoxes;
  std::function<void(int)> _onSelect;
  std::function<void(bool)> _onPage;
  int _hoveredIndex;
  NSSize _idealSize;
}
- (void)updateWithState:(const opime::MacEngineState&)state
               onSelect:(std::function<void(int)>)onSelect
                 onPage:(std::function<void(bool)>)onPage;
- (NSSize)idealSize;
@end

@implementation OPCandidateView

- (instancetype)initWithFrame:(NSRect)frame {
  self = [super initWithFrame:frame];
  if (self) {
    _hoveredIndex = -1;
    _idealSize = NSMakeSize(220, 68);
  }
  return self;
}

- (BOOL)isFlipped {
  return YES;
}

- (BOOL)acceptsFirstMouse:(NSEvent*)event {
  (void)event;
  return YES;
}

- (NSDictionary<NSAttributedStringKey, id>*)preeditAttrs:(BOOL)dark {
  return @{
    NSFontAttributeName : [NSFont systemFontOfSize:13.0 weight:NSFontWeightRegular],
    NSForegroundColorAttributeName : dark ? ColorHex(0xE8E8E8) : ColorHex(0x202020),
  };
}

- (NSDictionary<NSAttributedStringKey, id>*)candAttrs:(BOOL)dark {
  return @{
    NSFontAttributeName : [NSFont fontWithName:@"PingFangSC-Regular" size:15.0]
                              ?: [NSFont systemFontOfSize:15.0],
    NSForegroundColorAttributeName : dark ? ColorHex(0xF5F5F5) : ColorHex(0x1A1A1A),
  };
}

- (NSDictionary<NSAttributedStringKey, id>*)labelAttrs:(BOOL)dark highlighted:(BOOL)hi {
  NSColor* color = hi ? (dark ? ColorHex(0x60CDFF) : ColorHex(0x0067C0))
                      : (dark ? ColorHex(0xA6A6A6) : ColorHex(0x5C5C5C));
  return @{
    NSFontAttributeName : [NSFont systemFontOfSize:13.0 weight:NSFontWeightMedium],
    NSForegroundColorAttributeName : color,
  };
}

- (NSDictionary<NSAttributedStringKey, id>*)commentAttrs:(BOOL)dark {
  return @{
    NSFontAttributeName : [NSFont systemFontOfSize:12.0 weight:NSFontWeightRegular],
    NSForegroundColorAttributeName : dark ? ColorHex(0x9A9A9A) : ColorHex(0x6B6B6B),
  };
}

- (BOOL)isVAlphaMode {
  return _state.raw_input.size() >= 2 && _state.raw_input[0] == 'v' &&
         ((_state.raw_input[1] >= '0' && _state.raw_input[1] <= '9') ||
          _state.raw_input[1] == '(');
}

- (void)updateWithState:(const opime::MacEngineState&)state
               onSelect:(std::function<void(int)>)onSelect
                 onPage:(std::function<void(bool)>)onPage {
  _state = state;
  _onSelect = std::move(onSelect);
  _onPage = std::move(onPage);
  _hoveredIndex = -1;
  _hitBoxes.clear();

  BOOL dark = IsDarkAppearance(self);
  auto pAttrs = [self preeditAttrs:dark];
  auto cAttrs = [self candAttrs:dark];
  auto lAttrs = [self labelAttrs:dark highlighted:NO];
  auto mAttrs = [self commentAttrs:dark];

  const CGFloat padX = 10.0;
  const CGFloat padY = 8.0;
  const CGFloat preeditH = 20.0;
  const CGFloat rowGap = 5.0;
  const CGFloat candH = 30.0;
  const CGFloat candGap = 6.0;
  const CGFloat itemPadX = 10.0;

  NSString* preStr = [NSString stringWithUTF8String:_state.preedit.c_str()] ?: @"";
  CGFloat preW = [preStr sizeWithAttributes:pAttrs].width;

  BOOL vAlpha = [self isVAlphaMode];
  CGFloat curX = padX;
  CGFloat candTop = padY + preeditH + rowGap;

  for (size_t i = 0; i < _state.candidates.size(); ++i) {
    NSString* lbl = vAlpha
                        ? [NSString stringWithFormat:@"%c", static_cast<char>('a' + i)]
                        : [NSString stringWithFormat:@"%zu", i + 1];
    NSString* txt = [NSString stringWithUTF8String:_state.candidates[i].text.c_str()] ?: @"";
    NSString* cmt = [NSString stringWithUTF8String:_state.candidates[i].comment.c_str()] ?: @"";

    CGFloat wLbl = std::ceil([lbl sizeWithAttributes:lAttrs].width);
    CGFloat wTxt = std::ceil([txt sizeWithAttributes:cAttrs].width);
    CGFloat wCmt = cmt.length > 0 ? (std::ceil([cmt sizeWithAttributes:mAttrs].width) + 5.0) : 0.0;
    CGFloat itemW = itemPadX + wLbl + 6.0 + wTxt + wCmt + itemPadX;

    _hitBoxes.push_back({NSMakeRect(curX, candTop, itemW, candH), static_cast<int>(i)});
    curX += itemW + candGap;
  }

  CGFloat arrowW = 18.0;
  _hitBoxes.push_back({NSMakeRect(curX + 2.0, candTop, arrowW, candH), -10});
  curX += arrowW + 4.0;
  _hitBoxes.push_back({NSMakeRect(curX, candTop, arrowW, candH), -11});
  curX += arrowW + padX;

  CGFloat totalW = std::max<CGFloat>({curX, preW + padX * 2.0 + 24.0, 180.0});
  CGFloat totalH = padY + preeditH + rowGap + candH + padY;
  _idealSize = NSMakeSize(std::ceil(totalW), std::ceil(totalH));

  [self setFrameSize:_idealSize];
  [self setNeedsDisplay:YES];
}

- (NSSize)idealSize {
  return _idealSize;
}

- (void)drawRect:(NSRect)dirtyRect {
  (void)dirtyRect;
  BOOL dark = IsDarkAppearance(self);

  // 柔和 Fluent 边框
  NSBezierPath* border = [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(self.bounds, 0.5, 0.5)
                                                         xRadius:10.0
                                                         yRadius:10.0];
  [border setLineWidth:1.0];
  [(dark ? ColorHex(0x505050, 0.75) : ColorHex(0xD8D8D8, 0.9)) setStroke];
  [border stroke];

  // 顶部预编辑编码
  NSString* preStr = [NSString stringWithUTF8String:_state.preedit.c_str()] ?: @"";
  if (preStr.length > 0) {
    [preStr drawAtPoint:NSMakePoint(12.0, 7.0) withAttributes:[self preeditAttrs:dark]];
  }

  BOOL vAlpha = [self isVAlphaMode];
  auto cAttrs = [self candAttrs:dark];
  auto mAttrs = [self commentAttrs:dark];

  for (const auto& hb : _hitBoxes) {
    if (hb.index >= 0 && hb.index < static_cast<int>(_state.candidates.size())) {
      BOOL isHi = (hb.index == _state.highlighted_index);
      BOOL isHov = (!isHi && hb.index == _hoveredIndex);

      if (isHi) {
        NSBezierPath* bg = [NSBezierPath bezierPathWithRoundedRect:hb.rect xRadius:6.0 yRadius:6.0];
        [(dark ? ColorHex(0xFFFFFF, 0.12) : ColorHex(0x000000, 0.07)) setFill];
        [bg fill];

        // Win11 Fluent 标志性蓝色左侧强调竖条
        NSRect pillRect = NSMakeRect(hb.rect.origin.x + 2.0, hb.rect.origin.y + 6.0,
                                     3.0, hb.rect.size.height - 12.0);
        NSBezierPath* pill = [NSBezierPath bezierPathWithRoundedRect:pillRect xRadius:1.5 yRadius:1.5];
        [(dark ? ColorHex(0x60CDFF) : ColorHex(0x0067C0)) setFill];
        [pill fill];
      } else if (isHov) {
        NSBezierPath* bg = [NSBezierPath bezierPathWithRoundedRect:hb.rect xRadius:6.0 yRadius:6.0];
        [(dark ? ColorHex(0xFFFFFF, 0.06) : ColorHex(0x000000, 0.04)) setFill];
        [bg fill];
      }

      NSString* lbl = vAlpha
                          ? [NSString stringWithFormat:@"%c", static_cast<char>('a' + hb.index)]
                          : [NSString stringWithFormat:@"%d", hb.index + 1];
      NSString* txt = [NSString stringWithUTF8String:_state.candidates[hb.index].text.c_str()] ?: @"";
      NSString* cmt = [NSString stringWithUTF8String:_state.candidates[hb.index].comment.c_str()] ?: @"";

      auto lAttrs = [self labelAttrs:dark highlighted:isHi];
      CGFloat x = hb.rect.origin.x + 10.0;
      [lbl drawAtPoint:NSMakePoint(x, hb.rect.origin.y + 6.0) withAttributes:lAttrs];
      x += std::ceil([lbl sizeWithAttributes:lAttrs].width) + 6.0;

      [txt drawAtPoint:NSMakePoint(x, hb.rect.origin.y + 4.5) withAttributes:cAttrs];
      x += std::ceil([txt sizeWithAttributes:cAttrs].width) + 5.0;

      if (cmt.length > 0) {
        [cmt drawAtPoint:NSMakePoint(x, hb.rect.origin.y + 7.0) withAttributes:mAttrs];
      }
    } else if (hb.index == -10 || hb.index == -11) {
      BOOL enabled = (hb.index == -10) ? (_state.page_no > 0) : (!_state.is_last_page);
      NSString* arrow = (hb.index == -10) ? @"‹" : @"›";
      NSColor* col = enabled ? (dark ? ColorHex(0xD8D8D8) : ColorHex(0x444444))
                             : (dark ? ColorHex(0x606060) : ColorHex(0xC0C0C0));
      NSDictionary* aAttrs = @{
        NSFontAttributeName : [NSFont systemFontOfSize:16.0 weight:NSFontWeightRegular],
        NSForegroundColorAttributeName : col,
      };
      [arrow drawAtPoint:NSMakePoint(hb.rect.origin.x + 4.0, hb.rect.origin.y + 3.0)
          withAttributes:aAttrs];
    }
  }
}

- (void)mouseDown:(NSEvent*)event {
  NSPoint pt = [self convertPoint:event.locationInWindow fromView:nil];
  for (const auto& hb : _hitBoxes) {
    if (NSPointInRect(pt, hb.rect)) {
      if (hb.index >= 0 && _onSelect) {
        _onSelect(hb.index);
      } else if (hb.index == -10 && _state.page_no > 0 && _onPage) {
        _onPage(true);
      } else if (hb.index == -11 && !_state.is_last_page && _onPage) {
        _onPage(false);
      }
      break;
    }
  }
}

- (void)scrollWheel:(NSEvent*)event {
  if (!_onPage) return;
  if (event.scrollingDeltaY > 2.0 && _state.page_no > 0) {
    _onPage(true);
  } else if (event.scrollingDeltaY < -2.0 && !_state.is_last_page) {
    _onPage(false);
  }
}

@end

namespace opime {

MacCandidatePanel& MacCandidatePanel::Shared() {
  static MacCandidatePanel inst;
  return inst;
}

MacCandidatePanel::MacCandidatePanel() = default;

void MacCandidatePanel::EnsureWindow() {
  if (panel_) return;

  NSRect frame = NSMakeRect(0, 0, 220, 68);
  panel_ = [[NSPanel alloc]
      initWithContentRect:frame
                styleMask:(NSWindowStyleMaskBorderless | NSWindowStyleMaskNonactivatingPanel)
                  backing:NSBackingStoreBuffered
                    defer:NO];
  [panel_ setLevel:kCGPopUpMenuWindowLevel];
  [panel_ setOpaque:NO];
  [panel_ setBackgroundColor:[NSColor clearColor]];
  [panel_ setHasShadow:YES];
  [panel_ setHidesOnDeactivate:NO];
  [panel_ setIgnoresMouseEvents:NO];
  [panel_ setCollectionBehavior:(NSWindowCollectionBehaviorCanJoinAllSpaces |
                                 NSWindowCollectionBehaviorFullScreenAuxiliary)];

  NSVisualEffectView* effect = [[NSVisualEffectView alloc] initWithFrame:frame];
  effect.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
  effect.material = NSVisualEffectMaterialPopover;
  effect.blendingMode = NSVisualEffectBlendingModeBehindWindow;
  effect.state = NSVisualEffectStateActive;
  effect.wantsLayer = YES;
  effect.layer.cornerRadius = 10.0;
  effect.layer.masksToBounds = YES;

  OPCandidateView* view = [[OPCandidateView alloc] initWithFrame:frame];
  view.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
  [effect addSubview:view];

  [panel_ setContentView:effect];
  content_view_ = view;
}

void MacCandidatePanel::Update(const MacEngineState& state, NSRect caret_rect,
                               std::function<void(int)> on_select,
                               std::function<void(bool)> on_page) {
  if (!state.is_composing || (state.preedit.empty() && state.candidates.empty())) {
    Hide();
    return;
  }

  EnsureWindow();
  OPCandidateView* view = static_cast<OPCandidateView*>(content_view_);
  [view updateWithState:state onSelect:std::move(on_select) onPage:std::move(on_page)];
  NSSize sz = [view idealSize];

  // 寻找光标所在屏幕并进行边界防裁切（Cocoa 坐标系原点在左下角）
  NSScreen* targetScreen = [NSScreen mainScreen];
  for (NSScreen* scr in [NSScreen screens]) {
    if (NSPointInRect(caret_rect.origin, scr.frame)) {
      targetScreen = scr;
      break;
    }
  }
  NSRect visible = targetScreen ? targetScreen.visibleFrame : NSMakeRect(0, 0, 1440, 900);

  CGFloat gap = 6.0;
  CGFloat x = caret_rect.origin.x;
  CGFloat y = caret_rect.origin.y - sz.height - gap;
  if (y < visible.origin.y) {
    y = caret_rect.origin.y + std::max<CGFloat>(caret_rect.size.height, 20.0) + gap;
  }
  if (y + sz.height > NSMaxY(visible)) {
    y = NSMaxY(visible) - sz.height;
  }
  if (x + sz.width > NSMaxX(visible)) {
    x = NSMaxX(visible) - sz.width;
  }
  if (x < visible.origin.x) {
    x = visible.origin.x;
  }

  [panel_ setFrame:NSMakeRect(x, y, sz.width, sz.height) display:YES];
  [panel_ orderFrontRegardless];
}

void MacCandidatePanel::Hide() {
  if (panel_) {
    [panel_ orderOut:nil];
  }
}

}  // namespace opime
