# Clicks by canvas position, not by guessed screen pixels.
#
# The app draws on a 1920x1080 canvas and the window scales that canvas to its
# client area. The screen point for a canvas point is therefore:
#
#   screen = client_origin + canvas * (client_height / 1080)
#
# client_origin and client_height come from Windows itself (GetClientRect and
# ClientToScreen) and the process is per-monitor DPI aware, so the numbers are
# real screen pixels and not the virtualised ones a plain PowerShell sees.
#
# Usage:
#   powershell -File aim.ps1 -Steps "info;c:1016,468;sleep:1500;shot:a.png"
#
# Steps, separated by ';':
#   info              print client rect, scale and canvas size
#   c:X,Y             left click at canvas X,Y
#   m:X,Y             move the pointer to canvas X,Y
#   r:X,Y             right click at canvas X,Y
#   key:0xNN          press a key (0xNN hexadecimal, *N repeats)
#   sleep:MS          wait
#   shot:NAME.png     save the window picture into tmp\
param(
  [string]$Steps = "info",
  [string]$ProcessName = "prism",
  [string]$OutDir = "F:\AI\prism\tmp",
  [int]$CanvasW = 1920,
  [int]$CanvasH = 1080
)
$ErrorActionPreference = "Stop"
Add-Type -AssemblyName System.Drawing

Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class A {
  [DllImport("user32.dll")] public static extern bool SetProcessDpiAwarenessContext(IntPtr ctx);
  [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h, ref POINT p);
  [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
  [DllImport("user32.dll")] public static extern void mouse_event(uint f, int dx, int dy, uint d, IntPtr e);
  [DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint f, IntPtr e);
  [DllImport("user32.dll")] public static extern uint GetDpiForWindow(IntPtr h);
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int left, top, right, bottom; }
  [StructLayout(LayoutKind.Sequential)] public struct POINT { public int x, y; }
}
'@

[A]::SetProcessDpiAwarenessContext([IntPtr](-4)) | Out-Null

$proc = Get-Process -Name $ProcessName -ErrorAction Stop | Where-Object { $_.MainWindowHandle -ne 0 } | Select-Object -First 1
if (-not $proc) { throw "no window for process $ProcessName" }
$hwnd = $proc.MainWindowHandle
[A]::SetForegroundWindow($hwnd) | Out-Null

$client = New-Object A+RECT
[A]::GetClientRect($hwnd, [ref]$client) | Out-Null
$origin = New-Object A+POINT
[A]::ClientToScreen($hwnd, [ref]$origin) | Out-Null
$cw = $client.right - $client.left
$ch = $client.bottom - $client.top
$scale = $ch / $CanvasH

function To-Screen($cx, $cy) {
  return @([int][math]::Round($origin.x + $cx * $scale), [int][math]::Round($origin.y + $cy * $scale))
}

function Save-Shot($name) {
  $bmp = New-Object System.Drawing.Bitmap $cw, $ch
  $g = [System.Drawing.Graphics]::FromImage($bmp)
  $g.CopyFromScreen($origin.x, $origin.y, 0, 0, (New-Object System.Drawing.Size $cw, $ch))
  $g.Dispose()
  if (-not (Test-Path $OutDir)) { New-Item -ItemType Directory -Path $OutDir | Out-Null }
  $path = Join-Path $OutDir $name
  $bmp.Save($path, [System.Drawing.Imaging.ImageFormat]::Png)
  $bmp.Dispose()
  Write-Output "shot $path ${cw}x${ch}"
}

foreach ($step in $Steps.Split(';')) {
  $s = $step.Trim()
  if ($s -eq '') { continue }
  $name, $arg = $s -split ':', 2
  switch ($name) {
    'info' {
      Write-Output ("client {0},{1} {2}x{3} dpi {4} scale {5:N4} canvas {6}x{7}" -f `
        $origin.x, $origin.y, $cw, $ch, [A]::GetDpiForWindow($hwnd), $scale, $CanvasW, $CanvasH)
    }
    'm' { $x, $y = $arg -split ','; $p = To-Screen ([int]$x) ([int]$y); [A]::SetCursorPos($p[0], $p[1]) | Out-Null }
    'c' {
      $x, $y = $arg -split ','; $p = To-Screen ([int]$x) ([int]$y)
      [A]::SetCursorPos($p[0], $p[1]) | Out-Null
      Start-Sleep -Milliseconds 120
      [A]::mouse_event(0x0002, 0, 0, 0, [IntPtr]::Zero)
      Start-Sleep -Milliseconds 40
      [A]::mouse_event(0x0004, 0, 0, 0, [IntPtr]::Zero)
      Write-Output ("c {0},{1} -> screen {2},{3}" -f $x, $y, $p[0], $p[1])
    }
    'r' {
      $x, $y = $arg -split ','; $p = To-Screen ([int]$x) ([int]$y)
      [A]::SetCursorPos($p[0], $p[1]) | Out-Null
      Start-Sleep -Milliseconds 120
      [A]::mouse_event(0x0008, 0, 0, 0, [IntPtr]::Zero)
      Start-Sleep -Milliseconds 40
      [A]::mouse_event(0x0010, 0, 0, 0, [IntPtr]::Zero)
      Write-Output ("r {0},{1} -> screen {2},{3}" -f $x, $y, $p[0], $p[1])
    }
    'key' {
      $vk = $arg
      $times = 1
      if ($vk -match '\*(\d+)$') { $times = [int]$Matches[1]; $vk = $vk -replace '\*\d+$', '' }
      $code = [Convert]::ToByte($vk, 16)
      for ($i = 0; $i -lt $times; $i++) {
        [A]::keybd_event($code, 0, 0, [IntPtr]::Zero)
        Start-Sleep -Milliseconds 40
        [A]::keybd_event($code, 0, 2, [IntPtr]::Zero)
        Start-Sleep -Milliseconds 60
      }
      Write-Output "key $vk x$times"
    }
    'sleep' { Start-Sleep -Milliseconds ([int]$arg); Write-Output "sleep $arg" }
    'shot' { Save-Shot $arg }
    default { Write-Output "unknown step $s" }
  }
}
