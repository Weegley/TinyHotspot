# Validate the release contract of the x64 executable; never run it on the build host.
param([string]$Executable = './TinyHotspot.exe', [string]$Manifest = './TinyHotspot.txt')
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot/changelog.ps1"
$file = Get-Item -LiteralPath $Executable
$info = $file.VersionInfo
$version = "$($info.FileMajorPart).$($info.FileMinorPart).$($info.FileBuildPart)"
if ($version -cne $info.FileVersion -or $info.FilePrivatePart -ne 0 -or
    $info.ProductName -cne 'TinyHotspot' -or $file.Length -gt 1MB) { throw 'Unexpected executable version or size' }
$bytes = [IO.File]::ReadAllBytes($file.FullName)
if ([BitConverter]::ToUInt16($bytes, [BitConverter]::ToInt32($bytes, 60) + 4) -ne 0x8664 -or
    ![Text.Encoding]::Unicode.GetString($bytes).Contains('/Weegley/TinyHotspot/releases/')) {
    throw 'Expected an x64 build with the Weegley/TinyHotspot updater enabled'
}
$entry = Get-TinyChangelog (Get-Content CHANGELOG.md -Raw -Encoding utf8) $version
$sha256 = (Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
"$version $sha256" | Set-Content -LiteralPath $Manifest -Encoding ascii -NoNewline
if ($env:GITHUB_OUTPUT) {
    "version=$version", "sha256=$sha256", "published=$($entry.Published.ToString().ToLowerInvariant())" |
        Add-Content -LiteralPath $env:GITHUB_OUTPUT -Encoding utf8
}
Write-Host "TinyHotspot $version x64, $($file.Length) bytes, SHA-256 $sha256"
