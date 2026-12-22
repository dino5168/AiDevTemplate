# 製作安裝程式：建置 Release x64 → 用 Inno Setup 編譯 MarkdownShell.iss
# 用法：pwsh .setup\Build-Setup.ps1 [-Version 1.2.0] [-SkipBuild]
# 需要 Inno Setup（scoop install extras/inno-setup）
param(
    [string]$Version = (Get-Date -Format 'yyyy.M.d'),
    [switch]$SkipBuild
)
$ErrorActionPreference = 'Stop'
$root    = Split-Path $PSScriptRoot -Parent
$project = Join-Path $root '8-Project'

if (-not $SkipBuild) {
    $msbuild = 'C:\Program Files\Microsoft Visual Studio\18\Community\MSBuild\Current\Bin\MSBuild.exe'
    & $msbuild (Join-Path $project 'MarkdownShell.sln') /p:Configuration=Release /p:Platform=x64 /m /v:minimal /nologo
    if ($LASTEXITCODE -ne 0) { throw "Release 建置失敗（$LASTEXITCODE）" }
}

$exe = Join-Path $project 'x64\Release\MarkdownShell\MarkdownShell.exe'
if (-not (Test-Path $exe)) { throw "找不到 $exe，請先建置 Release" }

$iscc = (Get-Command iscc -ErrorAction SilentlyContinue).Source
if (-not $iscc) { throw '找不到 ISCC，請先 scoop install extras/inno-setup' }

& $iscc "/DAppVersion=$Version" (Join-Path $PSScriptRoot 'MarkdownShell.iss')
if ($LASTEXITCODE -ne 0) { throw "ISCC 失敗（$LASTEXITCODE）" }

Get-ChildItem $PSScriptRoot -Filter "MarkdownShell-Setup-$Version.exe" | Select-Object FullName, @{n='MB';e={[math]::Round($_.Length/1MB,1)}}
