# Runs the port and saves the game's own final image at one or more moments, using the runtime's F3 frame capture.
#
# usage: powershell -File tools\capture.ps1 -At 34,47,60 [-Name run] [-Script analysis\input.txt] [-Verbose2] [-Keep]
#   -At        seconds after launch at which to capture a frame; each is saved as analysis\<Name>-<seconds>.png
#   -Script    scripted pad input (see src\common\pad_input.cpp)
#   -Verbose2  the runtime's info lines in the log too (XBE_VERBOSE=1)
#   -Keep      leave the game running at the end instead of closing it
#   -Keys      window key presses as seconds:virtual-key pairs, e.g. 52:27 presses Esc at 52 s (27 = VK_ESCAPE,
#              112 = VK_F1); they go to the game window only, for the Recomp menu
#
# Every draw of the last captured frame stays in capture\<time>\ (frame.txt, textures,
# shaders, render targets).
#
# Screen grabs are deliberately not used: with display scaling or Windows HDR on, a desktop grab
# comes out cropped or with bright areas clipped to white.
param([string]$At = '34', [string]$Name = 'run', [string]$Script = '', [switch]$Verbose2, [switch]$Keep, [string]$Keys = '')
Add-Type -AssemblyName System.Drawing
Add-Type @'
using System; using System.Runtime.InteropServices;
public class Native {
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint msg, IntPtr w, IntPtr l);
}
'@
$root = Split-Path $PSScriptRoot -Parent
New-Item -ItemType Directory -Force (Join-Path $root 'analysis') | Out-Null   # where the images go
$out = Join-Path $root 'out\build\release'
$cap = Join-Path $out 'capture'
if (Get-Process MXvsATV -ErrorAction SilentlyContinue) { 'The game is already running (someone may be playing): close it first.'; exit 1 }
$env:XBE_VERBOSE = if ($Verbose2) { '1' } else { '' }
$env:MX_INPUT_SCRIPT = if ($Script) { (Resolve-Path $Script).Path } else { '' }
$env:MX_INPUT_T0 = [string][DateTimeOffset]::UtcNow.ToUnixTimeMilliseconds()   # script times run on through the game's relaunches
$env:XBE_CAPTURE_DIR = 'capture'
Remove-Item $cap, (Join-Path $out 'logs'), (Join-Path $out 'CrashDumps') -Recurse -Force -ErrorAction SilentlyContinue
$p = Start-Process -FilePath (Join-Path $out 'MXvsATV.exe') -WorkingDirectory $out -PassThru
$start = Get-Date
$pending = @($Keys -split ',' | Where-Object { $_ } | ForEach-Object { $kv = $_ -split ':'; [pscustomobject]@{ T = [double]$kv[0]; K = [int]$kv[1] } } | Sort-Object T)
function Send-Due([double]$until) {
    foreach ($k in $script:pending) {
        if ($k.T -gt $until -or $k.Sent) { continue }
        $w = $k.T - ((Get-Date) - $start).TotalSeconds
        if ($w -gt 0) { Start-Sleep -Milliseconds ([int]($w * 1000)) }
        $gw = Get-Process MXvsATV -ErrorAction SilentlyContinue | Where-Object { $_.MainWindowHandle -ne 0 } | Select-Object -First 1
        if ($gw) {
            [void][Native]::PostMessage($gw.MainWindowHandle, 0x100, [IntPtr]$k.K, [IntPtr]0)
            [void][Native]::PostMessage($gw.MainWindowHandle, 0x101, [IntPtr]$k.K, [IntPtr]0)
        }
        $k | Add-Member -NotePropertyName Sent -NotePropertyValue $true -Force
    }
}
foreach ($t in ($At -split ',' | ForEach-Object { [double]$_ } | Sort-Object)) {
    Send-Due $t
    $wait = $t - ((Get-Date) - $start).TotalSeconds
    if ($wait -gt 0) { Start-Sleep -Milliseconds ([int]($wait * 1000)) }
    $game = Get-Process MXvsATV -ErrorAction SilentlyContinue | Where-Object { $_.MainWindowHandle -ne 0 } | Select-Object -First 1
    if (-not $game) { "${t}s: the game is not running"; break }
    Remove-Item $cap -Recurse -Force -ErrorAction SilentlyContinue
    [void][Native]::PostMessage($game.MainWindowHandle, 0x100, [IntPtr]0x72, [IntPtr]0)   # WM_KEYDOWN VK_F3
    [void][Native]::PostMessage($game.MainWindowHandle, 0x101, [IntPtr]0x72, [IntPtr]0)   # WM_KEYUP
    $final = $null
    foreach ($try in 1..16) {   # the frame is written at the game's next presents
        Start-Sleep -Milliseconds 250
        $final = Get-ChildItem $cap -Recurse -Filter final.bmp -ErrorAction SilentlyContinue | Select-Object -First 1
        if ($final) { break }
    }
    if (-not $final) { "${t}s: no frame (the game is not presenting)"; continue }
    Start-Sleep -Milliseconds 300
    $img = [System.Drawing.Image]::FromFile($final.FullName)
    $png = New-Object System.Drawing.Bitmap $img.Width, $img.Height, ([System.Drawing.Imaging.PixelFormat]::Format24bppRgb)
    $g = [System.Drawing.Graphics]::FromImage($png); $g.DrawImage($img, 0, 0, $img.Width, $img.Height)
    $png.Save((Join-Path $root "analysis\$Name-$t.png")); $g.Dispose(); $img.Dispose(); $png.Dispose()
    Copy-Item (Join-Path $final.DirectoryName 'frame.txt') (Join-Path $root "analysis\$Name-$t.frame.txt") -ErrorAction SilentlyContinue   # that frame's draw list
    "${t}s: saved analysis\$Name-$t.png"
}
if (-not $Keep) { Stop-Process -Name MXvsATV -Force -ErrorAction SilentlyContinue }
