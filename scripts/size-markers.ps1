# Inline comments are safe in rendered Markdown and HTML, but not inside
# attributes or JSON strings. There a specially encoded ordinary space
# immediately after the number marks it without changing the decoded text.
function Update-TinySizeMarkers([string]$Text, [string]$Name, [int]$KB) {
    $inline = '(?<=<!--tinyhotspot-size-->)[0-9]+(?=<!--/tinyhotspot-size-->)'
    if ([regex]::Matches($Text, $inline).Count -ne 1 -or
        [regex]::Matches($Text, '<!--/?tinyhotspot-size-->').Count -ne 2) {
        throw "Missing, invalid or duplicate TinyHotspot size marker in $Name"
    }
    $Text = $Text -creplace $inline, "$KB"
    if ($Name.EndsWith('.html')) {
        $meta = '(?<![\d.,])[0-9]+(?=&#x0020;)'
        $json = '(?<![\d.,])[0-9]+(?=\\u0020)'
        # Validate each field separately so a duplicate cannot hide a missing marker.
        foreach ($field in 'description', 'og:description', 'twitter:description') {
            $tags = [regex]::Matches($Text, ('<meta\b[^>]*\b(?:name|property)=["'']' + $field + '["''][^>]*>'))
            if ($tags.Count -ne 1 -or [regex]::Matches($tags[0].Value, $meta).Count -ne 1) {
                throw "Expected one size marker for $field in $Name"
            }
        }
        if ([regex]::Matches($Text, $meta).Count -ne 3 -or
            [regex]::Matches($Text, $json).Count -ne 1 -or
            $Text -cnotmatch ('"description"\s*:\s*"(?:[^"\\]|\\.)*?' + $json)) {
            throw "Invalid metadata or JSON-LD size markers in $Name"
        }
        $Text = $Text -creplace $meta, "$KB" -creplace $json, "$KB"
    }
    $Text
}
