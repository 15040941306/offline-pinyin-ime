#import <Carbon/Carbon.h>
#import <Cocoa/Cocoa.h>
#import <InputMethodKit/InputMethodKit.h>
#include <cstdio>
#include <cstring>
#include "rime_engine.h"

static int RegisterInputSourceForCurrentUser(void) {
  @autoreleasepool {
    NSURL* bundleURL = [[NSBundle mainBundle] bundleURL];
    if (!bundleURL) return 1;
    OSStatus regStatus = TISRegisterInputSource((__bridge CFURLRef)bundleURL);
    std::printf("TISRegisterInputSource status: %d\n", static_cast<int>(regStatus));

    NSDictionary* filter = @{
      (__bridge NSString*)kTISPropertyInputSourceID : @"com.offlinepinyin.inputmethod.OfflinePinyin"
    };
    CFArrayRef sources = TISCreateInputSourceList((__bridge CFDictionaryRef)filter, true);
    if (sources) {
      CFIndex count = CFArrayGetCount(sources);
      for (CFIndex i = 0; i < count; ++i) {
        TISInputSourceRef src = (TISInputSourceRef)CFArrayGetValueAtIndex(sources, i);
        OSStatus enStatus = TISEnableInputSource(src);
        std::printf("TISEnableInputSource[%ld] status: %d\n", static_cast<long>(i),
                    static_cast<int>(enStatus));
      }
      CFRelease(sources);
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

    opime::MacRimeEngine::Instance().Initialize(false);

    NSString* identifier = [[NSBundle mainBundle] bundleIdentifier];
    NSString* connectionName =
        [[NSBundle mainBundle] objectForInfoDictionaryKey:@"InputMethodConnectionName"];
    if (!connectionName) {
      connectionName = @"OfflinePinyin_1_Connection";
    }

    IMKServer* server = [[IMKServer alloc] initWithName:connectionName bundleIdentifier:identifier];
    if (!server) {
      std::fprintf(stderr, "Failed to create IMKServer\n");
      return 1;
    }

    [NSApplication sharedApplication];
    [NSApp run];

    opime::MacRimeEngine::Instance().Finalize();
    return 0;
  }
}
