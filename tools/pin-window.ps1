Add-Type @"
using System;using System.Runtime.InteropServices;
public class P3 {
 [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h,IntPtr a,int x,int y,int w,int t,uint f);
 [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
 [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h,int c);
 [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h,out RECT r);
 public struct RECT { public int l,t,r,b; }
}
"@
$p = Get-Process prism | Where-Object { $_.MainWindowHandle -ne 0 } | Select-Object -First 1
$h = $p.MainWindowHandle
[P3]::ShowWindow($h,9) | Out-Null
[P3]::SetWindowPos($h,[IntPtr](-1),-1900,60,0,0,0x0041) | Out-Null   # NOSIZE + SHOWWINDOW
[P3]::SetForegroundWindow($h) | Out-Null
Start-Sleep -Milliseconds 400
$r = New-Object P3+RECT; [P3]::GetWindowRect($h,[ref]$r) | Out-Null
Write-Output ("pinned window " + $r.l + "," + $r.t + " " + ($r.r-$r.l) + "x" + ($r.b-$r.t))
