# Drives the Prism window with real Windows input.
#
# Why this file exists: a PowerShell that is not DPI aware gets virtualised
# window rectangles from Windows, so every click lands where the window is not.
# This script makes itself per-monitor DPI aware first, asks the window for its
# real rectangle, and then sends events with SendInput at real screen pixels.
#
# Usage:
#   powershell -File click_driver.ps1 -Steps "info;move:40,200;shot:a.png;click;shot:b.png"
#
# Steps, separated by ';':
#   info              print the window rectangle, display count and DPI
#   move:X,Y          move the pointer to a point inside the window (client px)
#   click             left click at the current point
#   rclick            right click at the current point
#   wheel:N           wheel N notches (positive = up)
#   shot:NAME.png     save a screenshot of the window into tmp\
#   sleep:MS          wait
#   at:X,Y            move and click in one step
#   rat:X,Y           move and right click in one step
#   key:VK            press a virtual key, given in hex (key:0x0D); key:0x28*4 repeats
param(
  [string]$Steps = "info",
  [string]$ProcessName = "prism",
  [string]$OutDir = "F:\AI\prism\tmp"
)
$ErrorActionPreference = "Stop"

Add-Type -TypeDefinition @'
using System;
using System.Text;
using System.Runtime.InteropServices;
public static class D {
  [DllImport("user32.dll")] public static extern bool SetProcessDpiAwarenessContext(IntPtr ctx);
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc cb, IntPtr p);
  [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
  [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
  [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern bool GetCursorPos(out POINT p);
  [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
  [DllImport("user32.dll")] public static extern uint GetDpiForWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern int GetSystemMetrics(int i);
  [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr hdc, uint flags);
  [DllImport("user32.dll")] public static extern int GetWindowText(IntPtr h, StringBuilder s, int n);
  [DllImport("user32.dll")] public static extern bool GetMonitorInfo(IntPtr m, ref MONITORINFO mi);
  [DllImport("user32.dll")] public static extern IntPtr MonitorFromWindow(IntPtr h, uint flags);
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
  [StructLayout(LayoutKind.Sequential)] public struct POINT { public int X, Y; }
  [StructLayout(LayoutKind.Sequential)] public struct MONITORINFO {
    public int cbSize; public RECT rcMonitor; public RECT rcWork; public uint dwFlags;
  }
  public delegate bool EnumProc(IntPtr h, IntPtr p);

  // SendInput: the same path a real mouse takes, so SDL sees a real event.
  [StructLayout(LayoutKind.Sequential)] public struct MOUSEINPUT {
    public int dx; public int dy; public uint mouseData; public uint dwFlags; public uint time; public IntPtr extra;
  }
  [StructLayout(LayoutKind.Sequential)] public struct INPUT {
    public uint type; public MOUSEINPUT mi;
  }
  [DllImport("user32.dll")] public static extern uint SendInput(uint n, INPUT[] inputs, int size);
  [DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint flags, IntPtr extra);

  // A key press the same way a keyboard makes it.
  public static void Key(byte vk) {
    keybd_event(vk, 0, 0, IntPtr.Zero);
    System.Threading.Thread.Sleep(70);
    keybd_event(vk, 0, 2, IntPtr.Zero);
    System.Threading.Thread.Sleep(140);
  }

  public static IntPtr Find(uint pid) {
    IntPtr found = IntPtr.Zero;
    EnumWindows(delegate(IntPtr h, IntPtr p) {
      uint owner; GetWindowThreadProcessId(h, out owner);
      if (owner == pid && IsWindowVisible(h)) { found = h; return false; }
      return true;
    }, IntPtr.Zero);
    return found;
  }
  public static string Title(IntPtr h) {
    StringBuilder sb = new StringBuilder(256);
    GetWindowText(h, sb, 256);
    return sb.ToString();
  }
  public static string MonitorOf(IntPtr h) {
    MONITORINFO mi = new MONITORINFO();
    mi.cbSize = Marshal.SizeOf(typeof(MONITORINFO));
    IntPtr mon = MonitorFromWindow(h, 2);
    if (!GetMonitorInfo(mon, ref mi)) return "unknown";
    return mi.rcMonitor.L + "," + mi.rcMonitor.T + " " +
           (mi.rcMonitor.R - mi.rcMonitor.L) + "x" + (mi.rcMonitor.B - mi.rcMonitor.T);
  }
  public static void Wheel(int notches) {
    INPUT[] list = new INPUT[1];
    list[0].type = 0; // INPUT_MOUSE
    list[0].mi.dwFlags = 0x0800; // MOUSEEVENTF_WHEEL
    list[0].mi.mouseData = (uint)(notches * 120);
    SendInput(1, list, Marshal.SizeOf(typeof(INPUT)));
  }
  public static void Button(uint down, uint up) {
    INPUT[] list = new INPUT[2];
    list[0].type = 0; list[0].mi.dwFlags = down;
    list[1].type = 0; list[1].mi.dwFlags = up;
    SendInput(2, list, Marshal.SizeOf(typeof(INPUT)));
  }
}
'@
Add-Type -AssemblyName System.Drawing

# Per-monitor v2 before any rectangle is read, or every number below is scaled.
[D]::SetProcessDpiAwarenessContext([IntPtr](-4)) | Out-Null

$proc = Get-Process -Name $ProcessName -ErrorAction SilentlyContinue | Select-Object -First 1
if (-not $proc) { Write-Output "NO PROCESS $ProcessName"; exit 1 }
$hwnd = [D]::Find([uint32]$proc.Id)
if ($hwnd -eq [IntPtr]::Zero) { Write-Output "NO WINDOW"; exit 1 }

function Rect {
  $r = New-Object D+RECT
  [D]::GetWindowRect($hwnd, [ref]$r) | Out-Null
  return $r
}

function ShotFile([string]$name) {
  $r = Rect
  $w = $r.R - $r.L; $h = $r.B - $r.T
  $bmp = New-Object System.Drawing.Bitmap $w, $h
  $g = [System.Drawing.Graphics]::FromImage($bmp)
  $hdc = $g.GetHdc()
  [D]::PrintWindow($hwnd, $hdc, 2) | Out-Null
  $g.ReleaseHdc($hdc); $g.Dispose()
  $path = Join-Path $OutDir $name
  $bmp.Save($path, [System.Drawing.Imaging.ImageFormat]::Png)
  $w2 = $bmp.Width; $h2 = $bmp.Height
  $bmp.Dispose()
  Write-Output "shot $path ${w2}x${h2}"
}

# Bring the window forward with the Alt trick, which Windows always allows.
function Front {
  Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class K {
  [DllImport("user32.dll")] public static extern void keybd_event(byte k, byte scan, uint flags, IntPtr extra);
  public static void Alt() { keybd_event(0x12, 0, 0, IntPtr.Zero); System.Threading.Thread.Sleep(50); keybd_event(0x12, 0, 2, IntPtr.Zero); }
}
'@ -ErrorAction SilentlyContinue
  [K]::Alt()
  [D]::SetForegroundWindow($hwnd) | Out-Null
  Start-Sleep -Milliseconds 350
}

$start = New-Object D+POINT
[D]::GetCursorPos([ref]$start) | Out-Null
Front

foreach ($step in $Steps.Split(";")) {
  $step = $step.Trim()
  if ($step -eq "") { continue }
  $name, $arg = $step.Split(":", 2)
  switch ($name) {
    "info" {
      $r = Rect
      Write-Output ("window '{0}' rect {1},{2} {3}x{4} dpi {5} monitor {6} displays {7}" -f `
        [D]::Title($hwnd), $r.L, $r.T, ($r.R - $r.L), ($r.B - $r.T), [D]::GetDpiForWindow($hwnd), `
        [D]::MonitorOf($hwnd), [D]::GetSystemMetrics(80))
    }
    "move" {
      $p = $arg.Split(","); $r = Rect
      [D]::SetCursorPos($r.L + [int]$p[0], $r.T + [int]$p[1]) | Out-Null
      Start-Sleep -Milliseconds 450
      Write-Output "move $($p[0]),$($p[1])"
    }
    "click" { [D]::Button(0x0002, 0x0004); Start-Sleep -Milliseconds 400; Write-Output "click" }
    "rclick" { [D]::Button(0x0008, 0x0010); Start-Sleep -Milliseconds 400; Write-Output "rclick" }
    "wheel" { [D]::Wheel([int]$arg); Start-Sleep -Milliseconds 400; Write-Output "wheel $arg" }
    "shot" { ShotFile $arg }
    "key" {
      $count = 1
      $vktext = $arg
      if ($arg.Contains("*")) { $parts = $arg.Split("*"); $vktext = $parts[0]; $count = [int]$parts[1] }
      for ($i = 0; $i -lt $count; $i++) { [D]::Key([Convert]::ToByte($vktext, 16)) }
      Write-Output "key $vktext x$count"
    }
    "sleep" { Start-Sleep -Milliseconds ([int]$arg); Write-Output "sleep $arg" }
    "at" {
      $p = $arg.Split(","); $r = Rect
      [D]::SetCursorPos($r.L + [int]$p[0], $r.T + [int]$p[1]) | Out-Null
      Start-Sleep -Milliseconds 450
      [D]::Button(0x0002, 0x0004); Start-Sleep -Milliseconds 500
      Write-Output "at $($p[0]),$($p[1])"
    }
    "rat" {
      $p = $arg.Split(","); $r = Rect
      [D]::SetCursorPos($r.L + [int]$p[0], $r.T + [int]$p[1]) | Out-Null
      Start-Sleep -Milliseconds 450
      [D]::Button(0x0008, 0x0010); Start-Sleep -Milliseconds 500
      Write-Output "rat $($p[0]),$($p[1])"
    }
    default { Write-Output "unknown step $step" }
  }
}

[D]::SetCursorPos($start.X, $start.Y) | Out-Null
Write-Output "pointer back at $($start.X),$($start.Y)"
