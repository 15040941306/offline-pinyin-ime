#Requires -Version 5.1
<#
.SYNOPSIS
  一键离线安装 rime-mspy（微软拼音高仿离线方案）到 Windows 小狼毫 (Weasel)
.DESCRIPTION
  1. 如本机尚未安装小狼毫且包内存在 windows\weasel-*-installer.exe，自动运行离线安装程序
  2. 自动备份现有 %APPDATA%\Rime 目录
  3. 复制全部离线词库、万象语法模型、Lua 插件与 Win11 Fluent 皮肤
  4. 自动调用 WeaselDeployer.exe 完成部署
#>
param(
    [switch]$AutoInstallWeasel
)

$ErrorActionPreference = "Stop"

$ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$RepoRoot  = Split-Path -Parent $ScriptDir
$RimeSrc   = Join-Path $RepoRoot "rime"
$WinDir    = Join-Path $RepoRoot "windows"
$RimeDst   = Join-Path $env:APPDATA "Rime"

function Find-WeaselDeployer {
    $candidates = @(
        (Join-Path ${env:ProgramFiles(x86)} "Rime"),
        (Join-Path $env:ProgramFiles "Rime")
    )
    foreach ($base in $candidates) {
        if ($base -and (Test-Path $base)) {
            $found = Get-ChildItem -Path $base -Filter "WeaselDeployer.exe" -Recurse -ErrorAction SilentlyContinue | Select-Object -First 1
            if ($found) {
                return $found.FullName
            }
        }
    }
    return $null
}

if (-not (Test-Path $RimeSrc)) {
    Write-Error "未找到配置源目录：$RimeSrc"
    exit 1
}

Write-Host "=== rime-mspy Windows (小狼毫 Weasel) 全离线安装 ===" -ForegroundColor Cyan

# 1. 检测并按需离线安装小狼毫 (Weasel)
$Deployer = Find-WeaselDeployer
if (-not $Deployer) {
    $Installer = $null
    if (Test-Path $WinDir) {
        $Installer = Get-ChildItem -Path $WinDir -Filter "weasel-*-installer.exe" -ErrorAction SilentlyContinue | Select-Object -First 1
    }
    if ($Installer) {
        Write-Host "[1/4] 检测到未安装小狼毫，正在启动内置离线安装程序：$($Installer.Name)" -ForegroundColor Yellow
        Write-Host "      请按安装向导完成安装，安装结束后脚本将自动继续部署离线词库与微软拼音方案..." -ForegroundColor Yellow
        $proc = Start-Process -FilePath $Installer.FullName -PassThru -Wait
        if ($proc.ExitCode -ne 0) {
            Write-Warning "小狼毫安装程序返回退出码 $($proc.ExitCode)，继续尝试检测安装目录..."
        }
        $Deployer = Find-WeaselDeployer
    } elseif ($AutoInstallWeasel) {
        Write-Warning "未找到内置 weasel-*-installer.exe，请先手动安装小狼毫后再运行本脚本。"
    }
} else {
    Write-Host "[1/4] 已检测到小狼毫：$Deployer" -ForegroundColor Green
}

# 2. 备份现有配置
if (Test-Path $RimeDst) {
    $Stamp = Get-Date -Format "yyyyMMdd_HHmmss"
    $BackupDir = "${RimeDst}.backup.${Stamp}"
    Write-Host "[2/4] 备份现有 Rime 配置到：$BackupDir" -ForegroundColor Yellow
    Copy-Item -Path $RimeDst -Destination $BackupDir -Recurse -Force
} else {
    Write-Host "[2/4] 创建 Rime 用户配置目录：$RimeDst" -ForegroundColor Green
    New-Item -ItemType Directory -Path $RimeDst -Force | Out-Null
}

# 3. 复制离线配置（排除本机测试构建缓存与运行期用户状态）
Write-Host "[3/4] 正在复制离线词库、万象语法模型与 Lua 插件到：$RimeDst" -ForegroundColor Green
$ExcludeItems = @("build", "user.yaml", "installation.yaml", "*.userdb")
Get-ChildItem -Path $RimeSrc | Where-Object {
    $name = $_.Name
    -not ($ExcludeItems | Where-Object { $name -like $_ })
} | ForEach-Object {
    Copy-Item -Path $_.FullName -Destination $RimeDst -Recurse -Force
}

# 4. 触发小狼毫重新部署
Write-Host "[4/4] 正在触发小狼毫重新部署..." -ForegroundColor Green
if (-not $Deployer) {
    $Deployer = Find-WeaselDeployer
}
if ($Deployer) {
    Write-Host "正在运行：$Deployer /deploy（首次编译大词库约需 20~40 秒，请稍候）" -ForegroundColor Cyan
    & $Deployer /deploy
    Write-Host "部署完成！现在即可使用完全离线的微软拼音高仿输入法 (mspy)。" -ForegroundColor Green
} else {
    Write-Host "未检测到小狼毫安装路径。请安装 windows\weasel-0.18.0.0-installer.exe 后，右键任务栏小狼毫图标 -> 点击「重新部署」。" -ForegroundColor Yellow
}
