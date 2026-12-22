<#
.SYNOPSIS
  產生一個可直接建置的 WinUI 3（C++/WinRT）專案骨架（需要 PowerShell 7）。
.DESCRIPTION
  共用層（Core／Platform／Ui）、專案檔與規則腳本直接取自本 repo 的 8-Project，
  App 外殼、示範 Feature 與開發流程文件取自 template/。產生後的專案獨立，不會隨本 repo 更新。
.PARAMETER Path
  目標目錄，必須不存在或是空的。
.PARAMETER Name
  專案名稱（也是 C++ namespace），預設取自目錄名稱。
.EXAMPLE
  ./createWinUI3.ps1 D:\Projects\MyApp
.EXAMPLE
  ./createWinUI3.ps1 D:\Projects\my-app -Name MyApp
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory, Position = 0)][string]$Path,
    [string]$Name
)

$ErrorActionPreference = 'Stop'
$template = Join-Path $PSScriptRoot 'template'
$sourceRoot = Join-Path $PSScriptRoot '..\8-Project'
$sourceName = 'MarkdownShell'
$source = Join-Path $sourceRoot $sourceName

# 直接沿用的檔案。加入有相依的模組時，被 include 的模組也要列進來。
$sharedModules = @(
    'Core/Text', 'Core/PathUtil', 'Core/TextFile', 'Core/BinaryFile', 'Core/FileUrl'
    'Platform/Shell', 'Platform/ProcessRunner', 'Platform/FolderWatcher'
    'Ui/XamlHelpers', 'Ui/Dialog', 'Ui/WebViewHost'
)
$sharedFiles = @(
    'App.xaml', 'App.xaml.h', 'App.xaml.cpp', 'MainWindow.idl', 'pch.h', 'pch.cpp'
    'app.manifest', 'packages.config', 'AppIcon.rc', 'AppIcon.ico', 'Assets/Fonts/lucide.ttf'
) + ($sharedModules | ForEach-Object { "$_.h"; "$_.cpp" })
$binaryExtensions = '.ico', '.ttf'

# ---- 檢查輸入（全部通過才開始寫檔） ----
$target = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Path).TrimEnd('\')
if (-not $Name) { $Name = Split-Path $target -Leaf }
if ($Name -cnotmatch '^[A-Za-z][A-Za-z0-9]*$') {
    throw "專案名稱「$Name」不能當 C++ namespace：只能用英文字母與數字，且以字母開頭。請用 -Name 指定，例如 -Name MyApp"
}
# 會與分層 namespace、WinRT 或產生的型別衝突的名稱
if ($Name -in 'Core', 'Platform', 'Ui', 'Features', 'App', 'MainWindow', 'Microsoft', 'Windows', 'winrt', 'std', 'wil', $sourceName) {
    throw "專案名稱「$Name」會與現有的 namespace 或型別衝突，請換一個名稱"
}
if (Test-Path -LiteralPath $target -PathType Leaf) { throw "目標是檔案，不是目錄：$target" }
if ((Test-Path -LiteralPath $target) -and (Get-ChildItem -LiteralPath $target -Force | Select-Object -First 1)) {
    throw "目標目錄不是空的：$target"
}
$missing = @($sharedFiles | Where-Object { -not (Test-Path -LiteralPath (Join-Path $source $_)) })
if ($missing) { throw "來源缺少檔案，請更新 createWinUI3.ps1 的清單：$($missing -join '、')" }

$guid = [guid]::NewGuid().ToString().ToUpperInvariant()
$project = Join-Path $target "8-Project\$Name"

function Convert-Name([string]$text) {
    $text.Replace('__APP__', $Name).Replace('__GUID__', $guid).Replace('Markdown Shell', $Name).Replace($sourceName, $Name)
}

function Write-Text([string]$file, [string]$text) {
    New-Item -ItemType Directory -Force (Split-Path $file) | Out-Null
    [System.IO.File]::WriteAllText($file, ($text -replace '\r?\n', "`r`n"), [System.Text.UTF8Encoding]::new($false))
}

function Copy-Converted([string]$from, [string]$to) {
    if ([System.IO.Path]::GetExtension($from) -in $binaryExtensions) {
        New-Item -ItemType Directory -Force (Split-Path $to) | Out-Null
        Copy-Item -LiteralPath $from -Destination $to
    }
    else {
        Write-Text $to (Convert-Name (Get-Content -LiteralPath $from -Raw -Encoding utf8))
    }
}

function Remove-Node([System.Xml.XmlNode]$node) {
    # 連同前面的空白與說明註解一起移除，避免留下指向已刪除內容的註解
    while ($node.PreviousSibling -and $node.PreviousSibling.NodeType -in 'Whitespace', 'SignificantWhitespace', 'Comment') {
        [void]$node.ParentNode.RemoveChild($node.PreviousSibling)
    }
    [void]$node.ParentNode.RemoveChild($node)
}

# 專案檔由現有的 vcxproj 裁剪而來，NuGet 版本與編譯選項才不會兩邊不同步
function New-ProjectFile {
    $xml = [System.Xml.XmlDocument]::new()
    $xml.PreserveWhitespace = $true
    $xml.Load((Join-Path $source "$sourceName.vcxproj"))
    $ns = [System.Xml.XmlNamespaceManager]::new($xml.NameTable)
    $ns.AddNamespace('m', $xml.DocumentElement.NamespaceURI)

    foreach ($kind in 'ClInclude', 'ClCompile', 'Midl') {
        $items = @($xml.SelectNodes("//m:ItemGroup/m:$kind[@Include]", $ns))
        $listed = $items | ForEach-Object { $_.GetAttribute('Include') }
        foreach ($item in $items) {
            $include = $item.GetAttribute('Include')
            if (-not $include.StartsWith('$') -and -not (Test-Path -LiteralPath (Join-Path $project $include))) { Remove-Node $item }
        }
        if ($kind -eq 'Midl') { continue }

        # 範本新增、來源專案沒有的檔案
        $extension = $kind -eq 'ClInclude' ? '.h' : '.cpp'
        $group = $xml.SelectSingleNode("//m:ItemGroup[m:$kind]", $ns)
        Get-ChildItem -LiteralPath $project -Recurse -File | Where-Object Extension -eq $extension | ForEach-Object {
            $relative = [System.IO.Path]::GetRelativePath($project, $_.FullName)
            if ($relative -in $listed) { return }
            $node = $xml.CreateElement($kind, $xml.DocumentElement.NamespaceURI)
            $node.SetAttribute('Include', $relative)
            [void]$group.InsertBefore($xml.CreateWhitespace("`n    "), $group.LastChild)
            [void]$group.InsertBefore($node, $group.LastChild)
        }
    }

    foreach ($xpath in '//m:ItemGroup[m:ProjectReference]', '//m:ItemGroup[m:PreviewContent]', '//m:ItemGroup[m:TerminalContent]',
        '//m:ItemGroup[m:McpContent]', "//m:Copy[not(contains(@SourceFiles, 'AssetsContent'))]") {
        foreach ($node in @($xml.SelectNodes($xpath, $ns))) { Remove-Node $node }
    }
    $xml.SelectSingleNode("//m:Target[@Name='CopyPreviewContent']", $ns).SetAttribute('Name', 'CopyAssets')
    $xml.SelectSingleNode('//m:ProjectGuid', $ns).InnerText = "{$guid}"
    $includes = $xml.SelectSingleNode('//m:AdditionalIncludeDirectories', $ns)
    $includes.InnerText = $includes.InnerText.Replace('$(ProjectDir)..\Lua\src;', '')

    # 圖示產生腳本畫的是來源專案的圖示，沒有複製過去
    $text = (Convert-Name $xml.OuterXml).Replace('，由 tools/Make-AppIcon.py 產生', '')
    # 來源專案的結構改變、裁剪不到時立刻失敗，不要產生建不起來的專案
    if ($text -match '\\Lua\\|PreviewContent|TerminalContent|McpContent') {
        throw "vcxproj 裁剪不完整（殘留 $($Matches[0])），請更新 New-ProjectFile"
    }
    Write-Text (Join-Path $project "$Name.vcxproj") $text
}

# ---- 產生 ----
Write-Host "產生 $Name → $target"
foreach ($file in $sharedFiles) { Copy-Converted (Join-Path $source $file) (Join-Path $project $file) }
Copy-Converted (Join-Path $sourceRoot 'tools\Check-CppRules.ps1') (Join-Path $target '8-Project\tools\Check-CppRules.ps1')
Copy-Converted (Join-Path $PSScriptRoot '..\.gitignore') (Join-Path $target '.gitignore')
foreach ($file in Get-ChildItem -LiteralPath $template -Recurse -File) {
    $relative = Convert-Name ([System.IO.Path]::GetRelativePath($template, $file.FullName))
    Copy-Converted $file.FullName (Join-Path $target $relative)
}
New-ProjectFile

# ---- 還原套件 ----
$restore = "nuget restore `"$project\packages.config`" -PackagesDirectory `"$target\8-Project\packages`""
if (Get-Command nuget -ErrorAction Ignore) {
    Write-Host '還原 NuGet 套件…'
    nuget restore "$project\packages.config" -PackagesDirectory "$target\8-Project\packages" -Verbosity quiet
    if ($LASTEXITCODE -ne 0) { throw "NuGet 還原失敗。專案檔已產生，排除問題後執行：$restore" }
}
else {
    Write-Warning "找不到 nuget，建置前請先安裝（winget install Microsoft.NuGet）並執行：$restore"
}

Write-Host "完成。用 Visual Studio 開啟 $target\8-Project\$Name.sln，或依 $target\CLAUDE.md 的指令建置。"
