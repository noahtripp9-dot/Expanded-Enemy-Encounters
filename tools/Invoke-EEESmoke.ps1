[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$TestInstall,
    [ValidateSet('disabled','field','field-max','field-return','lake','trail','valley','river','meadow','colossus',
                 'fire-lobby','fresh')]
    [string[]]$Cases = @('disabled','field','field-max','field-return','lake','trail','valley','river','meadow','colossus'),
    [ValidateRange(30,300)][int]$TimeoutSeconds = 120
)

$ErrorActionPreference = 'Stop'
$install = (Get-Item -LiteralPath $TestInstall).FullName
$exe = Join-Path $install 'soh.exe'
$config = Join-Path $install 'shipofharkinian.json'
$log = Join-Path $install 'logs/Ship of Harkinian.log'
if (-not (Test-Path -LiteralPath (Join-Path $install '.eee-checkpoints') -PathType Container)) {
    throw 'Run only in a staged EEE test install with copied checkpoints.'
}
if ($Cases -contains 'fresh') {
    if ($Cases.Count -ne 1 -or (Test-Path -LiteralPath (Join-Path $install 'Save/file1.sav'))) {
        throw 'Run the fresh case by itself in a separately staged install with no save in slot 1.'
    }
} elseif (-not (Test-Path -LiteralPath (Join-Path $install 'Save/file1.sav') -PathType Leaf)) {
    throw 'This smoke test needs a copied adult save in slot 1.'
}
if (Get-Process -Name soh -ErrorAction SilentlyContinue | Where-Object Path -eq $exe) {
    throw 'The staged executable is already running.'
}

$original = [IO.File]::ReadAllBytes($config)
$reportPath = Join-Path $install ('.eee-smoke-' + (Get-Date -Format 'yyyyMMdd-HHmmss') + '-' + [guid]::NewGuid())
New-Item -ItemType Directory -Path $reportPath | Out-Null
$results = @()
try {
    foreach ($case in $Cases) {
        $settings = Get-Content -Raw -LiteralPath $config | ConvertFrom-Json -AsHashtable
        $enhancements = $settings.CVars.gEnhancements
        $enhancements.RandomizedEnemies = 0
        $enhancements.RandomizedEnemySizes = 0
        $encounters = $enhancements.ExpandedEnemyEncounters
        $encounters.Mode = [int]($case -ne 'disabled')
        $encounters.Enabled = $encounters.Mode
        $encounters.Density = if ($case -eq 'field-max') { 10 } else { 1 }
        $encounters.FieldBosses = 0
        $encounters.FieldIronKnuckle = 0
        if ($settings.CVars.Contains('gDeveloperTools')) { $settings.CVars.gDeveloperTools.DebugEnabled = 0 }
        $settings | ConvertTo-Json -Depth 100 | Set-Content -LiteralPath $config -Encoding utf8NoBOM
        if (Test-Path -LiteralPath $log) {
            $priorLog = Join-Path $reportPath "prior-$case.log"
            for ($attempt = 0; ; $attempt++) {
                try {
                    Move-Item -LiteralPath $log -Destination $priorLog
                    break
                } catch [IO.IOException] {
                    if ($attempt -ge 9) { throw }
                    Start-Sleep -Milliseconds 250
                }
            }
        }

        $process = $null
        $timer = [Diagnostics.Stopwatch]::StartNew()
        $result = [ordered]@{ case = $case; status = 'timeout'; detail = 'No completion marker' }
        try {
            $process = Start-Process -FilePath $exe -WorkingDirectory $install -WindowStyle Hidden -PassThru -Environment @{
                EEE_LOCAL_SMOKE = $case
                SHIP_HOME = $install
            }
            while ($timer.Elapsed.TotalSeconds -lt $TimeoutSeconds) {
                if (Test-Path -LiteralPath $log) {
                    $marker = Select-String -LiteralPath $log -Pattern '\[EEE smoke\] (PASS|FAIL)' | Select-Object -Last 1
                    if ($marker) {
                        $result.status = $marker.Matches[0].Groups[1].Value.ToLowerInvariant()
                        $result.detail = $marker.Line
                        break
                    }
                }
                if ($process.HasExited) {
                    $result.status = 'exit'
                    $result.detail = "Exited with code $($process.ExitCode)"
                    break
                }
                Start-Sleep -Milliseconds 500
            }
        } finally {
            if ($process) {
                try {
                    if (-not $process.HasExited) {
                        $null = $process.CloseMainWindow()
                        if (-not $process.WaitForExit(5000)) {
                            $process.Kill()
                            if (-not $process.WaitForExit(5000)) { throw "The staged game did not exit." }
                        }
                    }
                } finally {
                    $process.Dispose()
                }
            }
            if (Test-Path -LiteralPath $log) {
                Copy-Item -LiteralPath $log -Destination (Join-Path $reportPath "$case.log")
            }
        }
        $result.seconds = [Math]::Round($timer.Elapsed.TotalSeconds, 1)
        $results += [pscustomobject]$result
        [IO.File]::WriteAllBytes($config, $original)
    }
} finally {
    [IO.File]::WriteAllBytes($config, $original)
}
$results | ConvertTo-Json -AsArray | Set-Content -LiteralPath (Join-Path $reportPath 'results.json') -Encoding utf8NoBOM
$results | Format-Table -AutoSize
Write-Output $reportPath
if ($results.status -ne 'pass') {
    if (@($results | Where-Object status -ne 'pass').Count -gt 0) { exit 1 }
}
