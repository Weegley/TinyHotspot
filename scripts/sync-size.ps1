# Use the latest stable asset for evergreen copy, and the specific tagged asset
# for frozen notes. They can differ when a previous workflow is retried.
param([version]$Version, [string]$Notes, [long]$Bytes)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot/changelog.ps1"
$repo = $env:GITHUB_REPOSITORY
if ($repo -cne 'Weegley/TinyHotspot' -or $env:GITHUB_REF -cne 'refs/heads/main') {
    throw 'Unexpected documentation sync context'
}

function Update-TinyFiles([string]$Root, [int]$KB) {
    $changed = @()
    foreach ($name in 'README.md', 'README_RU.md', 'docs/index.html', 'docs/ru/index.html') {
        $path = Join-Path $Root $name
        $text = [IO.File]::ReadAllText($path)
        $pattern = if ($name -match '_RU|/ru/') { '(?<=Всего )\d+(?= КБ\b)' } else { '(?<=Just )\d+(?= KB\b)' }
        if ($text -cnotmatch $pattern) { throw "Missing EXE size in $name" }
        $updated = $text -creplace $pattern, "$KB"
        if ($updated -cne $text) {
            [IO.File]::WriteAllText($path, $updated)
            $changed += $name
        }
    }
    if ($Version) {
        $log = Join-Path $Root 'CHANGELOG.md'
        $entry = Get-TinyChangelog ([IO.File]::ReadAllText($log)) $Version $Notes $Bytes
        if (!$entry.Published) {
            [IO.File]::WriteAllText($log, $entry.Changelog)
            $changed += 'CHANGELOG.md'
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
# Use a fresh copy of main for one atomic, fast-forward-only documentation commit.
for ($attempt = 1; $attempt -le 3; $attempt++) {
    git fetch --no-tags --depth=1 origin refs/heads/main
    if ($LASTEXITCODE) { throw 'Cannot fetch main' }
    $root = Join-Path $env:RUNNER_TEMP "tiny-docs-$attempt"
    git worktree add --quiet --detach $root FETCH_HEAD
    if ($LASTEXITCODE) { throw 'Cannot prepare documentation tree' }
    $changed = @(Update-TinyFiles $root $kb)
    if (!$changed.Count) { break }
    git -C $root -c user.name='github-actions[bot]' -c user.email='41898282+github-actions[bot]@users.noreply.github.com' commit -m 'Sync TinyHotspot release size and changelog [skip ci]' -- @changed
    if ($LASTEXITCODE) { throw 'Cannot commit release documentation' }
    git -C $root push origin HEAD:refs/heads/main
    if (!$LASTEXITCODE) { break }
    if ($attempt -eq 3) { throw 'Could not update main' }
}
# The branch push may already have started Pages. Check the exact commit
# before requesting a fallback build, including on a workflow retry.
$sha = git -C $root rev-parse HEAD
if ($LASTEXITCODE) { throw 'Cannot read the Pages source commit' }
foreach ($delay in 2, 5, 10) {
    Start-Sleep -Seconds $delay
    $raw = gh api "repos/$env:GITHUB_REPOSITORY/pages/builds?per_page=10"
    if ($LASTEXITCODE) { throw 'Cannot check the Pages build queue' }
    $existing = ($raw | ConvertFrom-Json) | Where-Object {
        $_.commit -eq $sha -and $_.status -in 'queued', 'building', 'built'
    }
    if ($existing) {
        Write-Host "Pages already scheduled or built for $sha"
        return
    }
}
gh api --method POST "repos/$env:GITHUB_REPOSITORY/pages/builds" --silent
if ($LASTEXITCODE) { throw 'Cannot request a Pages build' }
