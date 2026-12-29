# Run in the release job on the exact commit and artifacts checked by the build job.
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot/changelog.ps1"
$repo = $env:GITHUB_REPOSITORY
$version = [version]$env:TINY_VERSION
$tag = "v$version"
$exe = 'dist/TinyHotspot.exe'
$manifest = 'dist/TinyHotspot.txt'
if ($repo -cne 'Weegley/TinyHotspot' -or $env:GITHUB_REF -cne 'refs/heads/main' -or
    (git rev-parse HEAD) -cne $env:GITHUB_SHA) { throw 'Unexpected release context' }

$hash = (Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash.ToLowerInvariant()
if ($hash -cne $env:TINY_SHA256 -or
    [Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes((Resolve-Path $manifest))) -cne "$version $hash") {
    throw 'The release files differ from the verified build'
}
$notes = (Get-TinyChangelog (Get-Content CHANGELOG.md -Raw -Encoding utf8) $version).Notes
$notesFile = Join-Path $env:RUNNER_TEMP 'tinyhotspot-notes.md'
[IO.File]::WriteAllText($notesFile, $notes)

function Get-ReleaseTagCommit {
    $refs = @(git ls-remote --tags origin "refs/tags/$tag" "refs/tags/$tag^{}")
    if ($LASTEXITCODE) { throw 'Cannot verify remote tag' }
    if ($refs.Count) { return ($refs[-1] -split '\s+')[0] }
}
# Listing stable releases also covers the initial release when /latest returns 404.
$stable = @(gh api "repos/$repo/releases?per_page=100" --paginate --jq '.[] | select(.draft == false and .prerelease == false) | .tag_name')
if ($LASTEXITCODE) { throw 'Cannot list stable releases' }
$existing = Get-ReleaseTagCommit
if (!$existing) {
    if ($stable -ccontains $tag) { throw "Missing tag for existing release $tag" }
    git push origin "$($env:GITHUB_SHA):refs/tags/$tag"
    if ($LASTEXITCODE) { throw "Cannot create $tag" }
}
if ((Get-ReleaseTagCommit) -cne $env:GITHUB_SHA) { throw "$tag points to another commit" }

$creating = $stable -cnotcontains $tag
if ($creating) {
    $latest = '--latest'
    foreach ($name in $stable) {
        if ($name -cnotmatch '^v\d+\.\d+\.\d+$') { throw "Unexpected stable tag $name" }
        if ([version]$name.Substring(1) -gt $version) { $latest = '--latest=false' }
    }
    gh release create $tag $exe $manifest --repo $repo --verify-tag $latest --title "TinyHotspot $tag" --notes-file $notesFile
    if ($LASTEXITCODE) { throw 'Release publication failed' }
}
$raw = gh api "repos/$repo/releases/tags/$tag"
if ($LASTEXITCODE) { throw 'Cannot confirm publication' }
$release = $raw | ConvertFrom-Json
if ($release.draft -or $release.prerelease -or $release.body.Replace([string][char]13, '').Trim() -cne $notes.Trim()) {
    throw 'Expected a stable release with the tested notes'
}
function Get-AssetHash([string]$Name) {
    $asset = @($release.assets | Where-Object name -CEQ $Name)
    if ($asset.Count -ne 1 -or $asset[0].state -ne 'uploaded' -or
        $asset[0].digest -cnotmatch '^sha256:([a-f0-9]{64})$') { throw "Invalid release asset: $Name" }
    $Matches[1]
}
# A retry may rebuild the same commit with another PE timestamp. Verify the original
# asset pair using GitHub's digests without ever overwriting a published executable.
$publishedHash = Get-AssetHash 'TinyHotspot.exe'
if ($creating -and $publishedHash -cne $hash) { throw 'Published EXE digest mismatch' }
$expected = [Text.Encoding]::ASCII.GetBytes("$version $publishedHash")
$expectedHash = [Convert]::ToHexString([Security.Cryptography.SHA256]::HashData($expected)).ToLowerInvariant()
if ((Get-AssetHash 'TinyHotspot.txt') -cne $expectedHash) { throw 'Published manifest digest mismatch' }

# The file SHA guards concurrent changes. Only link the section whose notes we tested.
$endpoint = "repos/$repo/contents/CHANGELOG.md"
for ($attempt = 1; $attempt -le 3; $attempt++) {
    $raw = gh api "$($endpoint)?ref=main"
    if ($LASTEXITCODE) { throw 'Cannot read current CHANGELOG.md' }
    $file = $raw | ConvertFrom-Json
    $text = [Text.Encoding]::UTF8.GetString([Convert]::FromBase64String($file.content))
    $entry = Get-TinyChangelog $text $version $notes
    if ($entry.Published) { return }
    $body = @{
        message = "Record $tag in CHANGELOG.md [skip ci]"
        content = [Convert]::ToBase64String([Text.Encoding]::UTF8.GetBytes($entry.Changelog))
        branch = 'main'
        sha = $file.sha
    } | ConvertTo-Json -Compress
    $body | gh api --method PUT $endpoint --input - --silent
    if (!$LASTEXITCODE) { return }
    Start-Sleep -Seconds 2
}
throw "Published $tag but could not update CHANGELOG.md"
