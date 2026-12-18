# Run after tests/panels.cpp --manual in the 1280 x 920 test window.
$ErrorActionPreference = 'Stop'
foreach ($theme in 'dark','light','offline','offline-dark') {
    $source="build/profile/panels-$theme.png"
    if ((magick identify -format '%wx%h' $source) -ne '1280x920') {throw 'Check panel capture dimensions'}
    foreach ($item in @{'session'='420x760+69+110';'send'='360x760+489+110';'receive'='360x760+849+110'}.GetEnumerator()) {
        magick $source -crop $item.Value +repage "docs/$($item.Key)-$theme.png"
        if ($LASTEXITCODE) {throw 'Panel crop failed'}
    }
}
