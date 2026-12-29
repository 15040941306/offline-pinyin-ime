cmake_minimum_required(VERSION 3.20)
project(OfflinePinyinLinux VERSION 1.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(PkgConfig REQUIRED)
pkg_check_modules(RIME REQUIRED IMPORTED_TARGET rime)
pkg_check_modules(IBUS IMPORTED_TARGET ibus-1.0)
pkg_check_modules(FCITX5CORE IMPORTED_TARGET Fcitx5Core)

# 共享 librime 会话引擎库
add_library(opime_linux_common STATIC
  common/rime_session_mgr.cpp
)
set_target_properties(opime_linux_common PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(opime_linux_common PUBLIC common)
target_link_libraries(opime_linux_common PUBLIC PkgConfig::RIME)
target_compile_options(opime_linux_common PRIVATE -Wall -Wextra)

# 命令行部署与自检工具
add_executable(offline-pinyin-ctl
  cli/offline_pinyin_ctl.cpp
)
target_link_libraries(offline-pinyin-ctl PRIVATE opime_linux_common)
target_compile_options(offline-pinyin-ctl PRIVATE -Wall -Wextra)

# 原生 IBus 引擎 (零 ibus-rime 代码)
if(IBUS_FOUND)
  add_executable(ibus-engine-offline-pinyin
    ibus/main.cpp
  )
  target_link_libraries(ibus-engine-offline-pinyin PRIVATE opime_linux_common PkgConfig::IBUS)
  target_compile_options(ibus-engine-offline-pinyin PRIVATE -Wall -Wextra)
endif()

# 原生 Fcitx5 插件 (零 fcitx5-rime 代码)
if(FCITX5CORE_FOUND)
  add_library(offlinepinyin SHARED
    fcitx5/offline_pinyin_engine.cpp
  )
  target_link_libraries(offlinepinyin PRIVATE opime_linux_common PkgConfig::FCITX5CORE)
  target_compile_options(offlinepinyin PRIVATE -Wall -Wextra)
  set_target_properties(offlinepinyin PROPERTIES PREFIX "lib")
endif()
