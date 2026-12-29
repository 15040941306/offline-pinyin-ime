; 离线拼音输入法 (Offline Pinyin) 商业级单文件 Windows 安装程序 (NSIS)
; 100% 原创 TSF COM + Direct2D Fluent UI + librime 1.19.0 + 雾凇大词库 + 万象离线语法模型
; 零小狼毫代码、零联网请求、零第三方运行时依赖

Unicode true

!include "MUI2.nsh"
!include "x64.nsh"
!include "LogicLib.nsh"

!define APP_NAME "离线拼音"
!define APP_NAME_EN "Offline Pinyin"
!define APP_VERSION "1.1.0"
!define APP_PUBLISHER "OfflinePinyin"
!define REG_APP_KEY "Software\OfflinePinyin"
!define REG_UNINST_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\OfflinePinyin"

Name "${APP_NAME} ${APP_VERSION}"
OutFile "..\..\dist\OfflinePinyin-${APP_VERSION}-Setup.exe"
InstallDir "$PROGRAMFILES64\OfflinePinyin"
InstallDirRegKey HKLM "${REG_APP_KEY}" "InstallDir"
RequestExecutionLevel admin

; 非 solid LZMA：快速压缩与安装，同时对词库文本压缩比极高
SetCompressor lzma

; 版本元信息
VIProductVersion "1.1.0.0"
VIAddVersionKey /LANG=2052 "ProductName" "${APP_NAME}"
VIAddVersionKey /LANG=2052 "CompanyName" "${APP_PUBLISHER}"
VIAddVersionKey /LANG=2052 "FileDescription" "${APP_NAME} 独立离线安装程序"
VIAddVersionKey /LANG=2052 "FileVersion" "${APP_VERSION}.0"
VIAddVersionKey /LANG=2052 "LegalCopyright" "Open Source (librime / rime-ice / Wanxiang)"

; 现代化向导界面样式
!define MUI_ICON "..\assets\icons\app.ico"
!define MUI_UNICON "..\assets\icons\app.ico"
!define MUI_ABORTWARNING
!define MUI_WELCOMEPAGE_TITLE "欢迎安装 ${APP_NAME} ${APP_VERSION}"
!define MUI_WELCOMEPAGE_TEXT "「${APP_NAME}」是一款基于 librime 引擎独立开发的完全离线中文输入法：$\r$\n$\r$\n• 交互与标点行为完全对齐 Windows 10/11 微软拼音$\r$\n• 内置雾凇简体大词库 + 万象离线语法模型，零联网上传$\r$\n• 原生 Windows TSF + Direct2D Win11 Fluent 横排候选栏$\r$\n$\r$\n点击「下一步」开始安装。"
!define MUI_FINISHPAGE_TITLE "${APP_NAME} 安装完成"
!define MUI_FINISHPAGE_TEXT "「${APP_NAME}」已成功安装并完成离线词库部署。$\r$\n$\r$\n您现在可以按 Win + Space 切换到「离线拼音」开始打字。$\r$\n（常用快捷键：Shift 切中英 / Enter 上屏原码 / Ctrl+. 切标点 / V 与 U 扩展模式）"

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_LICENSE "LICENSE.txt"
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH

!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_UNPAGE_FINISH

!insertmacro MUI_LANGUAGE "SimpChinese"
!insertmacro MUI_LANGUAGE "English"

Function .onInit
  ${IfNot} ${RunningX64}
    MessageBox MB_OK|MB_ICONSTOP "离线拼音需要 64 位 Windows 10 / Windows 11 系统。"
    Abort
  ${EndIf}
  SetRegView 64
FunctionEnd

Section "核心程序与离线词库" SecMain
  SectionIn RO
  SetRegView 64

  ; 若已有旧实例运行，先优雅退出
  IfFileExists "$INSTDIR\OfflinePinyinCore.exe" 0 +3
  ExecWait '"$INSTDIR\OfflinePinyinCore.exe" --quit'
  Sleep 500

  SetOutPath "$INSTDIR"
  File "..\build\OfflinePinyinCore.exe"
  File "..\build\OfflinePinyinTSF_x64.dll"
  File "..\build\OfflinePinyinTSF_x86.dll"
  File "..\..\third_party\librime\dist\lib\rime.dll"
  File "register_tip.ps1"
  File "LICENSE.txt"
  File "..\..\README.md"

  ; 打包全部离线词库、万象语法模型、OpenCC 简繁表、Lua 插件与方案
  SetOutPath "$INSTDIR\data"
  File /r "..\build\stage_data\*.*"

  SetOutPath "$INSTDIR"

  ; 写入安装路径注册表（供 TSF DLL 自动拉起 Core 服务）
  WriteRegStr HKLM "${REG_APP_KEY}" "InstallDir" "$INSTDIR"
  WriteRegStr HKLM "${REG_APP_KEY}" "Version" "${APP_VERSION}"

  ; 注册 64 位与 32 位 TSF COM DLL
  DetailPrint "正在注册 64 位 Windows TSF 输入法组件..."
  ExecWait '"$SYSDIR\regsvr32.exe" /s "$INSTDIR\OfflinePinyinTSF_x64.dll"'
  DetailPrint "正在注册 32 位 Windows TSF 兼容组件..."
  ExecWait '"$WINDIR\SysWOW64\regsvr32.exe" /s "$INSTDIR\OfflinePinyinTSF_x86.dll"'

  ; 将输入法添加到 Windows 10/11 现代语言列表
  DetailPrint "正在启用系统简体中文「离线拼音」输入法..."
  nsExec::ExecToLog 'powershell.exe -NoProfile -ExecutionPolicy Bypass -File "$INSTDIR\register_tip.ps1"'

  ; 安装期自动编译部署离线词库（安装完即刻可用）
  DetailPrint "正在编译部署离线词库与语法模型索引（约需 15~30 秒）..."
  ExecWait '"$INSTDIR\OfflinePinyinCore.exe" --deploy'

  ; 写入开机自启并立即启动引擎服务
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Run" "OfflinePinyinCore" '"$INSTDIR\OfflinePinyinCore.exe"'
  Exec '"$INSTDIR\OfflinePinyinCore.exe"'

  ; 写入「应用和功能」卸载信息
  WriteRegStr HKLM "${REG_UNINST_KEY}" "DisplayName" "${APP_NAME}输入法"
  WriteRegStr HKLM "${REG_UNINST_KEY}" "DisplayIcon" '"$INSTDIR\OfflinePinyinCore.exe",0'
  WriteRegStr HKLM "${REG_UNINST_KEY}" "DisplayVersion" "${APP_VERSION}"
  WriteRegStr HKLM "${REG_UNINST_KEY}" "Publisher" "${APP_PUBLISHER}"
  WriteRegStr HKLM "${REG_UNINST_KEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegDWORD HKLM "${REG_UNINST_KEY}" "NoModify" 1
  WriteRegDWORD HKLM "${REG_UNINST_KEY}" "NoRepair" 1
  WriteUninstaller "$INSTDIR\Uninstall.exe"

  ; 开始菜单快捷方式
  SetShellVarContext all
  CreateDirectory "$SMPROGRAMS\${APP_NAME}"
  CreateShortCut "$SMPROGRAMS\${APP_NAME}\启动离线拼音服务.lnk" "$INSTDIR\OfflinePinyinCore.exe" "" "$INSTDIR\OfflinePinyinCore.exe" 0
  CreateShortCut "$SMPROGRAMS\${APP_NAME}\重新部署离线词库.lnk" "$INSTDIR\OfflinePinyinCore.exe" "--deploy" "$INSTDIR\OfflinePinyinCore.exe" 0
  CreateShortCut "$SMPROGRAMS\${APP_NAME}\使用说明.lnk" "$INSTDIR\README.md"
  CreateShortCut "$SMPROGRAMS\${APP_NAME}\卸载离线拼音.lnk" "$INSTDIR\Uninstall.exe" "" "$INSTDIR\Uninstall.exe" 0
SectionEnd

Section "Uninstall"
  SetRegView 64

  IfFileExists "$INSTDIR\OfflinePinyinCore.exe" 0 +3
  ExecWait '"$INSTDIR\OfflinePinyinCore.exe" --quit'
  Sleep 500

  ; 从 Windows 语言列表移除并反注册 64/32 位 TSF COM 组件
  nsExec::ExecToLog 'powershell.exe -NoProfile -ExecutionPolicy Bypass -File "$INSTDIR\register_tip.ps1" -Uninstall'
  ExecWait '"$SYSDIR\regsvr32.exe" /s /u "$INSTDIR\OfflinePinyinTSF_x64.dll"'
  ExecWait '"$WINDIR\SysWOW64\regsvr32.exe" /s /u "$INSTDIR\OfflinePinyinTSF_x86.dll"'

  DeleteRegValue HKLM "Software\Microsoft\Windows\CurrentVersion\Run" "OfflinePinyinCore"
  DeleteRegKey HKLM "${REG_APP_KEY}"
  DeleteRegKey HKLM "${REG_UNINST_KEY}"

  SetShellVarContext all
  RMDir /r "$SMPROGRAMS\${APP_NAME}"

  SetOutPath "$TEMP"
  RMDir /r "$INSTDIR\data"
  Delete "$INSTDIR\OfflinePinyinCore.exe"
  Delete "$INSTDIR\OfflinePinyinTSF_x64.dll"
  Delete "$INSTDIR\OfflinePinyinTSF_x86.dll"
  Delete "$INSTDIR\rime.dll"
  Delete "$INSTDIR\register_tip.ps1"
  Delete "$INSTDIR\LICENSE.txt"
  Delete "$INSTDIR\README.md"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"
SectionEnd
