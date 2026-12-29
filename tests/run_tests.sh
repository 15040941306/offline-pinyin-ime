#!/usr/bin/env bash
# 本地运行全套验证（41 项 Lua 单测 + 19 项 C++20 按键/协议单测 + 80 项真实 librime 端到端测试）
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"

echo "=== [1/4] Lua 单元测试 ==="
lua5.4 "${SCRIPT_DIR}/test_lua_units.lua"

echo "=== [2/4] C++20 按键映射与 IPC 协议单元测试 ==="
TMP_CPP="$(mktemp /tmp/test_keymap_protocol.XXXXXX)"
g++ -std=c++20 -O2 -Wall -Wextra -Werror \
  -I"${REPO_ROOT}/native-ime/include" \
  "${REPO_ROOT}/native-ime/src/common/keymap.cpp" \
  "${REPO_ROOT}/native-ime/tests/test_keymap_protocol.cpp" \
  -o "${TMP_CPP}"
"${TMP_CPP}"
rm -f "${TMP_CPP}"

echo "=== [3/4] 构建 Rime 方案与词库 ==="
mkdir -p "${REPO_ROOT}/rime/build"
rime_deployer --build "${REPO_ROOT}/rime" /usr/share/rime-data

echo "=== [4/4] librime 端到端行为测试 ==="
TMP_BIN="$(mktemp /tmp/test_rime_e2e.XXXXXX)"
trap 'rm -f "${TMP_BIN}"' EXIT
gcc -O2 -Wall -Werror "${SCRIPT_DIR}/test_rime_e2e.c" -lrime -o "${TMP_BIN}"
"${TMP_BIN}"
