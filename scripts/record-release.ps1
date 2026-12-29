# Record the verified release independently of editable README and Pages content.
param([version]$Version, [string]$Notes, [long]$Bytes)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot/changelog.ps1"
$repo = $env:GITHUB_REPOSITORY
if ($repo -cne 'Weegley/TinyHotspot' -or $env:GITHUB_REF -cne 'refs/heads/main') {
    throw 'Unexpected documentation sync context'
}

# Use a fresh copy of main for one atomic, fast-forward-only documentation commit.
for ($attempt = 1; $attempt -le 3; $attempt++) {
    git fetch --no-tags --depth=1 origin refs/heads/main
    if ($LASTEXITCODE) { throw 'Cannot fetch main' }
    $root = Join-Path $env:RUNNER_TEMP "tiny-docs-$attempt"
    git worktree add --quiet --detach $root FETCH_HEAD
    if ($LASTEXITCODE) { throw 'Cannot prepare documentation tree' }
    $log = Join-Path $root 'CHANGELOG.md'
    $entry = Get-TinyChangelog ([IO.File]::ReadAllText($log)) $Version $Notes $Bytes
    if ($entry.Published) { break }
    [IO.File]::WriteAllText($log, $entry.Changelog)
    git -C $root -c user.name='github-actions[bot]' -c user.email='41898282+github-actions[bot]@users.noreply.github.com' commit -m 'Record TinyHotspot release in changelog [skip ci]' -- CHANGELOG.md
    if ($LASTEXITCODE) { throw 'Cannot commit release documentation' }
    git -C $root push origin HEAD:refs/heads/main
    if (!$LASTEXITCODE) { break }
    if ($attempt -eq 3) { throw 'Could not update main' }
}
