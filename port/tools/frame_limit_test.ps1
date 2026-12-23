# Background test of the frame rate limit (setting frame_rate_limit, kept at the game's Present): takes a test
# game into the first level with a starting limit, then changes the limit while the game runs (debug line
# "set frame_rate_limit N", what the Graphics menu's row does) and reports the frames a second the game's
# Present hook counted under each ("fps:" lines of the log, one every 5 s; the first after a change is left out).
#   .\frame_limit_test.ps1 [-Name flim] [-Start 60] [-Limits 30,60,144,0] [-Hold 27] [-VSync] [-MenuOnly]
# -VSync: the run has vsync on (XMD_TEST_VSYNC; the window is off-screen as in every test).
# -MenuOnly: stays on the title / main menu (route_title.txt) instead of going into the level.
# Ends only the game it started itself (by its process id).
param([string]$Name = "flim", [int]$Start = 60, [string]$Limits = "30,60,144,0", [int]$Hold = 27, [switch]$VSync,
      [switch]$MenuOnly, [int]$Timeout = 900)
$port = Split-Path $PSScriptRoot -Parent
$runs = Join-Path $port 'runs'
$config = Join-Path $runs "${Name}_config.toml"
$lines = @(Get-Content (Join-Path $runs 'test_config.toml')) | ForEach-Object {
    if ($_ -match '^frame_rate_limit\s*=') { "frame_rate_limit = $Start" } elseif ($_ -match '^vsync\s*=') { "vsync = $(if ($VSync) { 'true' } else { 'false' })" } else { $_ } }
[IO.File]::WriteAllLines($config, $lines)
$env:XMD_TEST_CONFIG = $config
$env:XMD_TEST_VSYNC = if ($VSync) { '1' } else { $null }
& (Join-Path $PSScriptRoot 'when_free.ps1') | Out-Null
if ($MenuOnly) {
    & (Join-Path $PSScriptRoot 'route_run.ps1') -Name $Name -Route 'route_title.txt' -Wait 20 -Lines 1 -Keep -Native -Scale 8 | Out-Null
    Start-Sleep 70
    "on the title / main menu"
} else {
    & (Join-Path $PSScriptRoot 'to_level.ps1') -Name $Name -Scale 8 -Timeout $Timeout
}
$pidf = Join-Path $runs 'test_game.pid'
$id = if (Test-Path $pidf) { [int](Get-Content $pidf) } else { 0 }
$log = Join-Path $runs "$Name.log"
function Fps([int]$from) {
    $all = @(Get-Content $log)
    $f = @($all[$from..($all.Count - 1)] | Where-Object { $_ -match '\] fps: ([\d.]+) frames/s' } | ForEach-Object { [double]$Matches[1] })
    $d = @($all[$from..($all.Count - 1)] | Where-Object { $_ -match 'native perf: [\d.]+ fps.* draws (\d+) ' } | ForEach-Object { [int]$Matches[1] })
    if ($f.Count -gt 1) { $f = $f[1..($f.Count - 1)] }
    "{0}   (draws a frame: {1})" -f (($f | ForEach-Object { $_.ToString('0.0') }) -join '  '), (($d | Select-Object -Last 2) -join ', ')
}
Select-String -Path $log -Pattern 'present:|frame rate:' | ForEach-Object { $_.Line.Substring(27) }
if ($id -and (Get-Process -Id $id -ErrorAction SilentlyContinue)) {
    "limit $Start (the start's), before the changes: $(Fps ([Math]::Max(0, @(Get-Content $log).Count - 400)))"
    foreach ($l in @($Limits -split "," | ForEach-Object { [int]$_ })) {
        $from = @(Get-Content $log).Count
        Add-Content (Join-Path $runs 'debug.txt') "set frame_rate_limit $l" -Encoding ascii
        Start-Sleep $Hold
        if (-not (Get-Process -Id $id -ErrorAction SilentlyContinue)) { "the game ended at limit $l"; break }
        "limit {0,3}: {1}" -f $l, (Fps $from)
    }
} else { "no game of this run is running" }
Select-String -Path $log -Pattern 'can.t draw the game|DEVICE_HUNG|crash:' | Select-Object -First 3 | ForEach-Object { $_.Line }
# (only the game this run started)
$p = if ($id) { Get-Process -Id $id -ErrorAction SilentlyContinue } else { $null }
if ($p -and $p.ProcessName -eq 'xmd') {
    Stop-Process -Id $id -Force; [void]$p.WaitForExit(30000); "stopped this run's game $id"
    if ((Test-Path $pidf) -and [int](Get-Content $pidf) -eq $id) { Remove-Item $pidf }
}
