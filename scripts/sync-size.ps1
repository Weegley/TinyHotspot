# Work only on the checkout that passed marker validation. A concurrent push
# rejects our fast-forward instead of publishing a different, unchecked tree.
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot/changelog.ps1"
. "$PSScriptRoot/size-markers.ps1"
$repo = $env:GITHUB_REPOSITORY
if ($repo -cne 'Weegley/TinyHotspot' -or $env:GITHUB_REF -cne 'refs/heads/main') {
    throw 'Unexpected documentation sync context'
}

function Update-TinyFiles([string]$Root, [int]$KB) {
    $changed = @()
    foreach ($name in 'README.md', 'README_RU.md', 'docs/index.html', 'docs/ru/index.html') {
        $path = Join-Path $Root $name
        $text = [IO.File]::ReadAllText($path)
        $updated = Update-TinySizeMarkers $text $name $KB
        if ($updated -cne $text) {
            [IO.File]::WriteAllText($path, $updated)
            $changed += $name
        }
    }
    $changed
}

$raw = gh api "repos/$repo/releases/latest"
if ($LASTEXITCODE) { throw 'Cannot read latest stable release' }
$latest = $raw | ConvertFrom-Json
$asset = @($latest.assets | Where-Object name -CEQ 'TinyHotspot.exe')
if ($latest.draft -or $latest.prerelease -or $asset.Count -ne 1 -or $asset[0].state -ne 'uploaded') {
    throw 'Expected one public TinyHotspot.exe asset'
}
$kb = Get-TinyKilobytes $asset[0].size
Write-Host "Latest $($latest.tag_name): $($asset[0].size) bytes ($kb KB)"
$changed = @(Update-TinyFiles (Resolve-Path "$PSScriptRoot/..").Path $kb)
if ($changed.Count) {
    git -c user.name='github-actions[bot]' -c user.email='41898282+github-actions[bot]@users.noreply.github.com' commit -m 'Sync TinyHotspot release size' -- @changed
    if ($LASTEXITCODE) { throw 'Cannot commit size' }
    git push origin HEAD:refs/heads/main
    if ($LASTEXITCODE) { throw 'Cannot update main' }
}
