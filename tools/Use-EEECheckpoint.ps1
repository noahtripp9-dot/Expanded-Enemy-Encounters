[CmdletBinding()]
param(
    [Parameter(Mandatory)][ValidateSet('Capture', 'Restore')][string]$Action,
    [Parameter(Mandatory)][string]$TestInstall,
    [Parameter(Mandatory)][string]$Checkpoint
)

$ErrorActionPreference = 'Stop'
$install = (Get-Item -LiteralPath $TestInstall).FullName
$exe = Join-Path $install 'soh.exe'
if (-not (Test-Path -LiteralPath $exe -PathType Leaf)) { throw "No soh.exe in $install" }
if (Get-Process -Name soh -ErrorAction SilentlyContinue | Where-Object Path -eq $exe) {
    throw 'Quit the test game before copying its saves.'
}

$save = Join-Path $install 'Save'
$snapshot = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Checkpoint)
$savePrefix = $save.TrimEnd('\') + '\'
$snapshotPrefix = $snapshot.TrimEnd('\') + '\'
if ($savePrefix.StartsWith($snapshotPrefix, [StringComparison]::OrdinalIgnoreCase) -or
    $snapshotPrefix.StartsWith($savePrefix, [StringComparison]::OrdinalIgnoreCase)) {
    throw 'Choose a checkpoint folder separate from the active Save folder.'
}

if ($Action -eq 'Capture') {
    if (-not (Test-Path -LiteralPath $save -PathType Container)) { throw 'Copy your test save into the install first.' }
    if (Test-Path -LiteralPath $snapshot) { throw "Checkpoint already exists: $snapshot" }
    $null = New-Item -ItemType Directory -Path ([IO.Path]::GetDirectoryName($snapshot)) -Force
    $stage = $snapshot + '.staging-' + [guid]::NewGuid()
    Copy-Item -LiteralPath $save -Destination $stage -Recurse
    [IO.Directory]::Move($stage, $snapshot)
    Write-Output $snapshot
    return
}

if (-not (Test-Path -LiteralPath $snapshot -PathType Container)) { throw "Checkpoint does not exist: $snapshot" }
if (-not (Get-ChildItem -LiteralPath $snapshot -File -Recurse | Select-Object -First 1)) {
    throw 'The checkpoint has no save files.'
}

$stage = Join-Path $install ('.eee-save-staging-' + [guid]::NewGuid())
Copy-Item -LiteralPath $snapshot -Destination $stage -Recurse
$backup = $null
if (Test-Path -LiteralPath $save) {
    $backupRoot = Join-Path $install '.eee-previous-saves'
    $null = New-Item -ItemType Directory -Path $backupRoot -Force
    $backup = Join-Path $backupRoot ([guid]::NewGuid().ToString())
    [IO.Directory]::Move($save, $backup)
}
try {
    [IO.Directory]::Move($stage, $save)
} catch {
    if ($backup -and -not (Test-Path -LiteralPath $save)) { [IO.Directory]::Move($backup, $save) }
    throw
}
Write-Output $save
