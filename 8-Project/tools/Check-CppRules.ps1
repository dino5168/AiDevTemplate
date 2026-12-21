<#
.SYNOPSIS
  檢查 C++ 原始碼是否符合 CPlusPlus.md 的規範（分層依賴、循環 include、UI 型別、檔案行數、include 寫法）。
.DESCRIPTION
  由 MarkdownShell.vcxproj 的 CheckCppRules target 在編譯前執行；也可手動執行。
  輸出使用 MSBuild 可辨識的格式（file(line): error CRxxx: ...）。有錯誤時結束代碼為 1。
#>
param(
    [string]$ProjectDir = (Join-Path $PSScriptRoot '..\MarkdownShell'),
    [int]$WarnLines = 300,
    [int]$MaxLines = 500
)

$ErrorActionPreference = 'Stop'
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8
$root = (Resolve-Path $ProjectDir).Path.TrimEnd('\')
$excluded = @('Generated Files', 'x64', 'ARM64', 'Debug', 'Release', 'packages', 'Preview', 'Terminal', 'Assets', 'obj', 'bin')
$layerRank = @{ Core = 0; Platform = 1; Ui = 2; Features = 3; App = 4 }
$uiPattern = 'Microsoft::UI|Microsoft::Web::WebView2|Microsoft\.UI\.Xaml|Microsoft\.Web\.WebView2'

$script:errors = 0
function Report([string]$file, [int]$line, [string]$level, [string]$code, [string]$message) {
    $location = if ($line -gt 0) { "$file($line)" } else { $file }
    Write-Output "${location}: $level ${code}: $message"
    if ($level -eq 'error') { $script:errors++ }
}

function Get-Rel([string]$full) { $full.Substring($root.Length + 1).Replace('\', '/') }

function Get-Layer([string]$rel) {
    $parts = $rel.Split('/')
    if ($parts.Count -gt 1 -and $layerRank.ContainsKey($parts[0])) {
        $feature = if ($parts[0] -eq 'Features' -and $parts.Count -gt 2) { $parts[1] } else { '' }
        return @{ Name = $parts[0]; Feature = $feature }
    }
    return @{ Name = 'App'; Feature = '' }
}

$files = Get-ChildItem -Path $root -Recurse -File -Include *.h, *.cpp | Where-Object {
    $rel = Get-Rel $_.FullName
    -not ($excluded | Where-Object { $rel -eq $_ -or $rel.StartsWith("$_/") })
}

$graph = @{}
foreach ($file in $files) {
    $rel = Get-Rel $file.FullName
    $layer = Get-Layer $rel
    $lines = Get-Content -LiteralPath $file.FullName -Encoding utf8
    $graph[$rel] = [System.Collections.Generic.List[string]]::new()

    # 4. 檔案行數
    if ($lines.Count -gt $MaxLines) {
        Report $file.FullName 0 'error' 'CR004' "檔案有 $($lines.Count) 行，超過上限 $MaxLines 行，請依職責拆分"
    }
    elseif ($lines.Count -gt $WarnLines) {
        Report $file.FullName 0 'warning' 'CR004' "檔案有 $($lines.Count) 行，超過建議值 $WarnLines 行"
    }

    for ($i = 0; $i -lt $lines.Count; $i++) {
        $text = $lines[$i]
        $code = ($text -replace '//.*$', '')

        # 3. Core／Platform 不可使用 UI 型別
        if (($layer.Name -eq 'Core' -or $layer.Name -eq 'Platform') -and $code -match $uiPattern) {
            Report $file.FullName ($i + 1) 'error' 'CR003' "$($layer.Name) 層不可使用 UI 型別（$($Matches[0])）"
        }

        if ($code -notmatch '^\s*#\s*include\s+"([^"]+)"') { continue }
        $inc = $Matches[1]
        if ($inc -eq 'pch.h') { continue }

        $fromRoot = Join-Path $root $inc
        $fromHere = Join-Path $file.DirectoryName $inc
        if (Test-Path -LiteralPath $fromRoot) {
            $target = Get-Rel (Resolve-Path -LiteralPath $fromRoot).Path
        }
        elseif (Test-Path -LiteralPath $fromHere) {
            # 5. 專案內 include 要寫根目錄相對路徑
            Report $file.FullName ($i + 1) 'error' 'CR005' "include 要寫根目錄相對路徑：`"$(Get-Rel (Resolve-Path -LiteralPath $fromHere).Path)`""
            continue
        }
        else {
            continue   # 產生的檔案（*.g.h、*.g.cpp）或外部標頭
        }
        if ($target.EndsWith('.cpp')) { continue }
        $graph[$rel].Add($target)

        # 1. 分層方向與 Feature 之間互相 include
        $to = Get-Layer $target
        if ($layerRank[$to.Name] -gt $layerRank[$layer.Name]) {
            Report $file.FullName ($i + 1) 'error' 'CR001' "$($layer.Name) 層不可 include 上層 $($to.Name)：$target"
        }
        elseif ($layer.Name -eq 'Features' -and $to.Name -eq 'Features' -and $layer.Feature -ne $to.Feature) {
            Report $file.FullName ($i + 1) 'error' 'CR001' "Feature 之間不可互相 include（$($layer.Feature) → $($to.Feature)），請改用 Hooks 由 App 接線"
        }
    }
}

# 2. include 循環（DFS：0＝未拜訪、1＝拜訪中、2＝完成）
$state = @{}
$stack = [System.Collections.Generic.List[string]]::new()
function Visit([string]$node) {
    $state[$node] = 1
    $stack.Add($node)
    foreach ($next in $graph[$node]) {
        if (-not $graph.ContainsKey($next)) { continue }
        if ($state[$next] -eq 1) {
            $cycle = ($stack.GetRange($stack.IndexOf($next), $stack.Count - $stack.IndexOf($next)) + $next) -join ' → '
            Report (Join-Path $root $node) 0 'error' 'CR002' "include 循環：$cycle"
        }
        elseif (-not $state[$next]) { Visit $next }
    }
    $stack.RemoveAt($stack.Count - 1)
    $state[$node] = 2
}
foreach ($node in @($graph.Keys)) { if (-not $state[$node]) { Visit $node } }

if ($script:errors -gt 0) {
    Write-Output "Check-CppRules: $($script:errors) 個錯誤（規範見 CPlusPlus.md）"
    exit 1
}
Write-Output "Check-CppRules: 通過（$($files.Count) 個檔案）"
exit 0
