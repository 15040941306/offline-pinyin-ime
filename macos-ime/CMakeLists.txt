cmake_minimum_required(VERSION 3.20)
project(OfflinePinyinMac VERSION 1.1.0 LANGUAGES CXX OBJCXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OBJCXX_STANDARD 20)
set(CMAKE_OBJCXX_STANDARD_REQUIRED ON)

if(APPLE)
  set(LIBRIME_DIST "${CMAKE_SOURCE_DIR}/../third_party/librime-macos/dist" CACHE PATH "Path to librime macOS dist")

  add_executable(OfflinePinyin
    src/mac_keymap.cpp
    src/rime_engine.mm
    src/candidate_panel.mm
    src/input_controller.mm
    src/main.mm
  )
  target_include_directories(OfflinePinyin PRIVATE
    include
    src
    "${LIBRIME_DIST}/include"
  )
  target_compile_options(OfflinePinyin PRIVATE
    -fobjc-arc
    -Wall
    -Wextra
  )
  target_link_libraries(OfflinePinyin PRIVATE
    "${LIBRIME_DIST}/lib/librime.1.dylib"
    "-framework Cocoa"
    "-framework InputMethodKit"
    "-framework Carbon"
  )
  set_target_properties(OfflinePinyin PROPERTIES
    BUILD_RPATH "@executable_path/../Frameworks"
    INSTALL_RPATH "@executable_path/../Frameworks"
  )
endif()
