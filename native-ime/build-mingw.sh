#!/usr/bin/env bash
# 在 Linux 上使用 MinGW-w64 + NSIS 一键交叉编译：
#   1. OfflinePinyinTSF_x64.dll (64位 Windows TSF COM 组件)
#   2. OfflinePinyinTSF_x86.dll (32位 Windows TSF COM 兼容组件)
#   3. OfflinePinyinCore.exe    (64位 librime 宿主 + Direct2D Win11 Fluent UI + 托盘)
#   4. dist/OfflinePinyin-1.0.0-Setup.exe (商业级单文件离线 Windows 安装程序)
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
BUILD_DIR="${SCRIPT_DIR}/build"
STAGE_DATA="${BUILD_DIR}/stage_data"
DIST_DIR="${REPO_ROOT}/dist"
RIME_INC="${REPO_ROOT}/third_party/librime/dist/include"

mkdir -p "${BUILD_DIR}" "${DIST_DIR}"

COMMON_FLAGS="-std=c++20 -O2 -Wall -Wextra -DUNICODE -D_UNICODE -DWIN32_LEAN_AND_MEAN -DNOMINMAX -I${SCRIPT_DIR}/include -I${SCRIPT_DIR}/src"
STATIC_LINK="-static -static-libgcc -static-libstdc++"

echo "=== [1/5] 编译 64 位 TSF COM 组件 (OfflinePinyinTSF_x64.dll) ==="
x86_64-w64-mingw32-windres -I"${SCRIPT_DIR}/assets/icons" "${SCRIPT_DIR}/src/tsf/tsf.rc" -O coff -o "${BUILD_DIR}/tsf_x64.res"
x86_64-w64-mingw32-g++ ${COMMON_FLAGS} -shared \
  "${SCRIPT_DIR}/src/common/keymap.cpp" \
  "${SCRIPT_DIR}/src/tsf/ipc_client.cpp" \
  "${SCRIPT_DIR}/src/tsf/text_service.cpp" \
  "${SCRIPT_DIR}/src/tsf/tsf_dll.cpp" \
  "${BUILD_DIR}/tsf_x64.res" \
  "${SCRIPT_DIR}/src/tsf/tsf.def" \
  ${STATIC_LINK} -Wl,--kill-at \
  -luser32 -ladvapi32 -lole32 -loleaut32 -luuid \
  -o "${BUILD_DIR}/OfflinePinyinTSF_x64.dll"

echo "=== [2/5] 编译 32 位 TSF COM 兼容组件 (OfflinePinyinTSF_x86.dll) ==="
i686-w64-mingw32-windres -I"${SCRIPT_DIR}/assets/icons" "${SCRIPT_DIR}/src/tsf/tsf.rc" -O coff -o "${BUILD_DIR}/tsf_x86.res"
i686-w64-mingw32-g++ ${COMMON_FLAGS} -shared \
  "${SCRIPT_DIR}/src/common/keymap.cpp" \
  "${SCRIPT_DIR}/src/tsf/ipc_client.cpp" \
  "${SCRIPT_DIR}/src/tsf/text_service.cpp" \
  "${SCRIPT_DIR}/src/tsf/tsf_dll.cpp" \
  "${BUILD_DIR}/tsf_x86.res" \
  "${SCRIPT_DIR}/src/tsf/tsf.def" \
  ${STATIC_LINK} -Wl,--kill-at \
  -luser32 -ladvapi32 -lole32 -loleaut32 -luuid \
  -o "${BUILD_DIR}/OfflinePinyinTSF_x86.dll"

echo "=== [3/5] 编译 64 位核心宿主与 Direct2D Fluent UI (OfflinePinyinCore.exe) ==="
x86_64-w64-mingw32-windres -I"${SCRIPT_DIR}/assets/icons" "${SCRIPT_DIR}/src/core/core.rc" -O coff -o "${BUILD_DIR}/core_x64.res"
x86_64-w64-mingw32-g++ ${COMMON_FLAGS} -I"${RIME_INC}" -mwindows -municode \
  "${SCRIPT_DIR}/src/core/main.cpp" \
  "${SCRIPT_DIR}/src/core/rime_host.cpp" \
  "${SCRIPT_DIR}/src/core/ipc_server.cpp" \
  "${SCRIPT_DIR}/src/core/candidate_window.cpp" \
  "${SCRIPT_DIR}/src/core/tray_icon.cpp" \
  "${BUILD_DIR}/core_x64.res" \
  ${STATIC_LINK} \
  -luser32 -lgdi32 -lshell32 -ladvapi32 -lole32 -ld2d1 -ldwrite \
  -o "${BUILD_DIR}/OfflinePinyinCore.exe"

echo "=== [4/5] 准备完整离线词库、语法模型与 Lua 插件数据 ==="
rm -rf "${STAGE_DATA}"
mkdir -p "${STAGE_DATA}"
rsync -a \
  --exclude='build' \
  --exclude='user.yaml' \
  --exclude='installation.yaml' \
  --exclude='*.userdb' \
  --exclude='weasel.custom.yaml' \
  --exclude='squirrel.custom.yaml' \
  --exclude='ibus_rime.custom.yaml' \
  "${REPO_ROOT}/rime/" "${STAGE_DATA}/"

echo "=== [5/5] 使用 NSIS 打包单文件 Windows 安装程序 ==="
(cd "${SCRIPT_DIR}/installer" && makensis -V2 OfflinePinyin.nsi)

ls -lh "${BUILD_DIR}/OfflinePinyinCore.exe" \
       "${BUILD_DIR}/OfflinePinyinTSF_x64.dll" \
       "${BUILD_DIR}/OfflinePinyinTSF_x86.dll" \
       "${DIST_DIR}/OfflinePinyin-1.0.0-Setup.exe"
