param(
    [switch]$Uninstall
)

$ErrorActionPreference = 'SilentlyContinue'
$Tip = '0804:{8A4E2F10-6B3C-4D91-A725-3E9C1B4D8021}{D37C91A4-5E28-4F60-9B13-7A8E2C6F4510}'

# 1. 调用 Windows 官方 input.dll!InstallLayoutOrTip 注册/移除当前用户键盘布局
try {
    Add-Type -TypeDefinition @"
using System;
using System.Runtime.InteropServices;
public static class OpimeInputApi {
    [DllImport("input.dll", CharSet = CharSet.Unicode)]
    public static extern bool InstallLayoutOrTip(string psz, uint dwFlags);
}
"@ -ErrorAction Stop
    $flags = if ($Uninstall) { [uint32]1 } else { [uint32]0 }
    [void][OpimeInputApi]::InstallLayoutOrTip($Tip, $flags)
} catch {
}

# 2. 同步更新 Windows 10/11 现代用户语言列表（确保 Win+Space 与设置页一致）
$list = Get-WinUserLanguageList
if (-not $list) { exit 0 }

$changed = $false
if ($Uninstall) {
    foreach ($lang in $list) {
        if ($lang.InputMethodTips -contains $Tip) {
            [void]$lang.InputMethodTips.Remove($Tip)
            $changed = $true
        }
    }
} else {
    $zh = $list | Where-Object { $_.LanguageTag -like 'zh-Hans*' -or $_.LanguageTag -ieq 'zh-CN' } | Select-Object -First 1
    if (-not $zh) {
        $zh = New-WinUserLanguageList 'zh-Hans-CN'
        $list.Add($zh[0])
        $zh = $list[$list.Count - 1]
        $changed = $true
    }
    if ($zh.InputMethodTips -notcontains $Tip) {
        [void]$zh.InputMethodTips.Add($Tip)
        $changed = $true
    }
}

if ($changed) {
    Set-WinUserLanguageList -LanguageList $list -Force
}
exit 0
