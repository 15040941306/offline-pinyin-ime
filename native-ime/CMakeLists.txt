cmake_minimum_required(VERSION 3.20)
project(OfflinePinyinIME VERSION 1.1.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

if(WIN32)
  add_compile_definitions(UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS)
  if(MSVC)
    add_compile_options(/utf-8)
  endif()

  # 原生 Windows TSF COM DLL（零外部依赖，支持 x64 与 x86）
  add_library(OfflinePinyinTSF SHARED
    src/common/keymap.cpp
    src/tsf/ipc_client.cpp
    src/tsf/text_service.cpp
    src/tsf/tsf_dll.cpp
    src/tsf/tsf.rc
    src/tsf/tsf.def
  )
  target_include_directories(OfflinePinyinTSF PRIVATE include src)
  target_link_libraries(OfflinePinyinTSF PRIVATE user32 advapi32 ole32 oleaut32 shell32 uuid)

  # 原生 Windows 引擎宿主 + Direct2D Fluent UI + 系统托盘
  add_executable(OfflinePinyinCore WIN32
    src/core/main.cpp
    src/core/rime_host.cpp
    src/core/ipc_server.cpp
    src/core/candidate_window.cpp
    src/core/tray_icon.cpp
    src/core/core.rc
  )
  target_include_directories(OfflinePinyinCore PRIVATE
    include
    src
    ${CMAKE_SOURCE_DIR}/../third_party/librime/dist/include
  )
  target_link_libraries(OfflinePinyinCore PRIVATE
    user32 gdi32 shell32 advapi32 ole32 d2d1 dwrite
  )

  # Windows 真机 IPC + SDDL + librime + TSF COM 端到端集成测试（供 64 位 CI 执行）
  if(CMAKE_SIZEOF_VOID_P EQUAL 8)
    add_executable(OfflinePinyinWinTest
      tests/test_win_ipc_tsf.cpp
      src/core/rime_host.cpp
      src/core/ipc_server.cpp
      src/tsf/ipc_client.cpp
    )
    target_include_directories(OfflinePinyinWinTest PRIVATE
      include
      src
      ${CMAKE_SOURCE_DIR}/../third_party/librime/dist/include
    )
    target_link_libraries(OfflinePinyinWinTest PRIVATE
      user32 shell32 advapi32 ole32 uuid
    )
  endif()
endif()
