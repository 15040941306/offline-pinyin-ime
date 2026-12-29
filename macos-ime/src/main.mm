#import <Carbon/Carbon.h>
#import <Cocoa/Cocoa.h>
#import <InputMethodKit/InputMethodKit.h>
#include <cstdio>
#include <cstring>
#include "rime_engine.h"

// 关键修复：在 -fobjc-arc + Release (-O3) 下必须使用静态强引用持有 IMKServer，
// 否则局部变量 server 会在 [NSApp run] 前被 ARC 提前释放销毁导致输入法完全无响应！
static IMKServer* g_imkServer = nil;

static int RegisterInputSourceForCurrentUser(void) {
  @autoreleasepool {
    NSURL* bundleURL = [[NSBundle mainBundle] bundleURL];
    if (!bundleURL) return 1;
    OSStatus regStatus = TISRegisterInputSource((__bridge CFURLRef)bundleURL);
    std::printf("TISRegisterInputSource status: %d\n", static_cast<int>(regStatus));

    NSArray<NSString*>* targetIDs = @[
      @"com.offlinepinyin.inputmethod.OfflinePinyin",
      @"com.offlinepinyin.inputmethod.OfflinePinyin.zhHans",
    ];
    for (NSString* srcID in targetIDs) {
      NSDictionary* filter = @{
        (__bridge NSString*)kTISPropertyInputSourceID : srcID
      };
      CFArrayRef sources = TISCreateInputSourceList((__bridge CFDictionaryRef)filter, true);
      if (sources) {
        CFIndex count = CFArrayGetCount(sources);
        for (CFIndex i = 0; i < count; ++i) {
          TISInputSourceRef src = (TISInputSourceRef)CFArrayGetValueAtIndex(sources, i);
          OSStatus enStatus = TISEnableInputSource(src);
          std::printf("TISEnableInputSource(%s)[%ld] status: %d\n",
                      [srcID UTF8String], static_cast<long>(i), static_cast<int>(enStatus));
        }
        CFRelease(sources);
      }
    }
    return 0;
  }
}

int main(int argc, char* argv[]) {
  @autoreleasepool {
    for (int i = 1; i < argc; ++i) {
      if (std::strcmp(argv[i], "--deploy") == 0) {
        bool ok = opime::MacRimeEngine::Instance().Initialize(true);
        opime::MacRimeEngine::Instance().Finalize();
        return ok ? 0 : 1;
      }
      if (std::strcmp(argv[i], "--smoke-test") == 0) {
        return opime::MacRimeEngine::Instance().RunSmokeTest() ? 0 : 1;
      }
      if (std::strcmp(argv[i], "--register") == 0) {
        return RegisterInputSourceForCurrentUser();
      }
    }

    // 先初始化 NSApplication 并立即建立全局强引用 IMKServer，避免慢速词库初始化触发系统超时
    [NSApplication sharedApplication];

    NSString* identifier = [[NSBundle mainBundle] bundleIdentifier];
    NSString* connectionName =
        [[NSBundle mainBundle] objectForInfoDictionaryKey:@"InputMethodConnectionName"];
    if (!connectionName) {
      connectionName = @"OfflinePinyin_1_Connection";
    }

    g_imkServer = [[IMKServer alloc] initWithName:connectionName bundleIdentifier:identifier];
    if (!g_imkServer) {
      std::fprintf(stderr, "Failed to create IMKServer\n");
      return 1;
    }

    // 异步预热 librime 离线词库与万象语法模型
    opime::MacRimeEngine::Instance().StartInitializeAsync(false);

    [NSApp run];

    g_imkServer = nil;
    opime::MacRimeEngine::Instance().Finalize();
    return 0;
  }
}
