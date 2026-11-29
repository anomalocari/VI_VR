# Enumerate visible top-level windows that can be selected for theater capture.
$ErrorActionPreference = 'Stop'
Add-Type -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Text;
public static class VrWindowList {
  public delegate bool EnumWindowsProc(IntPtr hWnd, IntPtr lParam);
  [DllImport("user32.dll")] public static extern bool EnumWindows(EnumWindowsProc cb, IntPtr lp);
  [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr hWnd);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetWindowText(IntPtr hWnd, StringBuilder text, int count);
  [DllImport("user32.dll")] public static extern int GetWindowTextLength(IntPtr hWnd);
  [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr hWnd, out uint processId);
}
'@
$rows = [System.Collections.Generic.List[object]]::new()
$callback = [VrWindowList+EnumWindowsProc]{ param($h,$unused)
  if ([VrWindowList]::IsWindowVisible($h)) {
    $len=[VrWindowList]::GetWindowTextLength($h)
    if ($len -gt 0) {
      $sb=[Text.StringBuilder]::new($len+1); [void][VrWindowList]::GetWindowText($h,$sb,$sb.Capacity)
      $processIdValue=0; [void][VrWindowList]::GetWindowThreadProcessId($h,[ref]$processIdValue)
      try {$proc=(Get-Process -Id $processIdValue -ErrorAction Stop).ProcessName} catch {$proc='?'}
      $rows.Add([pscustomobject]@{Title=$sb.ToString(); Process=$proc; PID=$processIdValue; Hwnd=('0x{0:X}' -f $h.ToInt64())})
    }
  }; return $true
}
[void][VrWindowList]::EnumWindows($callback,[IntPtr]::Zero)
$rows | Sort-Object Process,Title | Format-Table -AutoSize
