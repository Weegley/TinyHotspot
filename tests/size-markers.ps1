$ErrorActionPreference = 'Stop'
. "$PSScriptRoot/../scripts/size-markers.ps1"

function Assert-Rejected([string]$Text) {
    try { $null = Update-TinySizeMarkers $Text $name 37 }
    catch { return }
    throw "Invalid markers accepted in $name"
}

foreach ($name in 'README.md', 'README_RU.md', 'docs/index.html', 'docs/ru/index.html') {
    try {
        $text = [IO.File]::ReadAllText((Join-Path "$PSScriptRoot/.." $name))
        $null = Update-TinySizeMarkers $text $name 37
    } catch {
        if ($env:GITHUB_ACTIONS) { Write-Host "::error file=${name}::$($_.Exception.Message)" }
        throw
    }
    Write-Host "Valid TinyHotspot size markers in $name"
    $open = '<!--tinyhotspot-size-->'
    $close = '<!--/tinyhotspot-size-->'
    $number = [regex]::Match($text, "$open([0-9]+)$close").Groups[1].Value
    if (!$number) { throw "No inline size in $name" }
    # Change surrounding copy and add unrelated quantities. Only marked digits may change.
    $text = $text.Replace('Just ', 'Windows 11 — ').Replace('Всего ', 'Windows 11 — ')
    $text += "`nJust 100 KB. Всего 100 КБ."
    $expected = $text.Replace("$open$number$close", "${open}37$close")
    Assert-Rejected ($text.Replace($open, ''))
    Assert-Rejected ($text + "${open}7$close")
    if ($name.EndsWith('.html')) {
        foreach ($space in '&#x0020;', '\u0020') {
            $expected = $expected.Replace("$number$space", "37$space")
            Assert-Rejected ($text.Replace($space, ' '))
        }
    }
    $actual = Update-TinySizeMarkers $text $name 37
    if ($actual -cne $expected -or (Update-TinySizeMarkers $actual $name 37) -cne $actual) {
        throw "Unexpected replacement in $name"
    }
}
Write-Host 'TinyHotspot size marker tests passed.'
