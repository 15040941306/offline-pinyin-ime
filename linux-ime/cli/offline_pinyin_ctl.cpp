#include <cstdio>
#include <cstring>
#include <string>
#include "rime_session_mgr.h"

static void PrintUsage() {
  std::printf(
      "Offline Pinyin IME Controller v1.1.1 (Linux)\n"
      "Usage:\n"
      "  offline-pinyin-ctl --deploy [--data-dir DIR] [--user-dir DIR]\n"
      "  offline-pinyin-ctl --smoke-test [--data-dir DIR] [--user-dir DIR]\n"
      "  offline-pinyin-ctl --version\n");
}

int main(int argc, char* argv[]) {
  bool do_deploy = false;
  bool do_smoke = false;
  std::string data_dir;
  std::string user_dir;

  for (int i = 1; i < argc; ++i) {
    if (std::strcmp(argv[i], "--deploy") == 0) {
      do_deploy = true;
    } else if (std::strcmp(argv[i], "--smoke-test") == 0) {
      do_smoke = true;
    } else if (std::strcmp(argv[i], "--version") == 0) {
      std::printf("1.1.1\n");
      return 0;
    } else if (std::strcmp(argv[i], "--data-dir") == 0 && i + 1 < argc) {
      data_dir = argv[++i];
    } else if (std::strcmp(argv[i], "--user-dir") == 0 && i + 1 < argc) {
      user_dir = argv[++i];
    } else {
      PrintUsage();
      return 1;
    }
  }

  if (do_smoke) {
    return opime::RimeSessionMgr::Instance().RunSmokeTest(data_dir, user_dir) ? 0 : 1;
  }

  if (do_deploy) {
    auto& mgr = opime::RimeSessionMgr::Instance();
    if (!mgr.Initialize(true, data_dir, user_dir)) {
      std::fprintf(stderr, "Failed to deploy offline dictionary\n");
      return 1;
    }
    std::printf("Deployed offline dictionary successfully.\n  shared: %s\n  user:   %s\n",
                mgr.GetSharedDataDir().c_str(), mgr.GetUserDataDir().c_str());
    mgr.Finalize();
    return 0;
  }

  PrintUsage();
  return 0;
}
