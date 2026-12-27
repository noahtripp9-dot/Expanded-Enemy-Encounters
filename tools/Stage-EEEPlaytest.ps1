[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$BuildZip,
    [Parameter(Mandatory)][string]$PreviousInstall,
    [Parameter(Mandatory)][string]$Destination,
    [Parameter(Mandatory)][string]$ExpectedSourceSha,
    [Parameter(Mandatory)][string]$ExpectedWorkflowSha,
    [Parameter(Mandatory)][long]$ExpectedRunId,
    [Parameter(Mandatory)][string]$ExpectedZipSha256,
    [switch]$SkipSave
)

$ErrorActionPreference = 'Stop'
$archive = (Get-Item -LiteralPath $BuildZip).FullName
$previous = (Get-Item -LiteralPath $PreviousInstall).FullName
$target = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Destination)
if (Test-Path -LiteralPath $target) { throw "Destination already exists: $target" }
if ((Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash -ne $ExpectedZipSha256) {
    throw 'ZIP digest does not match the reviewed artifact ledger'
}
foreach ($name in 'soh.exe', 'shipofharkinian.json', 'oot.o2r') {
    if (-not (Test-Path -LiteralPath (Join-Path $previous $name) -PathType Leaf)) {
        throw "Previous installation is missing $name"
    }
}

$stage = Join-Path ([IO.Path]::GetDirectoryName($target)) ('.eee-stage-' + [guid]::NewGuid())
Expand-Archive -LiteralPath $archive -DestinationPath $stage
$executables = @(Get-ChildItem -LiteralPath $stage -Filter soh.exe -File -Recurse)
if ($executables.Count -ne 1) { throw "Expected one soh.exe in the artifact. Inspect $stage" }
$install = $executables[0].DirectoryName
if (-not (Test-Path -LiteralPath (Join-Path $install 'soh.o2r') -PathType Leaf)) {
    throw "The new package lacks soh.o2r. Inspect $stage"
}
$manifestPath = Join-Path $install 'build-manifest.json'
if (-not (Test-Path -LiteralPath $manifestPath)) { throw 'Package has no build manifest' }
$manifest = Get-Content -LiteralPath $manifestPath -Raw | ConvertFrom-Json
if ($manifest.track -ne 'field' -or $manifest.source_sha -ne $ExpectedSourceSha -or
    $manifest.workflow_sha -ne $ExpectedWorkflowSha -or [long]$manifest.run_id -ne $ExpectedRunId) {
    throw 'Package identity does not match the ordinary-track ledger'
}
if ((Get-FileHash -LiteralPath $executables[0].FullName).Hash -ne $manifest.exe_sha256 -or
    (Get-FileHash -LiteralPath (Join-Path $install 'soh.o2r')).Hash -ne $manifest.engine_archive_sha256) {
    throw 'Executable or engine archive digest mismatch'
}
$settingsPath = Join-Path $previous 'shipofharkinian.json'
$settings = Get-Content -LiteralPath $settingsPath -Raw | ConvertFrom-Json
if ($settings.CVars.gEnhancements.Autosave -ne 0) { throw 'Source settings must have autosave off' }

$carryForward = @('shipofharkinian.json', 'imgui.ini', 'oot.o2r', 'oot-mq.o2r', '.eee-checkpoints')
if (-not $SkipSave) { $carryForward += 'Save' }
foreach ($name in $carryForward) {
    $item = Join-Path $previous $name
    if (Test-Path -LiteralPath $item) {
        if (Test-Path -LiteralPath (Join-Path $install $name)) {
            throw "The artifact unexpectedly contains $name. Inspect $stage"
        }
        Copy-Item -LiteralPath $item -Destination $install -Recurse
    }
}

# Carry the complete current configuration, including camera, cheats and controls.
if ((Get-FileHash -LiteralPath $settingsPath).Hash -ne
    (Get-FileHash -LiteralPath (Join-Path $install 'shipofharkinian.json')).Hash) {
    throw 'Complete settings copy failed verification'
}
$database = Join-Path $previous 'gamecontrollerdb.txt'
if (Test-Path -LiteralPath $database) {
    $packagedDatabase = Join-Path $install 'gamecontrollerdb.txt'
    if (Test-Path -LiteralPath $packagedDatabase) {
        Copy-Item -LiteralPath $packagedDatabase -Destination (Join-Path $install 'gamecontrollerdb.packaged.txt')
    }
    Copy-Item -LiteralPath $database -Destination $packagedDatabase -Force
}
foreach ($name in @('Save', '.eee-checkpoints')) {
    $original = Join-Path $previous $name
    if (Test-Path -LiteralPath $original) {
        if ($SkipSave -and $name -eq 'Save') { continue }
        foreach ($file in Get-ChildItem -LiteralPath $original -File -Recurse) {
            $relative = [IO.Path]::GetRelativePath($previous, $file.FullName)
            if ((Get-FileHash -LiteralPath $file.FullName).Hash -ne
                (Get-FileHash -LiteralPath (Join-Path $install $relative)).Hash) {
                throw "Checkpoint/save copy mismatch: $relative"
            }
        }
    }
}
@{
    prototype = $manifest.prototype
    track = 'field'
    commit = $ExpectedSourceSha
    source_sha = $ExpectedSourceSha
    workflow_sha = $ExpectedWorkflowSha
    run = $ExpectedRunId
    zip_sha256 = $ExpectedZipSha256
    exe_sha256 = $manifest.exe_sha256
    engine_archive_sha256 = $manifest.engine_archive_sha256
    settings_sha256 = (Get-FileHash -LiteralPath $settingsPath).Hash.ToLowerInvariant()
} | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $install '.eee-build.json') -Encoding utf8

[IO.Directory]::Move($stage, $target)
$relative = [IO.Path]::GetRelativePath($stage, (Join-Path $install 'soh.exe'))
Join-Path $target $relative
