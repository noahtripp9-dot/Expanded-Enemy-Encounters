[CmdletBinding()]
param(
    [Parameter(Mandatory)][ValidateSet('fire-shutter','forest-chest')][string]$Encounter,
    [Parameter(Mandatory)][string]$LogPath
)

$ErrorActionPreference = 'Stop'
$fire = $Encounter -eq 'fire-shutter'
$statePattern = if ($fire) {
    '\[EEE gate\] room=15 native=(?<native>\d+) extra=(?<extra>true|false) temp_clear=(?<temp>true|false) permanent_clear=(?<clear>true|false) shutter=(?<reward>barred|unbarred|unobserved)'
} else {
    '\[EEE chest\] room=6 native=(?<native>\d+) extra=(?<extra>true|false) temp_clear=(?<temp>true|false) permanent_clear=(?<clear>true|false) visible=(?<reward>true|false)'
}

$heldForExtra = $false
$heldForVanilla = $false
$releasedAfterClear = $false
$resetAndRespawned = $false
$active = $false
$resetPending = $false
$previousNative = $null
$lineNumber = 0

foreach ($line in [IO.File]::ReadAllLines((Resolve-Path -LiteralPath $LogPath).Path)) {
    $lineNumber++
    if ($line -match 'Scene Init - sceneNum:') {
        $active = $false
        $resetPending = $false
        $previousNative = $null
        continue
    }
    if ($fire -and $line -match '\[EEE gate\] Unfinished Fire Temple encounter reset on room exit') {
        $resetPending = $active
        $active = $false
        $previousNative = $null
        continue
    }
    if ($line -notmatch $statePattern) { continue }

    $native = [int]$Matches.native
    $extra = $Matches.extra -eq 'true'
    $tempClear = $Matches.temp -eq 'true'
    $permanentClear = $Matches.clear -eq 'true'
    $rewardReady = $Matches.reward -in @('unbarred', 'true')
    $rewardObserved = $Matches.reward -ne 'unobserved'

    if ($null -ne $previousNative -and $native -gt $previousNative) { $active = $false }
    $previousNative = $native
    if ($extra) {
        $active = $true
        if ($resetPending -and $native -gt 0) {
            $resetAndRespawned = $true
            $resetPending = $false
        }
    }
    if (-not $active) { continue }

    $enemiesAlive = $native -gt 0 -or $extra
    if ($enemiesAlive -and ($rewardReady -or $tempClear -or $permanentClear)) {
        throw "Enemies were still alive when the room cleared or reward became available at log line $lineNumber."
    }
    if ($rewardObserved -and -not $rewardReady) {
        $heldForExtra = $heldForExtra -or ($native -eq 0 -and $extra)
        $heldForVanilla = $heldForVanilla -or ($native -gt 0 -and -not $extra)
    }
    if (-not $enemiesAlive -and $permanentClear -and $rewardReady) {
        $releasedAfterClear = $true
        $active = $false
    }
}

$coverage = [ordered]@{
    encounter = $Encounter
    held_with_only_extra_alive = $heldForExtra
    held_with_only_vanilla_alive = $heldForVanilla
    released_after_all_defeated = $releasedAfterClear
}
if ($fire) { $coverage.reset_and_respawned_in_same_visit = $resetAndRespawned }
$coverage | ConvertTo-Json
if (-not ($heldForExtra -and $heldForVanilla -and $releasedAfterClear -and (-not $fire -or $resetAndRespawned))) {
    throw 'The log does not cover all of the required encounter states.'
}
