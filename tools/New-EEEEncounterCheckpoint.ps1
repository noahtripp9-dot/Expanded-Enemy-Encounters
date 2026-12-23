[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$SourceSlot,
    [Parameter(Mandatory)][string]$Checkpoint
)

$ErrorActionPreference = 'Stop'
$source = (Get-Item -LiteralPath $SourceSlot).FullName
$destination = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Checkpoint)
$sourceSaveDirectory = [IO.Path]::GetDirectoryName($source) + [IO.Path]::DirectorySeparatorChar
if ($destination.StartsWith($sourceSaveDirectory, [StringComparison]::OrdinalIgnoreCase)) {
    throw 'Place the checkpoint outside the source Save folder.'
}
if (Test-Path -LiteralPath $destination) { throw "Checkpoint already exists: $destination" }
if ([IO.Path]::GetFileName($source) -notmatch '^file[1-3]\.sav$') { throw 'Choose a Shipwright save slot.' }

$slot = Get-Content -Raw -LiteralPath $source | ConvertFrom-Json -AsHashtable
$state = $slot.sections.base.data
if ($slot.fileType -ne 0 -or $null -eq $state -or $state.linkAge -ne 0 -or $state.isMasterQuest) {
    throw 'Choose a standard adult Link Shipwright save slot.'
}

# Forest Temple scene 3, first Stalfos encounter in room 6, clear-triggered chest flag 0.
$forest = $state.sceneFlags[3]
if ($null -eq $forest -or -not $forest.Contains('clear') -or -not $forest.Contains('chest') -or
    -not $state.Contains('entranceIndex') -or -not $state.Contains('savedSceneNum')) {
    throw 'Save slot is missing expected scene or entrance fields.'
}
$forest.clear = [uint32]$forest.clear -band ([uint32]::MaxValue -bxor 0x40)
$forest.chest = [uint32]$forest.chest -band ([uint32]::MaxValue -bxor 1)
$state.entranceIndex = 0x169
$state.savedSceneNum = 3

$parent = [IO.Path]::GetDirectoryName($destination)
$null = New-Item -ItemType Directory -Path $parent -Force
$stage = $destination + '.staging-' + [guid]::NewGuid()
$null = New-Item -ItemType Directory -Path $stage
$slot | ConvertTo-Json -Depth 100 | Set-Content -Encoding utf8NoBOM -LiteralPath (Join-Path $stage 'file1.sav')
[IO.Directory]::Move($stage, $destination)
Write-Output $destination
