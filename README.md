# 离线拼音输入法 (Offline Pinyin IME) v1.1.0

基于 **`librime` 核心引擎** 完全独立编写的 **跨平台 100% 离线中文全拼输入法**，支持 **Windows / macOS / Linux**，**不使用小狼毫（Weasel）、鼠须管（Squirrel）、ibus-rime 或 fcitx5-rime 任何代码**，所有输入与词库均 100% 本地离线运行，交互行为完全对齐 Windows 10/11 微软拼音。

---

## 三端原生独立架构

| 平台 | 源码目录 | 原生实现架构 | 安装包产物 |
|---|---|---|---|
| **Windows 10/11 (64 位)** | [`native-ime/`](native-ime/) | 原生 C++20 TSF COM (`x64` + `x86`) + Direct2D/DirectWrite Win11 Fluent 横排候选栏 + 系统托盘 + 静态 `/MT` + `librime 1.19.0` | `OfflinePinyin-1.1.0-Setup.exe` |
| **macOS 12+ (Apple Silicon & Intel)** | [`macos-ime/`](macos-ime/) | 原生 Objective-C++20 `InputMethodKit` + Cocoa `NSVisualEffectView` 毛玻璃 Fluent 候选栏 + Universal `librime 1.19.0` (`arm64` + `x86_64`) | `OfflinePinyin-1.1.0-macOS-universal.pkg` |
| **Linux (Ubuntu/Debian/Fedora/Arch)** | [`linux-ime/`](linux-ime/) | 原生 C++20 IBus 引擎 (`ibus-engine-offline-pinyin`) + 原生 Fcitx5 插件 (`libofflinepinyin.so`) + Fcitx5 Win11 Fluent 浅/深色皮肤 | `offline-pinyin_1.1.0_amd64.deb` & `OfflinePinyin-1.1.0-Linux-x86_64.run` |

---

## 安装指南

### Windows 10 / 11 (64 位)
1. 下载并双击 **`OfflinePinyin-1.1.0-Setup.exe`** 按向导安装。
2. 安装程序自动注册 64/32 位 TSF 组件、加入系统简体中文输入法列表、预编译离线词库并启动服务。
3. 按 `Win + Space` 切换到 **「离线拼音」** 即可打字（卸载可直接通过「应用和功能」）。

### macOS 12+ (Apple Silicon M 系列 / Intel 通用)
1. 下载并双击 **`OfflinePinyin-1.1.0-macOS-universal.pkg`** 按向导安装到 `/Library/Input Methods/OfflinePinyin.app`（如提示未签名开发者，请右键 `.pkg` 选择「打开」）。
2. 前往 **系统设置 → 键盘 → 输入法 → 编辑 → 点击 `+` → 简体中文 → 离线拼音** 添加启用（若未立即显示，注销重登一次即可）。
3. 卸载只需移除 `/Library/Input Methods/OfflinePinyin.app` 与 `~/Library/OfflinePinyin`。

### Linux (Ubuntu / Debian / 通用 x86_64)
- **Ubuntu / Debian (推荐 `.deb`)**：
  ```bash
  sudo apt install ./offline-pinyin_1.1.0_amd64.deb
  ```
- **通用 Linux (`.run` 自解压安装程序)**：
  ```bash
  chmod +x OfflinePinyin-1.1.0-Linux-x86_64.run
  sudo ./OfflinePinyin-1.1.0-Linux-x86_64.run
  # 卸载：sudo offline-pinyin-uninstall
  ```
- **启用输入法**：
  - **IBus (Ubuntu/GNOME/Fedora 默认)**：运行 `ibus restart`，在系统设置 → 键盘 → 输入源中添加 **「中文（离线拼音）」**。
  - **Fcitx5 (KDE/Wayland/Arch)**：重启 Fcitx5 后添加 **「离线拼音」**，并在经典用户界面中选择自带的 `MSPY Fluent Light` / `MSPY Fluent Dark` 主题。

---

## 与 Windows 微软拼音一致的交互与快捷键（三端通用）

| 按键 / 模式 | 行为 |
|---|---|
| `Shift`（左/右单击） | 切换中英文；打字中途按 `Shift` 上屏原始字母并切换英文；组合键不误触 |
| `Enter` | 组词时直接上屏原始英文/拼音编码（含 `ubuntu`、`vscode`、`v1234`） |
| `Space` / `1`–`5` | 上屏首选 / 选择第 1–5 候选（横排 5 候选） |
| `-` / `=` | 上一页 / 下一页（不占用 `,` / `.`） |
| `Ctrl + .` | 切换中/英文标点（中文标点全部直出，数字后 `.`/`:` 自动保持半角如 `3.14`、`12:30`） |
| `Shift + Space` | 切换半角 / 全角 |
| `Ctrl + Shift + F` | 切换简体 / 繁体 |
| `v` 模式 | 中文数字/人民币大写（`v123.45`）、日期（`v2026-12-29`）、时间（`v14:30`）、算式（`v(12+34)*5`）、Unicode（`vu4e2d`），支持 `a`–`e` 选词 |
| `u` 模式 | 笔画（`h/s/p/n/d/z`，如 `uhspd`→木）、拆字反查注音（`uriyue`→明 `(ming)`）、分类符号（`ubd`/`usx`/`uxl`/`ujt`/`usz`/`udw`） |
| `riqi`/`shijian`/`xingqi` | 首位保留中文词，第 2–4 位自动给出当前日期、时间、星期 |

---

## 本地测试与构建

```bash
# 运行全部 151 项自动化测试（41 Lua + 19 Win C++ + 11 macOS C++ + 80 librime E2E）
./tests/run_tests.sh

# Linux 本地编译与打包 .deb + .run
./linux-ime/packaging/build-packages.sh

# macOS 本地编译 Universal .app 并打包 .pkg
./macos-ime/build-pkg.sh
```
