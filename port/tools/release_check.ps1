# The check every release must pass, on an INSTALLED copy (not the developer tree): its shader packs are whole, and
# the game gets into the first level on its own packs and settings with its characters drawn. (0.1.0 and 0.1.1 drew no
# character in any installed copy; their tests had only looked at the intro.)
#   .\release_check.ps1 -Game <install folder> [-Name relcheck] [-Timeout 900]
# Hidden, muted and scripted like every test (run_test.ps1). Pictures: runs\<Name>_<seconds>.png, one every 30 s
# from the first cut-scene on, then three in the level - LOOK at them: one must show a character. Also <Name>_title.png
# (the title screen) and <Name>_menu.png (the main menu): they must show the logo and the menu's art, not only its
# words (0.1.1 with the new renderer: GitHub issue 1).
# Exit code 0: nothing was found wrong, 1: something was.
param([Parameter(Mandatory)] [string]$Game, [string]$Name = "relcheck", [int]$Timeout = 900)
$port = Split-Path $PSScriptRoot -Parent
$runs = Join-Path $port "runs"
$bad = @()

# ---- the packs: every vertex shader of the game's has the list of its inputs
$pak = Join-Path $Game "native_shaders\shaders.dxil.pak"
if (-not (Test-Path $pak)) { "FAIL no $pak"; exit 1 }
$r = New-Object IO.BinaryReader ([IO.File]::OpenRead($pak))
[void]$r.ReadBytes(8); $count = $r.ReadUInt32(); $names = @{}
for ($i = 0; $i -lt $count; $i++) { $names[[Text.Encoding]::ASCII.GetString($r.ReadBytes($r.ReadUInt16()))] = 1; [void]$r.ReadUInt64() }
$r.Close()
$vs = @($names.Keys | Where-Object { $_ -match '^[0-9A-F]{16}\.vs\.dxil$' })
$without = @($vs | Where-Object { -not $names[($_ -replace '\.dxil$', '.inputs')] })
"packs: $count files, $($vs.Count) vertex shaders, $($without.Count) without their input list"
if ($without.Count -or -not $vs.Count) { $bad += "vertex shaders without their input list: $($without.Count)" }

# ---- the run
Remove-Item Env:XMD_NATIVE_SHADERS -ErrorAction SilentlyContinue   # (the install's own packs)
$env:XMD_TEST_CONFIG = Join-Path $runs "no_such_config.toml"        # (a player's first start: no settings file)
$env:XMD_TEST_SHOT_REQUEST = Join-Path $runs "shot_request.txt"
Get-ChildItem $runs -Filter "$Name*" -File | Where-Object { $_.Name -match "^$([regex]::Escape($Name))(_\d+|_level\d|_title|_menu|_notice|_problems)?(\.\d+)?\.(log|png)$" } | Remove-Item
$o = & powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot "run_test.ps1") -Seconds 10 -Shots 1 -Name $Name -Pad -Keep -Game $Game 2>&1
if (-not (($o | Out-String) -match 'left running, pid (\d+)')) { $o | Select-Object -Last 8; "FAIL the game did not start"; exit 1 }
$id = [int]$Matches[1]
$t0 = Get-Date
$logs = Join-Path $runs "$Name*.log"
# (the route, with a longer stop in the main menu: time for its picture)
$route = @(Get-Content (Join-Path $PSScriptRoot "route_level.txt") | Where-Object { $_ -notmatch '^#' })
# (first the notice about saving, which A closes; then the menu itself stays for its picture)
for ($i = 1; $i -lt $route.Count; $i++) { if ($route[$i - 1] -match 'MainMenuIntroActivated' -and $route[$i] -match '^wait ') { $route[$i] = "wait 8000`npress A 200`nwait 14000" } }
$route = @(($route -join "`n") -split "`n")
$route | Add-Content (Join-Path $runs "input.txt") -Encoding ascii
function Mine { $p = Get-Process -Id $id -ErrorAction SilentlyContinue; $p -and $p.ProcessName -eq "xmd" }
function Shot([string]$n) { & (Join-Path $PSScriptRoot "gshot.ps1") -Name $n }
$level = $false; $scenes = $false; $next = 0; $title = $false; $menu = $false; $menu2 = $false
while (((Get-Date) - $t0).TotalSeconds -lt $Timeout -and (Mine)) {
    $s = [int]((Get-Date) - $t0).TotalSeconds
    if (-not $scenes) { $scenes = [bool](Select-String -Path $logs -Pattern "OnCharacterSelection" -Quiet) }
    if (Select-String -Path $logs -Pattern "flash call: ShowHudComplete" -Quiet) { $level = $true; break }
    # (the title screen: the first 3D scene, a thousand draws a frame and more; the menu: its movie says it is up)
    if (-not $title -and (Select-String -Path $logs -Pattern 'native draws per frame: \d{4,}' -Quiet)) { $title = $true; Start-Sleep 4; Shot "${Name}_title" }
    if (-not $menu -and (Select-String -Path $logs -Pattern "flash call: MainMenuIntroActivated \(" -Quiet)) { $menu = $true; Start-Sleep 2; Shot "${Name}_notice" }
    # (the menu itself: once the notice has closed; the route leaves it up for 14 s)
    if ($menu -and -not $menu2 -and (Select-String -Path $logs -Pattern "flash call: HideConfirmMenuComplete \(" -Quiet)) { $menu2 = $true; Start-Sleep 3; Shot "${Name}_menu" }
    if ($scenes -and $s -ge $next) { Shot "${Name}_$s"; $next = $s + 30 }
    Start-Sleep 5
}
if ($level) {
    "in the level after $([int]((Get-Date) - $t0).TotalSeconds) s"
    Add-Content (Join-Path $runs "input.txt") "clear`nwait 6000`npress B 200`nwait 1500`npress B 200`nwait 2500`npress BACK 600`nwait 2500`npress BACK 600`nwait 2000" -Encoding ascii
    Start-Sleep 20
    for ($k = 1; $k -le 3 -and (Mine); $k++) { Shot "${Name}_level$k"; Start-Sleep 6 }
} else { $bad += "the level was not reached in $Timeout s" }
if (Mine) { Stop-Process -Id $id -Force; Remove-Item (Join-Path $runs "test_game.pid") -ErrorAction SilentlyContinue } else { $bad += "the game ended by itself" }
Start-Sleep 2

# ---- its log
# (oldest first: a long run's log is split into <Name>.4.log ... <Name>.1.log, <Name>.log)
$l = @(Get-ChildItem $logs | Where-Object { $_.Name -notmatch '_problems' } | Sort-Object LastWriteTime | ForEach-Object { Get-Content $_.FullName })
foreach ($p in "pipeline creation failed", ": 0 inputs", "no converted shader", "can't draw") {
    $n = @($l | Where-Object { $_.Contains($p) }).Count
    "'$p': $n lines"
    if ($n) { $bad += "'$p' in the log $n times" }
}
# ---- the title screen and the main menu: from the first 3D scene to the choice of a character, no draw may go
# without its shader (0.1.1: 230 to 520 a frame there, and a menu of words only)
if (-not $title) { $bad += "the title screen was not seen (no picture of it)" }
if (-not $menu) { $bad += "the main menu was not reached (no picture of it)" }
$stamp = { param($line) if ($line.Length -gt 24) { $line.Substring(1, 23) } else { "" } }
$from = $l | Where-Object { $_ -match 'native draws per frame: \d{4,}' } | Select-Object -First 1
$to = $l | Where-Object { $_.Contains("flash call: OnCharacterSelection") } | Select-Object -First 1
if ($from) {
    $a = & $stamp $from; $b = if ($to) { & $stamp $to } else { "9" }
    $front = @($l | Where-Object { $t = & $stamp $_; $t -ge $a -and $t -le $b })
    $drops = @($front | Select-String "native draws per frame: [\d.]+ asked.*?([\d.]+) no shader" | ForEach-Object { [double]$_.Matches[0].Groups[1].Value })
    $worst = ($drops | Measure-Object -Maximum).Maximum
    "title screen and main menu: draws without a shader per frame, most: $worst ($($drops.Count) readings)"
    foreach ($p in "pipeline creation failed", "no converted shader") { "  '$p' there: $(@($front | Where-Object { $_.Contains($p) }).Count) lines" }
    $front | Where-Object { $_.Contains("pipeline creation failed") -or $_.Contains("no converted shader") } | ForEach-Object { $_ -replace '^.*native renderer: ', '' } | Sort-Object -Unique | Select-Object -First 12 | ForEach-Object { "    $_" }
    if (-not $drops.Count) { $bad += "no draw counts from the title screen and main menu" }
    elseif ($worst -ge 1) { $bad += "title screen and main menu: up to $worst draws a frame without a shader" }
}
$skinned = @($l | Select-String "skinned draws per frame: ([\d.]+)" | ForEach-Object { [double]$_.Matches[0].Groups[1].Value })
"skinned draws per frame, most: $(($skinned | Measure-Object -Maximum).Maximum)"
if (-not ($skinned | Where-Object { $_ -gt 0 })) { $bad += "no skinned draw was counted" }
$l | Where-Object { $_ -match 'native draws per frame|skinned draws per frame' } | Select-Object -Last 2
if ($bad) { $bad | ForEach-Object { "FAIL $_" }; exit 1 }
"PASS - now look at the pictures: $runs\${Name}_*.png (title and menu: the logo and the menu's art; level: a character)"
