function Get-TinyKilobytes([long]$Bytes) {
    if ($Bytes -le 0 -or $Bytes -gt 1MB) { throw 'Invalid TinyHotspot.exe byte count' }
    [int][Math]::Round($Bytes / 1000.0, [MidpointRounding]::AwayFromZero)
}

function Get-TinyChangelog {
    param([string]$Text, [version]$Version, [string]$SourceNotes, [long]$Bytes = 0)
    if ($Version.Build -lt 0 -or $Version.Revision -ge 0) { throw 'Expected a three-part version' }
    $tag = "v$Version"
    $text = $Text.Replace([string][char]13, '')
    $heading = "## $tag"
    $link = "> [$tag](https://github.com/Weegley/TinyHotspot/releases/tag/$tag)"
    $sections = [regex]::Matches($text, '(?ms)^## (?<tag>v\d+\.\d+\.\d+)[ \t]*\n(?<body>.*?)(?=^## |\z)')
    $current = @($sections | Where-Object { $_.Groups['tag'].Value -ceq $tag })
    if ($current.Count -ne 1) { throw "Expected one section for $tag" }
    $section = $current[0]
    $body = $section.Groups['body'].Value.Trim()
    $published = $body.StartsWith($link + [char]10)
    if ($published) { $body = $body.Substring($link.Length).Trim() }
    if ($body -cnotmatch "(?ms)\A### What's new\n(?<en>.*?)^### Что нового\n(?<ru>.*)\z" -or
        !$Matches.en.Trim() -or !$Matches.ru.Trim() -or [regex]::Matches($body, '(?m)^#{2,6} ').Count -ne 2) {
        throw "Missing or duplicate English/Russian notes for $tag"
    }
    $nl = [char]10
    # Authors write only the changes. Freeze the decimal size of this version once.
    if (!$published -and $Bytes) {
        $kb = Get-TinyKilobytes $Bytes
        $en = "- The portable EXE is about $kb KB ($Bytes bytes), including the updater."
        $ru = "- Один EXE со встроенным обновлением занимает около $kb КБ ($Bytes байт)."
        $body = "### What's new$nl$nl$en$nl$($Matches.en.Trim())$nl$nl### Что нового$nl$nl$ru$nl$($Matches.ru.Trim())"
    }
    $notes = "$heading$nl$nl$body$nl"
    if ($SourceNotes -and $SourceNotes -cne $notes) { throw "Notes for $tag changed since the build" }
    if (!$published) {
        $original = $section.Groups['body']
        $suffix = if ($section.Index + $section.Length -lt $text.Length) { "$nl$nl" } else { "$nl" }
        $text = $text.Remove($original.Index, $original.Length).Insert($original.Index, "$nl$link$nl$nl$body$suffix")
    }
    [pscustomobject]@{ Notes = $notes; Changelog = $text; Published = $published }
}
