[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$BuildZip,
    [Parameter(Mandatory)][string]$PreviousInstall,
    [Parameter(Mandatory)][string]$Destination,
    [switch]$SkipSave
)

$ErrorActionPreference = 'Stop'
$archive = (Get-Item -LiteralPath $BuildZip).FullName
$previous = (Get-Item -LiteralPath $PreviousInstall).FullName
$target = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Destination)
if (Test-Path -LiteralPath $target) { throw "Destination already exists: $target" }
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

[IO.Directory]::Move($stage, $target)
$relative = [IO.Path]::GetRelativePath($stage, (Join-Path $install 'soh.exe'))
Join-Path $target $relative
