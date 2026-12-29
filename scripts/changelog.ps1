function Get-TinyChangelog {
    param([string]$Text, [version]$Version, [string]$SourceNotes)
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
    $notes = "$heading$nl$nl$body$nl"
    if ($SourceNotes -and $SourceNotes -cne $notes) { throw "Notes for $tag changed since the build" }
    if (!$published) { $text = $text.Insert($section.Groups['body'].Index, "$nl$link$nl") }
    [pscustomobject]@{ Notes = $notes; Changelog = $text; Published = $published }
}
