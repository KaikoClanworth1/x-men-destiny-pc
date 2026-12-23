# Background test of "menu text fills in late" (player report on 0.1.2; src\native\textures.cpp: the glyph
# texture's write watch). Runs the menus at 30 frames a second, lets each page stand for a while (so the glyph
# texture's timed checks space out), opens the next one, and reports from the log how many frames late each
# change of a much-changed texture was shown. The renderer saves a picture two frames after such a texture was
# first drawn with new writes in it (runs\<Name>_text_<n>.png).
#   .\late_text_test.ps1 [-Name ltext] [-Old] [-Level] [-Stand 9] [-Timeout 900]
# -Old: as before the fix (XMD_TEST_NO_WATCH_AGAIN=1: no watch again, the writes wait for the next timed check).
# -Level: goes into the first level and walks the pause menu instead of the main menu.
# Ends only the game it started itself (by its process id).
param([string]$Name = "ltext", [switch]$Old, [switch]$Level, [double]$Stand = 9, [int]$Timeout = 900, [int]$Limit = 30)
$port = Split-Path $PSScriptRoot -Parent
$runs = Join-Path $port 'runs'
$config = Join-Path $runs "${Name}_config.toml"
$lines = @(Get-Content (Join-Path $runs 'test_config.toml')) | ForEach-Object {
    if ($_ -match '^frame_rate_limit\s*=') { "frame_rate_limit = $Limit" } else { $_ } }
[IO.File]::WriteAllLines($config, $lines)
$env:XMD_TEST_CONFIG = $config
$env:XMD_LOG_TEXTURE_CHANGES = '1'
$env:XMD_TEST_SHOT_ON_TEXT = Join-Path $runs "${Name}_text"
$env:XMD_TEST_NO_WATCH_AGAIN = if ($Old) { '1' } else { $null }
Get-ChildItem $runs -Filter "${Name}_text_*" -ErrorAction SilentlyContinue | Remove-Item
& (Join-Path $PSScriptRoot 'when_free.ps1') | Out-Null
$log = Join-Path $runs "$Name.log"
if ($Level) {
    & (Join-Path $PSScriptRoot 'to_level.ps1') -Name $Name -Scale 1 -Timeout $Timeout | Select-Object -Last 2
    # pause menu: Resume, X-Genes & Suits, Mutant Powers, Collectibles, Options, Quit
    $steps = 'START', 'DOWN', 'A', 'B', 'DOWN', 'A', 'B', 'DOWN', 'A', 'B', 'DOWN', 'A', 'A', 'B', 'DOWN', 'A', 'B', 'B', 'START', 'START', 'START'
} else {
    & (Join-Path $PSScriptRoot 'route_run.ps1') -Name $Name -Route 'route_title.txt' -Wait 20 -Lines 1 -Keep -Native -Scale 1 | Out-Null
    $t0 = Get-Date; $up = $false
    while (((Get-Date) - $t0).TotalSeconds -lt $Timeout) {
        if (Select-String -Path $log -Pattern 'flash call: MainMenuIntroActivated' -Quiet) { $up = $true; break }
        Start-Sleep 3
    }
    if (-not $up) { "no main menu after $Timeout s" } else { Start-Sleep 14; "main menu after $([int]((Get-Date) - $t0).TotalSeconds) s" }
    # main menu without saves: New Game, Options, Exit. Options: Video, Audio, Controls, Game, Graphics.
    $steps = 'DOWN', 'A', 'A', 'B', 'DOWN', 'A', 'B', 'DOWN', 'A', 'X', 'B', 'B', 'DOWN', 'A', 'B', 'DOWN', 'A', 'B', 'B', 'DOWN', 'A', 'B', 'UP', 'UP', 'A', 'B'
}
$pidf = Join-Path $runs 'test_game.pid'
$id = if (Test-Path $pidf) { [int](Get-Content $pidf) } else { 0 }
if ($id -and (Get-Process -Id $id -ErrorAction SilentlyContinue)) {
    Start-Sleep -Milliseconds ([int]($Stand * 1000))
    foreach ($s in $steps) {
        if (-not (Get-Process -Id $id -ErrorAction SilentlyContinue)) { "the game ended before step $s"; break }
        # (the game reads the file at the same time: try again when it is in use)
        for ($try = 0; $try -lt 20; $try++) {
            try { Add-Content (Join-Path $runs 'input.txt') "press $s 200" -Encoding ascii -ErrorAction Stop; break } catch { Start-Sleep -Milliseconds 100 }
        }
        Start-Sleep -Milliseconds ([int]($Stand * 1000))
    }
} else { "no game of this run is running" }
# the report
$all = @(Get-Content $log)
$ch = @($all | Where-Object { $_ -match 'texture ([0-9A-F]{8}) changed \(frame (\d+); (\d+) changes before; found by (the write watch|a timed check); shown (-?\d+) frames late' } |
    ForEach-Object { [pscustomobject]@{ Tex = $Matches[1]; Frame = [int]$Matches[2]; Before = [int]$Matches[3]; By = $Matches[4]; Late = [int]$Matches[5] } })
$much = @($ch | Where-Object { $_.Before -ge 8 })
"mode: $(if ($Old) { 'old (no watch again)' } else { 'fix (watched again)' }); changes logged: $($ch.Count), of much-changed textures: $($much.Count)"
$all | Where-Object { $_ -match 'dynamic texture' } | Select-Object -First 6 | ForEach-Object { $_ -replace '^.*native renderer: ', '  ' }
$seen = @($much | Where-Object { $_.Late -ge 0 })
"changes whose write was seen at a draw: $($seen.Count); frames late: $(($seen | ForEach-Object { $_.Late }) -join ' ')"
if ($seen.Count) { "  longest {0} frames = {1:0.0} s at $Limit frames a second; found by: {2}" -f ($seen | Measure-Object Late -Maximum).Maximum, (($seen | Measure-Object Late -Maximum).Maximum / $Limit), (($seen | Group-Object By | ForEach-Object { "$($_.Name) $($_.Count)" }) -join ', ') }
"perf (last lines):"
$all | Where-Object { $_ -match 'native perf: [\d.]+ fps' } | Select-Object -Last 3 | ForEach-Object { $_ -replace '^.*native perf: ', '  ' }
$all | Where-Object { $_ -match 'native perf: hashed per frame' } | Select-Object -Last 6 | ForEach-Object { if ($_ -match 'textures (\d+) KB') { "  textures hashed a frame: $($Matches[1]) KB" } }
$all | Where-Object { $_ -match 'native perf: textures:' } | Select-Object -Last 3 | ForEach-Object { if ($_ -match '(\d+) seen written') { "  seen written by the watch: $($Matches[1])" } }
Select-String -Path $log -Pattern 'can.t draw the game|DEVICE_HUNG|crash:' | Select-Object -First 3 | ForEach-Object { $_.Line }
$p = if ($id) { Get-Process -Id $id -ErrorAction SilentlyContinue } else { $null }
if ($p -and $p.ProcessName -eq 'xmd') {
    Stop-Process -Id $id -Force; [void]$p.WaitForExit(30000); "stopped this run's game $id"
    if ((Test-Path $pidf) -and [int](Get-Content $pidf) -eq $id) { Remove-Item $pidf }
}
Get-ChildItem $runs -Filter "${Name}_text_*.ppm" | ForEach-Object {
    $png = [IO.Path]::ChangeExtension($_.FullName, '.png')
    & python -c "import sys; from PIL import Image; im = Image.open(sys.argv[1]); im.thumbnail((1280, 1280)); im.save(sys.argv[2])" $_.FullName $png
    Remove-Item $_.FullName
}
"pictures: $(@(Get-ChildItem $runs -Filter "${Name}_text_*.png").Count)"
