# Runs the port and saves what its window shows, the settings panel included, which tools\capture.ps1 leaves out. Only
# the game's window is read (PrintWindow), so it may be covered.
#
# usage: powershell -File tools\winshot.ps1 -At 20,30 [-Name shot] [-Script analysis\input.txt] [-Keys sec:vk,...]
param([string]$At = '20', [string]$Name = 'shot', [string]$Script = '', [string]$Keys = '')
Add-Type -AssemblyName System.Drawing
Add-Type @'
using System; using System.Runtime.InteropServices;
public class Win {
    [StructLayout(LayoutKind.Sequential)] public struct R { public int l, t, r, b; }
    [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out R r);
    [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, uint flags);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint msg, IntPtr w, IntPtr l);
    [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
}
'@
[void][Win]::SetProcessDPIAware()
$root = Split-Path $PSScriptRoot -Parent
$out = Join-Path $root 'out\build\release'
New-Item -ItemType Directory -Force (Join-Path $root 'analysis') | Out-Null
if (Get-Process MXvsATV -ErrorAction SilentlyContinue) { 'The game is already running (someone may be playing): close it first.'; exit 1 }
$env:XBE_VERBOSE = '1'
$env:MX_INPUT_SCRIPT = if ($Script) { (Resolve-Path $Script).Path } else { '' }
$env:MX_INPUT_T0 = [string][DateTimeOffset]::UtcNow.ToUnixTimeMilliseconds()
$steps = @($At -split ',' | ForEach-Object { [pscustomobject]@{ T = [double]$_; K = 0 } })
$steps += @($Keys -split ',' | Where-Object { $_ } | ForEach-Object { $kv = $_ -split ':'; [pscustomobject]@{ T = [double]$kv[0]; K = [int]$kv[1] } })
$p = Start-Process -FilePath (Join-Path $out 'MXvsATV.exe') -WorkingDirectory $out -PassThru
$start = Get-Date
foreach ($s in ($steps | Sort-Object T)) {
    $wait = $s.T - ((Get-Date) - $start).TotalSeconds
    if ($wait -gt 0) { Start-Sleep -Milliseconds ([int]($wait * 1000)) }
    $game = Get-Process MXvsATV -ErrorAction SilentlyContinue | Where-Object { $_.MainWindowHandle -ne 0 } | Select-Object -First 1
    if (-not $game) { "$($s.T)s: the game is not running"; break }
    $h = $game.MainWindowHandle
    if ($s.K) {
        [void][Win]::PostMessage($h, 0x100, [IntPtr]$s.K, [IntPtr]0)
        Start-Sleep -Milliseconds 60
        [void][Win]::PostMessage($h, 0x101, [IntPtr]$s.K, [IntPtr]0xC0000000L)
        continue
    }
    $r = New-Object Win+R; [void][Win]::GetClientRect($h, [ref]$r)
    $bmp = New-Object System.Drawing.Bitmap $r.r, $r.b
    $g = [System.Drawing.Graphics]::FromImage($bmp); $dc = $g.GetHdc()
    [void][Win]::PrintWindow($h, $dc, 3)   # PW_CLIENTONLY | PW_RENDERFULLCONTENT
    $g.ReleaseHdc($dc); $g.Dispose()
    $bmp.Save((Join-Path $root "analysis\$Name-$($s.T).png")); $bmp.Dispose()
    "$($s.T)s: saved analysis\$Name-$($s.T).png"
}
Stop-Process -Name MXvsATV -Force -ErrorAction SilentlyContinue
