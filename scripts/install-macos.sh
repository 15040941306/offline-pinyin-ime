#!/usr/bin/env bash
# 一键离线安装 rime-mspy（微软拼音高仿离线方案）到 macOS 鼠须管 (Squirrel)
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
RIME_SRC="${REPO_ROOT}/rime"
RIME_DST="${HOME}/Library/Rime"

if [[ ! -d "${RIME_SRC}" ]]; then
  echo "错误：未找到配置源目录 ${RIME_SRC}" >&2
  exit 1
fi

echo "=== rime-mspy macOS (鼠须管 Squirrel) 离线安装 ==="

# 1. 备份现有配置
if [[ -d "${RIME_DST}" ]]; then
  STAMP="$(date +%Y%m%d_%H%M%S)"
  BACKUP_DIR="${RIME_DST}.backup.${STAMP}"
  echo "[1/3] 备份现有 Rime 配置到：${BACKUP_DIR}"
  cp -a "${RIME_DST}" "${BACKUP_DIR}"
else
  mkdir -p "${RIME_DST}"
fi

# 2. 复制全部离线文件（跳过本机测试构建缓存与 user.yaml）
echo "[2/3] 正在复制离线词库、语法模型与 Lua 插件到：${RIME_DST}"
rsync -a \
  --exclude='build' \
  --exclude='user.yaml' \
  --exclude='installation.yaml' \
  --exclude='*.userdb' \
  "${RIME_SRC}/" "${RIME_DST}/"

# 3. 触发鼠须管重新部署
SQUIRREL_BIN="/Library/Input Methods/Squirrel.app/Contents/MacOS/Squirrel"
echo "[3/3] 尝试自动触发鼠须管重新部署..."
if [[ -x "${SQUIRREL_BIN}" ]]; then
  "${SQUIRREL_BIN}" --reload
  echo "部署指令已发送（首次编译大词库约需 20~40 秒，完成后右上角通知栏将提示就绪）。"
else
  echo "未检测到鼠须管安装路径，请先安装 Squirrel 后点击菜单栏「重新部署」。"
fi
