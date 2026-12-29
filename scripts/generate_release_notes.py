#!/usr/bin/env python3
"""根据多平台 SHA256SUMS.txt 生成 GitHub Release 中文发布说明。"""
import os
import sys


def main() -> None:
    if len(sys.argv) != 3:
        sys.exit("Usage: generate_release_notes.py <SHA256SUMS.txt> <output.md>")
    sums_path, out_path = sys.argv[1], sys.argv[2]
    ver = os.environ.get("APP_VERSION", "1.1.1")

    sums = {}
    with open(sums_path, "r", encoding="utf-8") as f:
        for line in f:
            parts = line.strip().split()
            if len(parts) == 2:
                sums[parts[1]] = parts[0]

    win_name = f"OfflinePinyin-{ver}-Setup.exe"
    mac_name = f"OfflinePinyin-{ver}-macOS-universal.pkg"
    deb_name = f"offline-pinyin_{ver}_amd64.deb"
    run_name = f"OfflinePinyin-{ver}-Linux-x86_64.run"

    content = f"""## 离线拼音输入法 (Offline Pinyin IME) v{ver} — 全平台正式版 (Windows / macOS / Linux)

基于 `librime` 核心引擎**完全独立开发**的 **100% 离线中文全拼输入法**，**零小狼毫 / 鼠须管 / ibus-rime / fcitx5-rime 代码**、零联网上传、零云端遥测，三端交互行为与 Windows 10/11 微软拼音保持一致。

### v{ver} 关键修复
- **Windows**：修复 Named Pipe 安全描述符（SDDL `D:`/`S:` 顺序与 Win11 LPAC `S-1-15-2-2` 权限）导致普通应用与 UWP/记事本/浏览器无法连接引擎的致命缺陷；补齐 TSF `GUID_COMPARTMENT_KEYBOARD_OPENCLOSE` 与 `ITfThreadFocusSink`；移除干扰自绘候选窗的无效类别；修复 32 位 NSIS WOW64 注册重定向并以普通用户权限启动引擎服务；内置预编译词库缓存，毫秒级启动。
- **macOS**：修复 Release (`-fobjc-arc`) 下 `IMKServer` 局部对象被提前释放的问题；先建立 `IMKServer` 再异步初始化词库并内置预编译缓存；优先采用 `firstRectForCharacterRange:` 精确定位候选框；通过 `launchctl asuser` 在桌面会话注册输入源。
- **Linux**：修复 IBus/Fcitx5 首次启动因同步编译词库触发超时的问题，内置预编译词库缓存。

### 下载与安装

| 平台 | 安装程序 | 安装说明 |
|---|---|---|
| **Windows 10 / 11 (64 位)** | `{win_name}` | 双击按向导完成安装（原生 TSF x64/x86 + Direct2D Fluent 界面），安装后按 `Win + Space` 切换到「离线拼音」（覆盖升级后建议重开输入框或注销重登） |
| **macOS 12+ (Apple Silicon & Intel 通用)** | `{mac_name}` | 双击按向导安装（原生 InputMethodKit + Cocoa 毛玻璃 Fluent 候选栏），前往「系统设置 → 键盘 → 输入法」添加「离线拼音」 |
| **Ubuntu / Debian (x86_64)** | `{deb_name}` | 执行 `sudo apt install ./{deb_name}`（同时包含原生 IBus 引擎与原生 Fcitx5 插件 + Fluent 皮肤） |
| **通用 Linux (x86_64)** | `{run_name}` | 执行 `chmod +x {run_name} && sudo ./{run_name}`（内置 `sudo offline-pinyin-uninstall` 卸载命令） |

### SHA-256 校验值
- `{win_name}`: `{sums.get(win_name, "N/A")}`
- `{mac_name}`: `{sums.get(mac_name, "N/A")}`
- `{deb_name}`: `{sums.get(deb_name, "N/A")}`
- `{run_name}`: `{sums.get(run_name, "N/A")}`

### 核心特性（三端一致）
- **离线整句引擎**：内置雾凇简体大词库 + 万象离线 Octagram 语法模型，100% 本地运行
- **微软拼音按键与标点**：`Shift` 切中英、`Enter` 上屏原始编码、`-`/`=` 翻页、`Ctrl+.` 切标点、`Shift+Space` 切全半角、`Ctrl+Shift+F` 切简繁、中文标点直出与数字后 `.`/`:` 智能半角
- **完整扩展模式**：`V` 模式（中文数字/人民币大写/日期时间/算式计算器/Unicode 与 `a-e` 选词）、`U` 模式（笔画/拆字反查注音/分类符号）、`riqi`/`shijian`/`xingqi` 动态日期时间
"""
    with open(out_path, "w", encoding="utf-8") as f:
        f.write(content)


if __name__ == "__main__":
    main()
