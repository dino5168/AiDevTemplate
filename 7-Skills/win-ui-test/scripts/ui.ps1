#Requires -Version 7
# win-ui-test helper.  Usage (every PowerShell tool call starts fresh, so re-load each time):
#   . "<skill-dir>\scripts\ui.ps1"; Set-UiTarget -Name MyApp; Save-UiScreenshot "$scratch\s1.png" -Grid 100
#
# Safety: every function that sends mouse/keyboard input first calls Assert-UiForeground,
# which throws (and sends nothing) if the foreground window does not belong to the target process.
# Coordinates are always relative to the target window's top-left corner (GetWindowRect),
# i.e. the same pixel coordinates you see in Save-UiScreenshot output.

# (No Set-StrictMode here: the file is dot-sourced and strict mode would leak into the caller.)

if (-not ('WinUiTest.Native' -as [type])) {
    Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
namespace WinUiTest {
  public static class Native {
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
    [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern bool IsIconic(IntPtr h);
    [DllImport("user32.dll")] public static extern bool IsWindow(IntPtr h);
    [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h, int cmd);
    [DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint flags, UIntPtr extra);
    [DllImport("user32.dll")] public static extern void mouse_event(uint flags, int dx, int dy, uint data, UIntPtr extra);
    [DllImport("user32.dll")] public static extern int GetSystemMetrics(int i);
    [DllImport("user32.dll")] public static extern bool SetProcessDpiAwarenessContext(IntPtr v);
  }
}
'@
}

# Per-monitor DPI aware v2, so window rects / screen pixels are physical pixels.
try { [void][WinUiTest.Native]::SetProcessDpiAwarenessContext([IntPtr]::new(-4)) } catch {}
Add-Type -AssemblyName System.Drawing

$global:UiTarget = $null

# ---------------------------------------------------------------- target

function Set-UiTarget {
    <# Pick the target process (must have a main window). #>
    param([string]$Name, [int]$Id)
    $procs = if ($Id) { @(Get-Process -Id $Id -ErrorAction SilentlyContinue) }
             elseif ($Name) { @(Get-Process -Name $Name -ErrorAction SilentlyContinue) }
             else { throw 'Set-UiTarget: give -Name or -Id' }
    $procs = @($procs | Where-Object { $_.MainWindowHandle -ne [IntPtr]::Zero })
    if ($procs.Count -eq 0) { throw "Set-UiTarget: no window found for '$(if ($Id) { "PID $Id" } else { $Name })'" }
    if ($procs.Count -gt 1) {
        throw "Set-UiTarget: multiple processes: $(($procs | ForEach-Object { "$($_.Id) '$($_.MainWindowTitle)'" }) -join ', ') - use -Id"
    }
    $p = $procs[0]
    $global:UiTarget = [pscustomobject]@{ Name = $p.ProcessName; Pid = [uint32]$p.Id; Hwnd = $p.MainWindowHandle; Title = $p.MainWindowTitle }
    $global:UiTarget
}

function Get-UiTarget {
    if (-not $global:UiTarget) { throw 'No target. Call Set-UiTarget or Start-UiApp first.' }
    if (-not [WinUiTest.Native]::IsWindow($global:UiTarget.Hwnd)) { throw "Target window of $($global:UiTarget.Name) is gone (app closed or crashed?)." }
    $global:UiTarget
}

function Get-UiRect {
    <# Target window rect in screen pixels. #>
    $t = Get-UiTarget
    $r = New-Object WinUiTest.Native+RECT
    [void][WinUiTest.Native]::GetWindowRect($t.Hwnd, [ref]$r)
    [pscustomobject]@{ X = $r.Left; Y = $r.Top; Width = $r.Right - $r.Left; Height = $r.Bottom - $r.Top }
}

function Start-UiApp {
    <# Start an exe, wait for its main window, set it as target. #>
    param([Parameter(Mandatory)][string]$Path, [string[]]$ArgumentList, [string]$WorkingDirectory, [int]$TimeoutSeconds = 20)
    $sp = @{ FilePath = $Path; PassThru = $true }
    if ($ArgumentList) { $sp.ArgumentList = $ArgumentList }
    if ($WorkingDirectory) { $sp.WorkingDirectory = $WorkingDirectory }
    $p = Start-Process @sp
    $deadline = (Get-Date).AddSeconds($TimeoutSeconds)
    while ((Get-Date) -lt $deadline) {
        Start-Sleep -Milliseconds 300
        $p.Refresh()
        if ($p.HasExited) { throw "Start-UiApp: process exited with code $($p.ExitCode)" }
        if ($p.MainWindowHandle -ne [IntPtr]::Zero) { Start-Sleep -Milliseconds 800; return Set-UiTarget -Id $p.Id }
    }
    throw "Start-UiApp: no window after $TimeoutSeconds s (PID $($p.Id) still running)"
}

function Stop-UiApp {
    <# Stop only the target process. #>
    $t = $global:UiTarget
    if ($t) { Stop-Process -Id $t.Pid -Force -ErrorAction SilentlyContinue; $global:UiTarget = $null }
}

# ---------------------------------------------------------------- safety

function Test-UiForeground {
    $t = Get-UiTarget
    $fgPid = [uint32]0
    [void][WinUiTest.Native]::GetWindowThreadProcessId([WinUiTest.Native]::GetForegroundWindow(), [ref]$fgPid)
    return $fgPid -eq $t.Pid
}

function Assert-UiForeground {
    <# Bring the target to the foreground; throw if it is not foreground afterwards. #>
    $t = Get-UiTarget
    if ([WinUiTest.Native]::IsIconic($t.Hwnd)) { [void][WinUiTest.Native]::ShowWindow($t.Hwnd, 9); Start-Sleep -Milliseconds 300 }
    for ($i = 0; $i -lt 3; $i++) {
        if (Test-UiForeground) { return }
        # Alt down -> SetForegroundWindow -> Alt up : lets a background process take the foreground.
        [WinUiTest.Native]::keybd_event(0x12, 0, 0, [UIntPtr]::Zero)
        [void][WinUiTest.Native]::SetForegroundWindow($t.Hwnd)
        [WinUiTest.Native]::keybd_event(0x12, 0, 2, [UIntPtr]::Zero)
        Start-Sleep -Milliseconds 300
    }
    if (-not (Test-UiForeground)) { throw "ABORT: foreground window is not $($t.Name) (PID $($t.Pid)); no input was sent." }
}

# ---------------------------------------------------------------- screenshot

function Save-UiScreenshot {
    <#
      Capture the target window (or -Full virtual screen) to PNG.
      -Grid N   : draw a labelled grid every N px (helps read coordinates).
      -Region x,y,w,h : crop, relative to the window (zoom into a detail).
    #>
    param([Parameter(Mandatory)][string]$Path, [int]$Grid = 0, [int[]]$Region, [switch]$Full, [switch]$NoActivate)
    if ($Full) {
        $x = [WinUiTest.Native]::GetSystemMetrics(76); $y = [WinUiTest.Native]::GetSystemMetrics(77)
        $w = [WinUiTest.Native]::GetSystemMetrics(78); $h = [WinUiTest.Native]::GetSystemMetrics(79)
    } else {
        if (-not $NoActivate) { Assert-UiForeground; Start-Sleep -Milliseconds 200 }
        $r = Get-UiRect; $x = $r.X; $y = $r.Y; $w = $r.Width; $h = $r.Height
        if ($Region) { $x += $Region[0]; $y += $Region[1]; $w = $Region[2]; $h = $Region[3] }
    }
    $bmp = New-Object System.Drawing.Bitmap $w, $h
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    try {
        $g.CopyFromScreen($x, $y, 0, 0, $bmp.Size)
        if ($Grid -gt 0) {
            $ox = if ($Region) { $Region[0] } else { 0 }; $oy = if ($Region) { $Region[1] } else { 0 }
            $pen = New-Object System.Drawing.Pen ([System.Drawing.Color]::FromArgb(110, 255, 0, 255)), 1
            $font = New-Object System.Drawing.Font 'Consolas', 9
            $bg = New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(180, 0, 0, 0))
            $fg = [System.Drawing.Brushes]::Yellow
            $startX = $Grid - ($ox % $Grid); if ($startX -eq $Grid) { $startX = 0 }
            for ($gx = $startX; $gx -lt $w; $gx += $Grid) {
                $g.DrawLine($pen, $gx, 0, $gx, $h)
                $g.FillRectangle($bg, $gx + 1, 0, 34, 13); $g.DrawString("$($gx + $ox)", $font, $fg, $gx + 1, 0)
            }
            $startY = $Grid - ($oy % $Grid); if ($startY -eq $Grid) { $startY = 0 }
            for ($gy = $startY; $gy -lt $h; $gy += $Grid) {
                $g.DrawLine($pen, 0, $gy, $w, $gy)
                $g.FillRectangle($bg, 0, $gy + 1, 34, 13); $g.DrawString("$($gy + $oy)", $font, $fg, 0, $gy + 1)
            }
        }
        $dir = Split-Path -Parent $Path
        if ($dir -and -not (Test-Path $dir)) { New-Item -ItemType Directory -Force $dir | Out-Null }
        $bmp.Save($Path, [System.Drawing.Imaging.ImageFormat]::Png)
    } finally { $g.Dispose(); $bmp.Dispose() }
    "saved $Path (${w}x${h})"
}

# ---------------------------------------------------------------- mouse

function ConvertTo-UiAbsolute([int]$X, [int]$Y) {
    # window-relative px -> mouse_event absolute (0..65535 over the virtual desktop)
    $r = Get-UiRect
    $sx = $r.X + $X; $sy = $r.Y + $Y
    $vx = [WinUiTest.Native]::GetSystemMetrics(76); $vy = [WinUiTest.Native]::GetSystemMetrics(77)
    $vw = [WinUiTest.Native]::GetSystemMetrics(78); $vh = [WinUiTest.Native]::GetSystemMetrics(79)
    , @([int][math]::Round(($sx - $vx) * 65535.0 / ($vw - 1)), [int][math]::Round(($sy - $vy) * 65535.0 / ($vh - 1)))
}

function Move-UiMouse([int]$X, [int]$Y) {
    $a = ConvertTo-UiAbsolute $X $Y
    # MOVE | ABSOLUTE | VIRTUALDESK  (real move events - SetCursorPos does not trigger WinUI drag/hover)
    [WinUiTest.Native]::mouse_event(0x0001 -bor 0x8000 -bor 0x4000, $a[0], $a[1], 0, [UIntPtr]::Zero)
}

function Invoke-UiClick {
    param([Parameter(Mandatory)][int]$X, [Parameter(Mandatory)][int]$Y, [switch]$Right, [switch]$Double)
    Assert-UiForeground
    $down, $up = if ($Right) { 0x0008, 0x0010 } else { 0x0002, 0x0004 }
    Move-UiMouse $X $Y; Start-Sleep -Milliseconds 80
    $n = if ($Double) { 2 } else { 1 }
    for ($i = 0; $i -lt $n; $i++) {
        [WinUiTest.Native]::mouse_event($down, 0, 0, 0, [UIntPtr]::Zero)
        Start-Sleep -Milliseconds 40
        [WinUiTest.Native]::mouse_event($up, 0, 0, 0, [UIntPtr]::Zero)
        Start-Sleep -Milliseconds 60
    }
    Start-Sleep -Milliseconds 250
}

function Invoke-UiDrag {
    param([Parameter(Mandatory)][int]$X1, [Parameter(Mandatory)][int]$Y1,
          [Parameter(Mandatory)][int]$X2, [Parameter(Mandatory)][int]$Y2, [int]$Steps = 25)
    Assert-UiForeground
    # Hover first (approach from 6 px away, then settle) so WinUI raises PointerEntered on the
    # thin target (splitter etc.) before the press - a press right after a big jump is often missed.
    Move-UiMouse ($X1 - 6) ($Y1 - 6); Start-Sleep -Milliseconds 150
    Move-UiMouse $X1 $Y1; Start-Sleep -Milliseconds 200
    [WinUiTest.Native]::mouse_event(0x0002, 0, 0, 0, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 150
    for ($i = 1; $i -le $Steps; $i++) {
        Move-UiMouse ([int]($X1 + ($X2 - $X1) * $i / $Steps)) ([int]($Y1 + ($Y2 - $Y1) * $i / $Steps))
        Start-Sleep -Milliseconds 20
    }
    Start-Sleep -Milliseconds 200
    if (-not (Test-UiForeground)) { [WinUiTest.Native]::mouse_event(0x0004, 0, 0, 0, [UIntPtr]::Zero); throw 'ABORT: lost foreground during drag (button released).' }
    [WinUiTest.Native]::mouse_event(0x0004, 0, 0, 0, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 300
}

function Invoke-UiScroll {
    <# -Notches positive = up, negative = down #>
    param([Parameter(Mandatory)][int]$X, [Parameter(Mandatory)][int]$Y, [Parameter(Mandatory)][int]$Notches)
    Assert-UiForeground
    Move-UiMouse $X $Y; Start-Sleep -Milliseconds 80
    [WinUiTest.Native]::mouse_event(0x0800, 0, 0, [uint32]([int]($Notches * 120) -band 0xFFFFFFFF), [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 250
}

# ---------------------------------------------------------------- keyboard

$script:UiVk = @{
    CTRL = 0x11; CONTROL = 0x11; SHIFT = 0x10; ALT = 0x12; WIN = 0x5B
    ENTER = 0x0D; ESC = 0x1B; ESCAPE = 0x1B; TAB = 0x09; SPACE = 0x20; BACK = 0x08; BACKSPACE = 0x08
    DELETE = 0x2E; DEL = 0x2E; INSERT = 0x2D; HOME = 0x24; END = 0x23; PAGEUP = 0x21; PAGEDOWN = 0x22
    LEFT = 0x25; UP = 0x26; RIGHT = 0x27; DOWN = 0x28; APPS = 0x5D
}
$script:UiExtended = @(0x2E, 0x2D, 0x24, 0x23, 0x21, 0x22, 0x25, 0x26, 0x27, 0x28, 0x5B, 0x5D)

function Get-UiVk([string]$k) {
    $u = $k.Trim().ToUpperInvariant()
    if ($script:UiVk.ContainsKey($u)) { return $script:UiVk[$u] }
    if ($u -match '^F([1-9]|1[0-2])$') { return 0x6F + [int]$Matches[1] }
    if ($u.Length -eq 1 -and $u -match '[A-Z0-9]') { return [int][char]$u }
    throw "Unknown key '$k'"
}

function Send-UiKeys {
    <#
      Send key combos, e.g.  Send-UiKeys 'Ctrl+S'   Send-UiKeys 'F2','Enter'   Send-UiKeys 'Ctrl+Shift+Z'
      For typing text (esp. Chinese / letters under an IME) use Send-UiText instead.
    #>
    param([Parameter(Mandatory)][string[]]$Combo, [int]$DelayMs = 200)
    foreach ($c in $Combo) {
        Assert-UiForeground
        $vks = @($c -split '\+' | ForEach-Object { Get-UiVk $_ })
        foreach ($vk in $vks) {
            $f = if ($script:UiExtended -contains $vk) { 1 } else { 0 }
            [WinUiTest.Native]::keybd_event([byte]$vk, 0, $f, [UIntPtr]::Zero); Start-Sleep -Milliseconds 20
        }
        [array]::Reverse($vks)
        foreach ($vk in $vks) {
            $f = if ($script:UiExtended -contains $vk) { 3 } else { 2 }
            [WinUiTest.Native]::keybd_event([byte]$vk, 0, $f, [UIntPtr]::Zero); Start-Sleep -Milliseconds 20
        }
        Start-Sleep -Milliseconds $DelayMs
    }
}

function Send-UiText {
    <# Type text via clipboard + Ctrl+V (avoids IME). The previous text clipboard is restored. #>
    param([Parameter(Mandatory)][string]$Text)
    Assert-UiForeground
    $old = $null; try { $old = Get-Clipboard -Raw } catch {}
    Set-Clipboard -Value $Text
    Start-Sleep -Milliseconds 100
    Send-UiKeys 'Ctrl+V' -DelayMs 400
    if ($null -ne $old) { Set-Clipboard -Value $old }
}
