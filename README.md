# 离线拼音输入法 (Offline Pinyin IME)

基于 **`librime` 核心引擎** 独立编写的 **100% 离线中文全拼输入法**，**完全不使用小狼毫（Weasel）任何代码**：
- **Windows 原生独立客户端**（[`native-ime/`](native-ime/)）：从零使用 C++20 编写的原生 Windows TSF COM 文本服务（64 位 + 32 位双架构）+ Direct2D / DirectWrite Windows 11 Fluent 横排候选栏 + 系统托盘 + 商业级单文件安装程序 `OfflinePinyin-1.0.0-Setup.exe`。
- **100% 离线与微软拼音一致行为**（[`rime/`](rime/)）：内置雾凇简体大词库 (`rime-ice`) + 万象离线 Octagram 语法模型 (`wanxiang-lts-zh-hans.gram`) + 专用 Lua 插件，完整还原 Windows 10/11 微软拼音的按键、标点直出、数字后 `.`/`:` 智能半角、U 模式（笔画/拆字反查注音/符号）与 V 模式（中文数字/人民币大写/日期时间/算式计算器/Unicode）。
- **零外部运行时依赖、零联网外联**：静态链接 C++ 运行时，核心 `rime.dll` 仅依赖 `KERNEL32.dll` 与 `USER32.dll`，无需安装 Visual C++ 运行库；代码中不包含任何网络请求、自动更新检查或云端上传。

---

## 架构概览（零 Weasel 代码）

```text
rime-mspy/
├── native-ime/                        # 100% 原创 C++20 Windows 原生输入法源码
│   ├── include/
│   │   ├── app_ids.h                  # 独立 COM CLSID / TSF Profile GUID / 管道标识
│   │   ├── protocol.h                 # 原创跨架构 (x86/x64) 二进制 Named Pipe 协议
│   │   └── keymap.h                   # Windows VK/ScanCode -> X11 KeySym 映射器
│   ├── src/
│   │   ├── common/                    # 跨平台按键映射与 UTF-8/UTF-16 光标偏移转换
│   │   ├── tsf/                       # 原生 Windows TSF COM DLL (OfflinePinyinTSF_x64/x86.dll)
│   │   │   ├── tsf_dll.cpp            # DllRegisterServer / TSF Profile & Win11 Immersive 分类注册
│   │   │   ├── text_service.{h,cpp}   # ITfTextInputProcessorEx + KeyEventSink + 行内预编辑与光标定位
│   │   │   └── ipc_client.{h,cpp}     # Named Pipe 客户端（含自动拉起 Core 服务）
│   │   └── core/                      # 原生引擎宿主 + Direct2D Fluent UI (OfflinePinyinCore.exe)
│   │       ├── rime_host.{h,cpp}      # 动态加载 librime 1.19.0 (rime_get_api)，单实例多会话管理
│   │       ├── ipc_server.{h,cpp}     # 多客户端 Named Pipe 服务端（带 AppContainer/UWP 沙箱 DACL）
│   │       ├── candidate_window.{h,cpp} # Direct2D/DirectWrite Win11 Fluent 候选栏（浅/深色自动切换、点击选词、滚轮翻页）
│   │       ├── tray_icon.{h,cpp}      # 系统托盘（实时中/英图标与右键商业级菜单）
│   │       └── main.cpp               # 单实例守护与 --deploy / --quit 命令行支持
│   ├── installer/
│   │   ├── OfflinePinyin.nsi          # 商业级单文件安装向导脚本 (NSIS)
│   │   └── register_tip.ps1           # Windows 10/11 现代语言列表自动启用/卸载脚本
│   ├── CMakeLists.txt                 # Visual Studio (MSVC) / MinGW-w64 构建工程
│   ├── build-mingw.sh                 # Linux 一键交叉编译 DLL/EXE 并生成 Setup.exe
│   └── tests/test_keymap_protocol.cpp # C++20 按键映射与 IPC 协议单元测试
├── rime/                              # 离线词库、万象语法模型、mspy 方案与 Lua 插件
├── dist/
│   └── OfflinePinyin-1.0.0-Setup.exe  # 编译产出的 Windows 单文件离线安装程序
├── .github/workflows/build-windows.yml # GitHub Actions Windows MSVC 自动编译工作流
└── tests/                             # Lua 单测 (41 项) + 真实 librime E2E 测试 (80 项)
```

---

## 安装与使用（Windows 10 / 11 64 位）

1. 双击运行 **`OfflinePinyin-1.0.0-Setup.exe`**（商业向导式界面，无需提前安装任何运行库或其他输入法）。
2. 安装程序将自动完成：
   - 部署 `OfflinePinyinCore.exe`、64 位/32 位 TSF 组件、`rime.dll`（内置 Lua 与 Octagram）及全部离线词库与语法模型；
   - 注册 Windows TSF 输入法并自动加入系统简体中文输入法列表；
   - 自动编译部署离线词库索引并启动核心服务。
3. 安装完成后按 `Win + Space` 切换到 **「离线拼音」** 即可立即打字。

---

## 与 Windows 微软拼音一致的交互与快捷键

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

## 从源码编译与自动化测试

```bash
# 1. 运行全部离线测试（41 项 Lua 单测 + 19 项 C++ 按键/协议单测 + 80 项 librime E2E）
./tests/run_tests.sh

# 2. 在 Linux 上直接交叉编译全部 Windows DLL/EXE 与单文件 Setup.exe
./native-ime/build-mingw.sh
```
