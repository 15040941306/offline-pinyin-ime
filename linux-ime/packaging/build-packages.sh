#!/usr/bin/env bash
# 编译 Linux 原生 IBus 引擎 + 原生 Fcitx5 插件 + 打包商业级 .deb 与跨发行版 .run 安装程序
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
LINUX_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"
REPO_ROOT="$(cd "${LINUX_DIR}/.." && pwd)"
VERSION="1.1.1"
ARCH="$(dpkg --print-architecture 2>/dev/null || echo amd64)"

BUILD_DIR="${LINUX_DIR}/build"
DIST_DIR="${REPO_ROOT}/dist"
STAGE_DATA="${BUILD_DIR}/stage_data"
DEB_ROOT="${BUILD_DIR}/deb_root"
RUN_STAGE="${BUILD_DIR}/run_stage"

mkdir -p "${BUILD_DIR}" "${DIST_DIR}"

echo "=== [1/5] 编译原生 Linux IBus 引擎、Fcitx5 插件与部署工具 ==="
cmake -S "${LINUX_DIR}" -B "${BUILD_DIR}/cmake" -DCMAKE_BUILD_TYPE=Release
cmake --build "${BUILD_DIR}/cmake" -j

echo "=== [2/5] 准备完整离线词库、万象语法模型、OpenCC 与 Lua 插件 ==="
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

echo "=== [3/5] 执行真实 Linux librime + Lua + Octagram 全链路烟雾测试并预编译词库缓存 ==="
SMOKE_USER="$(mktemp -d /tmp/opime_linux_smoke.XXXXXX)"
trap 'rm -rf "${SMOKE_USER}"' EXIT
"${BUILD_DIR}/cmake/offline-pinyin-ctl" --smoke-test --data-dir "${STAGE_DATA}" --user-dir "${SMOKE_USER}"
if [[ -d "${SMOKE_USER}/build" ]]; then
  cp -a "${SMOKE_USER}/build" "${STAGE_DATA}/build"
fi

# 准备通用安装目录树（供 .deb 和 .run 共享）
populate_tree() {
  local root="$1"
  rm -rf "${root}"
  mkdir -p \
    "${root}/usr/bin" \
    "${root}/usr/libexec" \
    "${root}/usr/lib/x86_64-linux-gnu/fcitx5" \
    "${root}/usr/share/offline-pinyin/data" \
    "${root}/usr/share/ibus/component" \
    "${root}/usr/share/fcitx5/addon" \
    "${root}/usr/share/fcitx5/inputmethod" \
    "${root}/usr/share/fcitx5/themes" \
    "${root}/usr/share/icons/hicolor/256x256/apps" \
    "${root}/usr/share/doc/offline-pinyin"

  install -m 0755 "${BUILD_DIR}/cmake/offline-pinyin-ctl" "${root}/usr/bin/offline-pinyin-ctl"
  install -m 0755 "${BUILD_DIR}/cmake/ibus-engine-offline-pinyin" "${root}/usr/libexec/ibus-engine-offline-pinyin"
  install -m 0644 "${BUILD_DIR}/cmake/libofflinepinyin.so" "${root}/usr/lib/x86_64-linux-gnu/fcitx5/libofflinepinyin.so"

  install -m 0644 "${LINUX_DIR}/ibus/offline-pinyin.xml" "${root}/usr/share/ibus/component/offline-pinyin.xml"
  install -m 0644 "${LINUX_DIR}/fcitx5/offlinepinyin.conf" "${root}/usr/share/fcitx5/addon/offlinepinyin.conf"
  install -m 0644 "${LINUX_DIR}/fcitx5/offlinepinyin-im.conf" "${root}/usr/share/fcitx5/inputmethod/offlinepinyin.conf"
  install -m 0644 "${LINUX_DIR}/assets/offline-pinyin.png" "${root}/usr/share/icons/hicolor/256x256/apps/offline-pinyin.png"
  install -m 0644 "${REPO_ROOT}/README.md" "${root}/usr/share/doc/offline-pinyin/README.md"

  cp -a "${REPO_ROOT}/fcitx5/themes/mspy-fluent-light" "${root}/usr/share/fcitx5/themes/"
  cp -a "${REPO_ROOT}/fcitx5/themes/mspy-fluent-dark" "${root}/usr/share/fcitx5/themes/"
  rsync -a "${STAGE_DATA}/" "${root}/usr/share/offline-pinyin/data/"
}

echo "=== [4/5] 打包 Debian/Ubuntu 安装包 (offline-pinyin_${VERSION}_${ARCH}.deb) ==="
populate_tree "${DEB_ROOT}"
mkdir -p "${DEB_ROOT}/DEBIAN"

INSTALLED_KB="$(du -sk "${DEB_ROOT}/usr" | awk '{print $1}')"
cat > "${DEB_ROOT}/DEBIAN/control" <<EOF
Package: offline-pinyin
Version: ${VERSION}
Section: utils
Priority: optional
Architecture: ${ARCH}
Installed-Size: ${INSTALLED_KB}
Depends: librime1t64 | librime1, librime-plugin-lua, librime-plugin-octagram, libibus-1.0-5
Recommends: ibus | fcitx5
Maintainer: OfflinePinyin <noreply@offlinepinyin.local>
Description: 100% Offline Chinese Pinyin IME (Windows Microsoft Pinyin behavior)
 Native Linux IBus engine and Fcitx5 addon directly powered by librime,
 bundled with rime-ice dictionaries and Wanxiang offline grammar model.
 Zero cloud requests, zero third-party Rime frontend wrapper code.
EOF

cat > "${DEB_ROOT}/DEBIAN/postinst" <<'EOF'
#!/bin/sh
set -e
if [ "$1" = "configure" ]; then
  if command -v ibus >/dev/null 2>&1; then
    ibus write-cache >/dev/null 2>&1 || true
  fi
  if command -v gtk-update-icon-cache >/dev/null 2>&1; then
    gtk-update-icon-cache -f -t /usr/share/icons/hicolor >/dev/null 2>&1 || true
  fi
  echo "离线拼音输入法 (offline-pinyin) 已安装完成！"
  echo "  • IBus (Ubuntu/GNOME/Fedora): 运行 'ibus restart' 后在系统设置 -> 键盘 -> 输入源中添加「中文(离线拼音)」"
  echo "  • Fcitx5 (KDE/Wayland):       重启 Fcitx5 后在输入法配置中添加「离线拼音」，主题可选 MSPY Fluent Light / Dark"
fi
exit 0
EOF

cat > "${DEB_ROOT}/DEBIAN/postrm" <<'EOF'
#!/bin/sh
set -e
if command -v ibus >/dev/null 2>&1; then
  ibus write-cache >/dev/null 2>&1 || true
fi
exit 0
EOF
chmod 0755 "${DEB_ROOT}/DEBIAN/postinst" "${DEB_ROOT}/DEBIAN/postrm"

# 使用 gzip 快速压缩构建 .deb（对已压缩的 367MB 二进制 .gram 更友好，安装秒级解压）
DEB_OUT="${DIST_DIR}/offline-pinyin_${VERSION}_${ARCH}.deb"
dpkg-deb -Zgzip -z3 --root-owner-group --build "${DEB_ROOT}" "${DEB_OUT}"

echo "=== [5/5] 打包自解压商业式安装程序 (OfflinePinyin-${VERSION}-Linux-x86_64.run) ==="
populate_tree "${RUN_STAGE}"
TAR_PAYLOAD="${BUILD_DIR}/payload.tar.gz"
tar -C "${RUN_STAGE}" -cf - usr | gzip -3 > "${TAR_PAYLOAD}"

RUN_OUT="${DIST_DIR}/OfflinePinyin-${VERSION}-Linux-x86_64.run"
cat > "${RUN_OUT}" <<'STUB'
#!/usr/bin/env bash
# 离线拼音输入法 (Offline Pinyin IME) v1.1.1 Linux 自解压安装程序
set -euo pipefail

if [[ "${EUID}" -ne 0 ]]; then
  echo "请使用 sudo 运行本安装程序：sudo bash $0" >&2
  exit 1
fi

echo "============================================================"
echo "  离线拼音输入法 (Offline Pinyin IME) v1.1.1 Linux 安装程序"
echo "============================================================"

ARCHIVE_LINE="$(awk '/^__OFFLINE_PINYIN_ARCHIVE_BELOW__$/ {print NR + 1; exit 0;}' "$0")"
echo "[1/3] 正在解压安装原生 IBus 引擎、Fcitx5 插件、Fluent 皮肤与离线大词库..."
tail -n +"${ARCHIVE_LINE}" "$0" | tar -xzf - -C /

# 生成卸载命令
cat > /usr/local/bin/offline-pinyin-uninstall <<'UNINST'
#!/usr/bin/env bash
set -euo pipefail
if [[ "${EUID}" -ne 0 ]]; then
  echo "请使用 sudo 运行卸载：sudo offline-pinyin-uninstall" >&2
  exit 1
fi
rm -rf /usr/share/offline-pinyin \
       /usr/share/doc/offline-pinyin \
       /usr/share/fcitx5/themes/mspy-fluent-light \
       /usr/share/fcitx5/themes/mspy-fluent-dark \
       /usr/bin/offline-pinyin-ctl \
       /usr/libexec/ibus-engine-offline-pinyin \
       /usr/lib/x86_64-linux-gnu/fcitx5/libofflinepinyin.so \
       /usr/share/ibus/component/offline-pinyin.xml \
       /usr/share/fcitx5/addon/offlinepinyin.conf \
       /usr/share/fcitx5/inputmethod/offlinepinyin.conf \
       /usr/share/icons/hicolor/256x256/apps/offline-pinyin.png \
       /usr/local/bin/offline-pinyin-uninstall
command -v ibus >/dev/null 2>&1 && ibus write-cache >/dev/null 2>&1 || true
echo "离线拼音输入法已彻底卸载。"
UNINST
chmod 0755 /usr/local/bin/offline-pinyin-uninstall

echo "[2/3] 正在刷新系统输入法与图标缓存..."
command -v ibus >/dev/null 2>&1 && ibus write-cache >/dev/null 2>&1 || true
command -v gtk-update-icon-cache >/dev/null 2>&1 && gtk-update-icon-cache -f -t /usr/share/icons/hicolor >/dev/null 2>&1 || true

# 为触发 sudo 的普通用户预编译词库
if [[ -n "${SUDO_USER:-}" && "${SUDO_USER}" != "root" ]]; then
  echo "[3/3] 正在为用户 ${SUDO_USER} 预编译离线词库索引..."
  su - "${SUDO_USER}" -c "/usr/bin/offline-pinyin-ctl --deploy" || true
else
  echo "[3/3] 安装完成。普通用户首次启用输入法时将自动完成本地词库初始化。"
fi

echo ""
echo "安装成功！"
echo "  • IBus 用户：运行 'ibus restart' 后在系统键盘设置中添加「离线拼音」"
echo "  • Fcitx5 用户：重启 Fcitx5 后添加「离线拼音」（皮肤可选 MSPY Fluent Light / Dark）"
echo "  • 如需卸载：sudo offline-pinyin-uninstall"
exit 0
__OFFLINE_PINYIN_ARCHIVE_BELOW__
STUB
cat "${TAR_PAYLOAD}" >> "${RUN_OUT}"
chmod 0755 "${RUN_OUT}"

sha256sum "${DEB_OUT}" "${RUN_OUT}"
ls -lh "${DEB_OUT}" "${RUN_OUT}"
