#!/usr/bin/env bash
# 一键离线安装 rime-mspy（微软拼音高仿离线方案）到 Linux (fcitx5-rime / ibus-rime)
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
RIME_SRC="${REPO_ROOT}/rime"
FCITX5_SRC="${REPO_ROOT}/fcitx5"

TARGET="${1:-auto}"

detect_target() {
  if [[ "${TARGET}" != "auto" ]]; then
    echo "${TARGET}"
    return
  fi
  if command -v fcitx5 >/dev/null 2>&1 || [[ -d "${HOME}/.local/share/fcitx5" ]]; then
    echo "fcitx5"
  elif command -v ibus >/dev/null 2>&1 || [[ -d "${HOME}/.config/ibus" ]]; then
    echo "ibus"
  else
    echo "fcitx5"
  fi
}

FRAMEWORK="$(detect_target)"
case "${FRAMEWORK}" in
  fcitx5)
    RIME_DST="${HOME}/.local/share/fcitx5/rime"
    ;;
  ibus)
    RIME_DST="${HOME}/.config/ibus/rime"
    ;;
  *)
    echo "用法：$0 [auto|fcitx5|ibus]" >&2
    exit 1
    ;;
esac

echo "=== rime-mspy Linux (${FRAMEWORK}-rime) 离线安装 ==="

# 检查关键 librime 插件
if ! ldconfig -p 2>/dev/null | grep -q "librime-lua" && ! find /usr/lib* -name "librime-lua.so" 2>/dev/null | grep -q .; then
  echo "[提示] 未检测到 librime-plugin-lua，V/U 模式与智能数字标点需要该插件（Debian/Ubuntu: sudo apt install librime-plugin-lua）"
fi
if ! ldconfig -p 2>/dev/null | grep -q "librime-octagram" && ! find /usr/lib* -name "librime-octagram.so" 2>/dev/null | grep -q .; then
  echo "[提示] 未检测到 librime-plugin-octagram，离线语法模型需要该插件（Debian/Ubuntu: sudo apt install librime-plugin-octagram）"
fi

# 1. 备份现有配置
if [[ -d "${RIME_DST}" ]]; then
  STAMP="$(date +%Y%m%d_%H%M%S)"
  BACKUP_DIR="${RIME_DST}.backup.${STAMP}"
  echo "[1/4] 备份现有 Rime 配置到：${BACKUP_DIR}"
  cp -a "${RIME_DST}" "${BACKUP_DIR}"
else
  mkdir -p "${RIME_DST}"
fi

# 2. 复制离线配置
echo "[2/4] 复制离线词库、语法模型与 Lua 插件到：${RIME_DST}"
if command -v rsync >/dev/null 2>&1; then
  rsync -a \
    --exclude='build' \
    --exclude='user.yaml' \
    --exclude='installation.yaml' \
    --exclude='*.userdb' \
    "${RIME_SRC}/" "${RIME_DST}/"
else
  cp -a "${RIME_SRC}/." "${RIME_DST}/"
  rm -rf "${RIME_DST}/build" "${RIME_DST}/user.yaml" "${RIME_DST}/installation.yaml" "${RIME_DST}"/*.userdb
fi

# 3. 安装 Fcitx5 Windows 11 微软拼音 Fluent 浅色/深色皮肤
if [[ "${FRAMEWORK}" == "fcitx5" ]]; then
  THEME_DST="${HOME}/.local/share/fcitx5/themes"
  echo "[3/4] 安装 Fcitx5 Win11 Fluent 浅色/深色主题到：${THEME_DST}"
  mkdir -p "${THEME_DST}"
  cp -a "${FCITX5_SRC}/themes/mspy-fluent-light" "${THEME_DST}/"
  cp -a "${FCITX5_SRC}/themes/mspy-fluent-dark" "${THEME_DST}/"

  CLASSICUI_CONF="${HOME}/.config/fcitx5/conf/classicui.conf"
  if [[ ! -f "${CLASSICUI_CONF}" ]]; then
    mkdir -p "$(dirname "${CLASSICUI_CONF}")"
    cp "${FCITX5_SRC}/classicui.conf" "${CLASSICUI_CONF}"
    echo "      已写入默认横排与主题配置：${CLASSICUI_CONF}"
  else
    echo "      检测到已有 ${CLASSICUI_CONF}（未覆盖），可在 Fcitx5 设置 -> 经典用户界面中选择主题 MSPY Fluent Light / Dark 并取消勾选「竖排候选列表」。"
  fi
else
  echo "[3/4] 已写入 ibus_rime.custom.yaml（默认启用横排候选栏）。"
fi

# 4. 预编译并重载输入法
echo "[4/4] 正在重新部署..."
if command -v rime_deployer >/dev/null 2>&1 && [[ -d /usr/share/rime-data ]]; then
  rime_deployer --build "${RIME_DST}" /usr/share/rime-data
fi

if [[ "${FRAMEWORK}" == "fcitx5" ]]; then
  if command -v fcitx5-remote >/dev/null 2>&1 && fcitx5-remote >/dev/null 2>&1; then
    fcitx5-remote -r || true
  fi
  echo "安装完成！如未立即生效，请右键状态栏 Fcitx5 图标 -> Rime -> 重新部署。"
else
  if command -v ibus >/dev/null 2>&1; then
    ibus restart || true
  fi
  echo "安装完成！请在 IBus 中选择 Rime 并点击「部署」。"
fi
