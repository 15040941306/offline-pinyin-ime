#import "input_controller.h"
#import "candidate_panel.h"
#import "mac_keymap.h"
#import "rime_engine.h"
#include <algorithm>

@implementation OfflinePinyinController {
  uintptr_t _sessionId;
  NSEventModifierFlags _lastModifiers;
  id _currentClient;
}

- (instancetype)initWithServer:(IMKServer*)server delegate:(id)delegate client:(id)inputClient {
  self = [super initWithServer:server delegate:delegate client:inputClient];
  if (self) {
    _sessionId = opime::MacRimeEngine::Instance().CreateSession();
    _lastModifiers = 0;
    _currentClient = inputClient;
  }
  return self;
}

- (void)dealloc {
  if (_sessionId != 0) {
    opime::MacRimeEngine::Instance().DestroySession(_sessionId);
    _sessionId = 0;
  }
}

- (NSUInteger)recognizedEvents:(id)sender {
  (void)sender;
  return NSEventMaskKeyDown | NSEventMaskFlagsChanged;
}

- (void)activateServer:(id)sender {
  _currentClient = sender;
  if (_sessionId == 0) {
    _sessionId = opime::MacRimeEngine::Instance().CreateSession();
  }
  _lastModifiers = [NSEvent modifierFlags];
}

- (void)deactivateServer:(id)sender {
  (void)sender;
  opime::MacCandidatePanel::Shared().Hide();
  if (_sessionId != 0) {
    opime::MacEngineState st{};
    opime::MacRimeEngine::Instance().ClearComposition(_sessionId, st);
  }
}

- (void)commitComposition:(id)sender {
  _currentClient = sender;
  if (_sessionId == 0) return;
  opime::MacEngineState st{};
  if (opime::MacRimeEngine::Instance().CommitComposition(_sessionId, st)) {
    [self applyState:st client:sender];
  }
}

- (NSRect)queryCaretRectForClient:(id)client {
  NSRect lineRect = NSZeroRect;
  if ([client respondsToSelector:@selector(firstRectForCharacterRange:actualRange:)]) {
    @try {
      NSRange actual = NSMakeRange(0, 0);
      lineRect = [client firstRectForCharacterRange:NSMakeRange(0, 0) actualRange:&actual];
    } @catch (NSException*) {
    }
  }
  if (NSEqualRects(lineRect, NSZeroRect) &&
      [client respondsToSelector:@selector(attributesForCharacterIndex:lineHeightRectangle:)]) {
    @try {
      [client attributesForCharacterIndex:0 lineHeightRectangle:&lineRect];
    } @catch (NSException*) {
    }
  }
  if (NSEqualRects(lineRect, NSZeroRect)) {
    NSPoint mouse = [NSEvent mouseLocation];
    lineRect = NSMakeRect(mouse.x, mouse.y, 2, 22);
  }
  return lineRect;
}

- (void)applyState:(const opime::MacEngineState&)st client:(id)client {
  if (!client) client = _currentClient;
  if (!client) return;

  if (!st.commit_text.empty()) {
    NSString* commitStr = [NSString stringWithUTF8String:st.commit_text.c_str()];
    if (commitStr.length > 0) {
      [client insertText:commitStr replacementRange:NSMakeRange(NSNotFound, 0)];
    }
  }

  if (st.is_composing && !st.preedit.empty()) {
    NSString* preStr = [NSString stringWithUTF8String:st.preedit.c_str()] ?: @"";
    size_t clamped = static_cast<size_t>(std::max<int32_t>(0, st.caret_pos));
    clamped = std::min<size_t>(clamped, st.preedit.size());
    NSString* prefix = [[NSString alloc] initWithBytes:st.preedit.data()
                                                length:clamped
                                              encoding:NSUTF8StringEncoding];
    NSUInteger utf16Caret = prefix ? prefix.length : preStr.length;

    NSDictionary* attrs = [self markForStyle:kTSMHiliteSelectedRawText
                                     atRange:NSMakeRange(0, preStr.length)];
    NSAttributedString* marked = [[NSAttributedString alloc] initWithString:preStr attributes:attrs];
    [client setMarkedText:marked
           selectionRange:NSMakeRange(utf16Caret, 0)
         replacementRange:NSMakeRange(NSNotFound, 0)];

    NSRect caretRect = [self queryCaretRectForClient:client];
    __weak OfflinePinyinController* weakSelf = self;
    opime::MacCandidatePanel::Shared().Update(
        st, caretRect,
        [weakSelf](int idx) {
          OfflinePinyinController* strongSelf = weakSelf;
          if (!strongSelf || strongSelf->_sessionId == 0) return;
          opime::MacEngineState next{};
          if (opime::MacRimeEngine::Instance().SelectCandidateOnCurrentPage(strongSelf->_sessionId, idx, next)) {
            [strongSelf applyState:next client:strongSelf->_currentClient];
          }
        },
        [weakSelf](bool backward) {
          OfflinePinyinController* strongSelf = weakSelf;
          if (!strongSelf || strongSelf->_sessionId == 0) return;
          opime::MacEngineState next{};
          if (opime::MacRimeEngine::Instance().ChangePage(strongSelf->_sessionId, backward, next)) {
            [strongSelf applyState:next client:strongSelf->_currentClient];
          }
        });
  } else {
    [client setMarkedText:@""
           selectionRange:NSMakeRange(0, 0)
         replacementRange:NSMakeRange(NSNotFound, 0)];
    opime::MacCandidatePanel::Shared().Hide();
  }
}

- (BOOL)handleEvent:(NSEvent*)event client:(id)sender {
  if (!event) return NO;
  _currentClient = sender;
  if (_sessionId == 0) {
    _sessionId = opime::MacRimeEngine::Instance().CreateSession();
    if (_sessionId == 0) return NO;
  }

  NSEventType type = event.type;
  NSEventModifierFlags mods = event.modifierFlags;

  opime::MacKeyInput in{};
  in.keycode = event.keyCode;
  in.shift_down = (mods & NSEventModifierFlagShift) != 0;
  in.ctrl_down = (mods & NSEventModifierFlagControl) != 0;
  in.alt_down = (mods & NSEventModifierFlagOption) != 0;
  in.cmd_down = (mods & NSEventModifierFlagCommand) != 0;
  in.caps_lock_on = (mods & NSEventModifierFlagCapsLock) != 0;

  if (type == NSEventTypeFlagsChanged) {
    NSEventModifierFlags changed = mods ^ _lastModifiers;
    _lastModifiers = mods;

    bool is_release = false;
    if (event.keyCode == 0x38 || event.keyCode == 0x3C) {
      is_release = (mods & NSEventModifierFlagShift) == 0;
    } else if (event.keyCode == 0x3B || event.keyCode == 0x3E) {
      is_release = (mods & NSEventModifierFlagControl) == 0;
    } else if (event.keyCode == 0x3A || event.keyCode == 0x3D) {
      is_release = (mods & NSEventModifierFlagOption) == 0;
    } else if (event.keyCode == 0x39) {
      is_release = (mods & NSEventModifierFlagCapsLock) == 0;
    } else if ((changed & NSEventModifierFlagShift) != 0) {
      is_release = (mods & NSEventModifierFlagShift) == 0;
      in.keycode = 0x38;
    } else {
      return NO;
    }

    in.is_key_up = is_release;
    if (is_release && (in.keycode == 0x38 || in.keycode == 0x3C)) {
      // Shift 抬起时带 Shift+Release 掩码（对齐 librime ascii_composer 语义）
      in.shift_down = true;
    }

    auto rk = opime::TranslateMacKeyToRime(in);
    if (!rk.valid) return NO;
    opime::MacEngineState st{};
    if (opime::MacRimeEngine::Instance().ProcessKey(_sessionId, rk.keycode, rk.mask, st)) {
      if (st.handled || !st.commit_text.empty() || st.is_composing) {
        [self applyState:st client:sender];
      }
    }
    return NO;  // 始终放行 flagsChanged 以维持系统修饰键状态一致
  }

  if (type != NSEventTypeKeyDown) {
    return NO;
  }

  NSString* chars = event.characters;
  NSString* charsNoMod = event.charactersIgnoringModifiers;
  if (chars.length == 1) {
    unichar c = [chars characterAtIndex:0];
    if (c >= 0x20 && c <= 0x7E) in.ch = c;
  }
  if (charsNoMod.length == 1) {
    unichar c = [charsNoMod characterAtIndex:0];
    if (c >= 0x20 && c <= 0x7E) in.ch_ignoring_mod = c;
  }

  auto rk = opime::TranslateMacKeyToRime(in);
  if (!rk.valid) return NO;

  opime::MacEngineState st{};
  if (!opime::MacRimeEngine::Instance().ProcessKey(_sessionId, rk.keycode, rk.mask, st)) {
    return NO;
  }

  if (st.handled || !st.commit_text.empty()) {
    [self applyState:st client:sender];
  }
  return st.handled ? YES : NO;
}

#pragma mark - 菜单栏输入法菜单

- (NSMenu*)menu {
  NSMenu* m = [[NSMenu alloc] initWithTitle:@"离线拼音"];
  [m addItemWithTitle:@"切换中/英文模式 (Shift)" action:@selector(menuToggleAscii:) keyEquivalent:@""];
  [m addItemWithTitle:@"切换中/英文标点 (Ctrl+.)" action:@selector(menuTogglePunct:) keyEquivalent:@""];
  [m addItemWithTitle:@"切换简/繁体中文 (Ctrl+Shift+F)" action:@selector(menuToggleTrad:) keyEquivalent:@""];
  [m addItem:[NSMenuItem separatorItem]];
  [m addItemWithTitle:@"重新部署离线词库" action:@selector(menuRedeploy:) keyEquivalent:@""];
  [m addItemWithTitle:@"打开用户配置文件夹" action:@selector(menuOpenUserDir:) keyEquivalent:@""];
  [m addItem:[NSMenuItem separatorItem]];
  [m addItemWithTitle:@"关于 离线拼音 v1.1.1" action:@selector(menuAbout:) keyEquivalent:@""];
  return m;
}

- (void)menuToggleAscii:(id)sender {
  (void)sender;
  bool v = false;
  if (_sessionId) opime::MacRimeEngine::Instance().ToggleOption(_sessionId, "ascii_mode", v);
}

- (void)menuTogglePunct:(id)sender {
  (void)sender;
  bool v = false;
  if (_sessionId) opime::MacRimeEngine::Instance().ToggleOption(_sessionId, "ascii_punct", v);
}

- (void)menuToggleTrad:(id)sender {
  (void)sender;
  bool v = false;
  if (_sessionId) opime::MacRimeEngine::Instance().ToggleOption(_sessionId, "traditionalization", v);
}

- (void)menuRedeploy:(id)sender {
  (void)sender;
  opime::MacCandidatePanel::Shared().Hide();
  opime::MacRimeEngine::Instance().Redeploy();
  _sessionId = opime::MacRimeEngine::Instance().CreateSession();
}

- (void)menuOpenUserDir:(id)sender {
  (void)sender;
  NSString* dir = [NSString stringWithUTF8String:opime::MacRimeEngine::Instance().GetUserDataDir().c_str()];
  if (dir) [[NSWorkspace sharedWorkspace] openURL:[NSURL fileURLWithPath:dir]];
}

- (void)menuAbout:(id)sender {
  (void)sender;
  NSAlert* alert = [[NSAlert alloc] init];
  alert.messageText = @"离线拼音输入法 (Offline Pinyin) v1.1.1";
  alert.informativeText =
      @"• 100% 本地离线运行，零云端上传与遥测\n"
      @"• 原生 macOS InputMethodKit + Cocoa Vibrancy 候选栏\n"
      @"• 核心引擎：librime 1.19.0 + 雾凇大词库 + 万象离线语法模型\n"
      @"• 快捷键：Shift 切中英 | Enter 上屏原码 | Ctrl+. 切标点 | Ctrl+Shift+F 切简繁\n"
      @"• 扩展模式：V 模式（数字/人民币大写/日期/算式/Unicode）| U 模式（笔画/拆字/符号）";
  [alert runModal];
}

@end
