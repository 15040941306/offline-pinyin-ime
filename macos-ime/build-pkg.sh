#!/usr/bin/env bash
# 在 macOS 上编译 Universal (arm64 + x86_64) OfflinePinyin.app、执行真机烟雾测试并构建 .pkg 安装包
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
VERSION="1.1.1"

LIBRIME_DIST="${REPO_ROOT}/third_party/librime-macos/dist"
BUILD_DIR="${SCRIPT_DIR}/build"
APP_BUNDLE="${BUILD_DIR}/OfflinePinyin.app"
PKG_ROOT="${BUILD_DIR}/pkgroot"
DIST_DIR="${REPO_ROOT}/dist"

mkdir -p "${BUILD_DIR}" "${DIST_DIR}"

echo "=== [1/6] C++20 macOS 键位映射单元测试 ==="
clang++ -std=c++20 -O2 -Wall -Wextra -Werror \
  -I"${SCRIPT_DIR}/include" \
  "${SCRIPT_DIR}/src/mac_keymap.cpp" \
  "${SCRIPT_DIR}/tests/test_mac_keymap.cpp" \
  -o "${BUILD_DIR}/test_mac_keymap"
"${BUILD_DIR}/test_mac_keymap"

echo "=== [2/6] 编译 macOS Universal (arm64 + x86_64) 主程序 ==="
cmake -S "${SCRIPT_DIR}" -B "${BUILD_DIR}/cmake" \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" \
  -DCMAKE_OSX_DEPLOYMENT_TARGET=12.0 \
  -DLIBRIME_DIST="${LIBRIME_DIST}"
cmake --build "${BUILD_DIR}/cmake" -j

echo "=== [3/6] 组装 OfflinePinyin.app (含 librime.1.dylib + Lua/Octagram 插件 + 离线词库) ==="
rm -rf "${APP_BUNDLE}"
mkdir -p "${APP_BUNDLE}/Contents/MacOS" \
         "${APP_BUNDLE}/Contents/Frameworks/rime-plugins" \
         "${APP_BUNDLE}/Contents/Resources/data" \
         "${APP_BUNDLE}/Contents/Resources/zh-Hans.lproj"

cp "${BUILD_DIR}/cmake/OfflinePinyin" "${APP_BUNDLE}/Contents/MacOS/OfflinePinyin"
cp "${SCRIPT_DIR}/resources/Info.plist" "${APP_BUNDLE}/Contents/Info.plist"
cp "${SCRIPT_DIR}/resources/menu_icon.png" "${APP_BUNDLE}/Contents/Resources/menu_icon.png"

# 生成标准 .icns 应用图标
ICONSET="${BUILD_DIR}/OfflinePinyin.iconset"
rm -rf "${ICONSET}"
mkdir -p "${ICONSET}"
SRC_PNG="${SCRIPT_DIR}/resources/icon_512.png"
sips -z 16 16     "${SRC_PNG}" --out "${ICONSET}/icon_16x16.png" >/dev/null
sips -z 32 32     "${SRC_PNG}" --out "${ICONSET}/icon_16x16@2x.png" >/dev/null
sips -z 32 32     "${SRC_PNG}" --out "${ICONSET}/icon_32x32.png" >/dev/null
sips -z 64 64     "${SRC_PNG}" --out "${ICONSET}/icon_32x32@2x.png" >/dev/null
sips -z 128 128   "${SRC_PNG}" --out "${ICONSET}/icon_128x128.png" >/dev/null
sips -z 256 256   "${SRC_PNG}" --out "${ICONSET}/icon_128x128@2x.png" >/dev/null
sips -z 256 256   "${SRC_PNG}" --out "${ICONSET}/icon_256x256.png" >/dev/null
sips -z 512 512   "${SRC_PNG}" --out "${ICONSET}/icon_256x256@2x.png" >/dev/null
iconutil -c icns "${ICONSET}" -o "${APP_BUNDLE}/Contents/Resources/OfflinePinyin.icns"

# 本地化显示名称
cat > "${APP_BUNDLE}/Contents/Resources/zh-Hans.lproj/InfoPlist.strings" <<'EOF'
"CFBundleDisplayName" = "离线拼音";
"CFBundleName" = "离线拼音";
"com.offlinepinyin.inputmethod.OfflinePinyin" = "离线拼音";
"com.offlinepinyin.inputmethod.OfflinePinyin.zhHans" = "离线拼音";
EOF

# 复制 Universal librime 及其插件
cp -L "${LIBRIME_DIST}/lib/librime.1.dylib" "${APP_BUNDLE}/Contents/Frameworks/librime.1.dylib"
cp -L "${LIBRIME_DIST}/lib/rime-plugins/"*.dylib "${APP_BUNDLE}/Contents/Frameworks/rime-plugins/"

# 修正插件 rpath，确保从 @loader_path/.. 找到 librime.1.dylib
for plg in "${APP_BUNDLE}/Contents/Frameworks/rime-plugins/"*.dylib; do
  install_name_tool -add_rpath "@loader_path/.." "${plg}" 2>/dev/null || true
done

# 复制完整离线词库、万象语法模型、OpenCC 与 Lua 插件
rsync -a \
  --exclude='build' \
  --exclude='user.yaml' \
  --exclude='installation.yaml' \
  --exclude='*.userdb' \
  --exclude='weasel.custom.yaml' \
  --exclude='squirrel.custom.yaml' \
  --exclude='ibus_rime.custom.yaml' \
  "${REPO_ROOT}/rime/" "${APP_BUNDLE}/Contents/Resources/data/"

echo "=== [4/6] 在真实 macOS 环境执行全链路烟雾测试并预编译词库缓存 ==="
SMOKE_USER="${BUILD_DIR}/smoke_user"
rm -rf "${SMOKE_USER}"
mkdir -p "${SMOKE_USER}"
codesign --force --deep --sign - "${APP_BUNDLE}"
OFFLINE_PINYIN_USER_DIR="${SMOKE_USER}" "${APP_BUNDLE}/Contents/MacOS/OfflinePinyin" --smoke-test
if [[ -d "${SMOKE_USER}/build" ]]; then
  cp -R "${SMOKE_USER}/build" "${APP_BUNDLE}/Contents/Resources/data/build"
fi
rm -rf "${SMOKE_USER}"

echo "=== [5/6] Ad-hoc 最终签名并校验 Universal 架构 ==="
codesign --force --deep --sign - "${APP_BUNDLE}"
lipo -info "${APP_BUNDLE}/Contents/MacOS/OfflinePinyin"
lipo -info "${APP_BUNDLE}/Contents/Frameworks/librime.1.dylib"

echo "=== [6/6] 构建商业级 macOS 安装程序 (.pkg) ==="
rm -rf "${PKG_ROOT}"
mkdir -p "${PKG_ROOT}/Library/Input Methods"
cp -R "${APP_BUNDLE}" "${PKG_ROOT}/Library/Input Methods/"

chmod +x "${SCRIPT_DIR}/installer/scripts/postinstall"
cp "${REPO_ROOT}/native-ime/installer/LICENSE.txt" "${SCRIPT_DIR}/installer/LICENSE.txt"

pkgbuild \
  --root "${PKG_ROOT}" \
  --identifier "com.offlinepinyin.inputmethod.OfflinePinyin" \
  --version "${VERSION}" \
  --scripts "${SCRIPT_DIR}/installer/scripts" \
  --install-location "/" \
  "${BUILD_DIR}/OfflinePinyin-component.pkg"

productbuild \
  --distribution "${SCRIPT_DIR}/installer/distribution.xml" \
  --resources "${SCRIPT_DIR}/installer" \
  --package-path "${BUILD_DIR}" \
  "${DIST_DIR}/OfflinePinyin-${VERSION}-macOS-universal.pkg"

shasum -a 256 "${DIST_DIR}/OfflinePinyin-${VERSION}-macOS-universal.pkg"
ls -lh "${DIST_DIR}/OfflinePinyin-${VERSION}-macOS-universal.pkg"
