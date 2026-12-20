param([ValidateSet('install', 'uninstall')][string]$Action)
$ErrorActionPreference = 'Stop'
$Pack = 'character-pack-01'
$Marker = '.speedball-dlc-files.json'

function Assert-OrdinaryDirectory([string]$Path) {
    $item = Get-Item -LiteralPath $Path -Force
    if (-not $item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw "Not an ordinary directory: $Path"
    }
}

function Get-PackHash([string]$Path) {
    $sha = [Security.Cryptography.SHA256]::Create()
    try {
        $stream = [IO.File]::OpenRead($Path)
        try { [BitConverter]::ToString($sha.ComputeHash($stream)).Replace('-', '') }
        finally { $stream.Dispose() }
    } finally { $sha.Dispose() }
}

function Assert-Pack([string]$Folder, [bool]$Installed) {
    Assert-OrdinaryDirectory $Folder
    $dirs = [Collections.Stack]::new()
    $dirs.Push(@{ Path = $Folder; Prefix = '' })
    $seen = 0
    while ($dirs.Count -gt 0) {
        $current = $dirs.Pop()
        foreach ($item in Get-ChildItem -LiteralPath $current.Path -Force) {
            $name = $current.Prefix + $item.Name
            if ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw "Unexpected link: $name" }
            if ($item.PSIsContainer) {
                if (-not $ExpectedDirectories.Contains($name)) { throw "Unexpected directory: $name" }
                $dirs.Push(@{ Path = $item.FullName; Prefix = $name + '/' })
            } elseif (-not ($Installed -and $name -ceq $Marker)) {
                if (-not $Expected.ContainsKey($name) -or
                    (Get-PackHash $item.FullName) -ne $Expected[$name]) {
                    throw "Missing, modified or unexpected pack file: $name"
                }
                $seen++
            }
        }
    }
    if ($seen -ne $Expected.Count) { throw 'Incomplete DLC pack.' }
}

try {
    if (-not $Action) {
        $selection = Read-Host 'A Nu Perspective: 1 Install, 2 Remove, Enter to cancel'
        $Action = @{ '1' = 'install'; '2' = 'uninstall' }[$selection]
        if (-not $Action) { exit 0 }
    }
    if (-not $env:APPDATA) { throw 'APPDATA is not set.' }
    $app = Join-Path $env:APPDATA 'Speedball'
    $prefs = Join-Path $app 'Speedball'
    $parent = Join-Path $prefs 'dlc'
    $destination = Join-Path $parent $Pack
    foreach ($path in @($app, $prefs, $parent)) {
        if (Get-Item -LiteralPath $path -Force -ErrorAction SilentlyContinue) { Assert-OrdinaryDirectory $path }
    }
    $manifestPath = Join-Path $PSScriptRoot 'pack-files.json'
    $manifest = [IO.File]::ReadAllText($manifestPath)
    $Expected = [Collections.Generic.Dictionary[string,string]]::new([StringComparer]::Ordinal)
    $ExpectedDirectories = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
    foreach ($prop in ($manifest | ConvertFrom-Json).PSObject.Properties) {
        $Expected.Add($prop.Name, $prop.Value)
        $name = $prop.Name
        while ($name.Contains('/')) {
            $name = $name.Substring(0, $name.LastIndexOf('/'))
            [void]$ExpectedDirectories.Add($name)
        }
    }
    if (-not $Expected.ContainsKey('manifest.json')) { throw 'Invalid DLC file manifest.' }
    if ($Action -eq 'install') {
        if (Get-Item -LiteralPath $destination -Force -ErrorAction SilentlyContinue) {
            throw 'A pack is already installed. Leave it in place or remove it first.'
        }
        $source = Join-Path $PSScriptRoot $Pack
        Assert-Pack $source $false
        [void][IO.Directory]::CreateDirectory($parent)
        $stage = Join-Path $parent ('.speedball-dlc-' + [guid]::NewGuid())
        try {
            Copy-Item -LiteralPath $source -Destination $stage -Recurse
            Assert-Pack $stage $false
            Copy-Item -LiteralPath $manifestPath -Destination (Join-Path $stage $Marker)
            [IO.Directory]::Move($stage, $destination)
        } finally {
            if (Test-Path -LiteralPath $stage) { Remove-Item -LiteralPath $stage -Recurse -Force }
        }
    } else {
        Assert-Pack $destination $true
        $installedMarker = Join-Path $destination $Marker
        if (-not (Test-Path -LiteralPath $installedMarker -PathType Leaf) -or
            [IO.File]::ReadAllText($installedMarker) -cne $manifest) {
            throw 'No matching installer-owned pack. Nothing was removed.'
        }
        Remove-Item -LiteralPath $destination -Recurse -Force
    }
    Write-Host 'Complete. Relaunch Speedball.'
    exit 0
} catch {
    Write-Host ('A Nu Perspective: ' + $_.Exception.Message)
    exit 1
}
