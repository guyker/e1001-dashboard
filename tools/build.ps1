param(
    [Parameter(Mandatory)]
    [ValidateSet('Firmware', 'Build', 'Preview', 'Run', 'CompileDb', 'Test', 'Check', 'Config-Check', 'Diff-Preview')]
    [string]$Target,
    [ValidatePattern('^[a-z0-9][a-z0-9_-]*$')]
    [string]$Dashboard,
    [ValidateSet('ok', 'stale', 'failed', 'error', 'low_battery')]
    [string]$State = 'ok',
    [string]$ConfigPath,
    [string]$Baseline
)

$ErrorActionPreference = 'Stop'
$env:PYTHONIOENCODING = 'utf-8'
$root = Split-Path -Parent $PSScriptRoot
$Target = switch ($Target) {
    Build { 'Firmware' }
    Run { 'Preview' }
    default { $Target }
}
if (($Dashboard -and $Target -notin @('Preview', 'Diff-Preview')) -or
    ($PSBoundParameters.ContainsKey('State') -and -not $Dashboard)) {
    throw 'Use a dashboard and optional state with Run, Preview, or Diff-Preview.'
}
if ($ConfigPath -and $Target -ne 'Config-Check') { throw '-ConfigPath requires Config-Check.' }
if ($Baseline -and $Target -ne 'Diff-Preview') { throw '-Baseline requires Diff-Preview.' }
$State = $State.ToLowerInvariant()
if ($Dashboard) { $Dashboard = $Dashboard.ToLowerInvariant() }

if ($Target -eq 'Check') {
    & $PSCommandPath Test
    & $PSCommandPath Firmware
    & $PSCommandPath Preview
    return
}

if ($Target -eq 'Diff-Preview') {
    if (-not $Dashboard -or -not $Baseline -or -not (Test-Path -LiteralPath $Baseline -PathType Leaf)) {
        throw 'Usage: build.ps1 Diff-Preview <dashboard> -Baseline <saved PNG> [-State <state>]'
    }
    $baselinePath = (Resolve-Path -LiteralPath $Baseline).Path
    $previewDir = Join-Path $root 'out\preview'
    $current = Join-Path $previewDir "$Dashboard-$State.png"
    $diff = Join-Path $previewDir "$Dashboard-$State-diff.png"
    if ($baselinePath -in @($current, $diff)) {
        throw 'Save the baseline to a separate file before running Diff-Preview.'
    }
    & $PSCommandPath Preview $Dashboard -State $State
    py -3 (Join-Path $PSScriptRoot 'preview-png.py') --diff $baselinePath $current $diff
    if ($LASTEXITCODE -ne 0) { throw 'Preview comparison failed.' }
    return
}

$pio = Get-Command pio -ErrorAction SilentlyContinue
$pioPath = if ($pio) { $pio.Source } else { Join-Path $HOME '.platformio\penv\Scripts\pio.exe' }
if (-not (Test-Path -LiteralPath $pioPath -PathType Leaf)) {
    throw 'PlatformIO Core was not found. Install PlatformIO IDE in VS Code and open this folder.'
}

if ($Target -eq 'Test') {
    & $pioPath test -d $root -e native
    if ($LASTEXITCODE -ne 0) { throw "Native tests failed (exit $LASTEXITCODE)." }
    return
}

if ($Target -eq 'Config-Check') {
    if (-not $ConfigPath) { $ConfigPath = Join-Path $root 'config\device.json' }
    if (-not (Test-Path -LiteralPath $ConfigPath -PathType Leaf)) {
        throw 'Config file not found. Create config\device.json from the example or pass -ConfigPath.'
    }
    $ConfigPath = (Resolve-Path -LiteralPath $ConfigPath).Path
}

if ($Target -eq 'CompileDb') {
    & $pioPath run -d $root -e e1001 -t compiledb
    if ($LASTEXITCODE -ne 0) { throw "Compile database generation failed (exit $LASTEXITCODE)." }
    Write-Output (Join-Path $root 'compile_commands.json')
    return
}

$environment = if ($Target -eq 'Firmware') { 'e1001' } else { 'preview' }
& $pioPath run -d $root -e $environment
if ($LASTEXITCODE -ne 0) { throw "PlatformIO build failed for $environment (exit $LASTEXITCODE)." }

$buildDir = Join-Path $root ".pio\build\$environment"
if ($Target -eq 'Config-Check') {
    & (Join-Path $buildDir 'program.exe') --check-config $ConfigPath
    if ($LASTEXITCODE -ne 0) { throw 'Configuration validation failed.' }
    return
}

$out = Join-Path $root 'out'
New-Item -ItemType Directory -Path $out -Force | Out-Null

if ($Target -eq 'Preview') {
    $previewDir = Join-Path $out 'preview'
    $renderer = Join-Path $buildDir 'program.exe'
    $converter = Join-Path $PSScriptRoot 'preview-png.py'
    if ($Dashboard) {
        $staging = Join-Path $out ('capture-' + [guid]::NewGuid().ToString('N'))
        New-Item -ItemType Directory -Path $staging | Out-Null
        try {
            & $renderer $staging $Dashboard $State
            if ($LASTEXITCODE -ne 0) { throw "Preview renderer failed (exit $LASTEXITCODE)." }
            py -3 $converter $staging
            if ($LASTEXITCODE -ne 0) { throw 'PNG conversion failed. Install Pillow (py -3 -m pip install pillow).' }
            New-Item -ItemType Directory -Path $previewDir -Force | Out-Null
            $file = "$Dashboard-$State.png"
            $capture = Join-Path $previewDir $file
            Move-Item -LiteralPath (Join-Path $staging $file) -Destination $capture -Force
            Write-Output $capture
        } finally {
            Remove-Item -LiteralPath $staging -Recurse -Force
        }
        return
    }
    if (Test-Path -LiteralPath $previewDir) { Remove-Item -LiteralPath $previewDir -Recurse -Force }
    New-Item -ItemType Directory -Path $previewDir -Force | Out-Null
    & $renderer $previewDir
    if ($LASTEXITCODE -ne 0) { throw "Preview renderer failed (exit $LASTEXITCODE)." }
    $sheet = Join-Path $out 'dashboard.png'
    py -3 $converter $previewDir $sheet
    if ($LASTEXITCODE -ne 0) { throw 'PNG conversion failed. Install Pillow (py -3 -m pip install pillow).' }
    return
}

$factory = Join-Path $buildDir 'firmware.factory.bin'
$app = Join-Path $buildDir 'firmware.bin'
$partitions = Join-Path $buildDir 'partitions.bin'
py -3 (Join-Path $PSScriptRoot 'verify-image.py') $factory $app $partitions
if ($LASTEXITCODE -ne 0) { throw 'Merged firmware verification failed; no new bundle was created.' }

# Validate the exact private snapshot that buildfs will package.
$deviceConfig = Join-Path $root 'config\device.json'
$fsImage = $null
if (Test-Path -LiteralPath $deviceConfig -PathType Leaf) {
    $staging = Join-Path $root ('out\config-image-' + [guid]::NewGuid().ToString('N'))
    $dataDir = Join-Path $staging 'data'
    New-Item -ItemType Directory -Path $dataDir -Force | Out-Null
    $previousDataDir = $env:PLATFORMIO_DATA_DIR
    $previousBuildDir = $env:PLATFORMIO_BUILD_DIR
    try {
        $snapshot = Join-Path $dataDir 'device.json'
        Copy-Item -LiteralPath $deviceConfig -Destination $snapshot
        & $PSCommandPath Config-Check -ConfigPath $snapshot
        # PlatformIO invalidates build outputs when the data directory changes.
        $env:PLATFORMIO_DATA_DIR = $dataDir
        $env:PLATFORMIO_BUILD_DIR = Join-Path $staging 'build'
        & $pioPath run -d $root -e e1001 -t buildfs
        if ($LASTEXITCODE -ne 0) { throw "Configuration image build failed (exit $LASTEXITCODE)." }
        $builtFs = Join-Path $env:PLATFORMIO_BUILD_DIR 'e1001\littlefs.bin'
        $expectedFsBytes = 0x6C0000  # the spiffs partition in default_32MB.csv
        if ((Get-Item -LiteralPath $builtFs).Length -ne $expectedFsBytes) {
            throw "littlefs.bin does not match the $expectedFsBytes-byte spiffs partition."
        }
        $fsImage = Join-Path $buildDir 'littlefs.bin'
        Copy-Item -LiteralPath $builtFs -Destination $fsImage -Force
    } finally {
        $env:PLATFORMIO_DATA_DIR = $previousDataDir
        $env:PLATFORMIO_BUILD_DIR = $previousBuildDir
        Remove-Item -LiteralPath $staging -Recurse -Force
    }
}

$bundle = Join-Path $out 'e1001-windows'
if (Test-Path -LiteralPath $bundle) { Remove-Item -LiteralPath $bundle -Recurse -Force }
New-Item -ItemType Directory -Path $bundle -Force | Out-Null
$image = Join-Path $bundle 'e1001-dashboard.bin'
$checksum = Join-Path $bundle 'SHA256.txt'
$guide = Join-Path $bundle 'FLASH-WINDOWS.md'
Copy-Item -LiteralPath $factory -Destination $image
Copy-Item -LiteralPath (Join-Path $root 'FLASH-WINDOWS.md') -Destination $guide
$hash = (Get-FileHash -LiteralPath $image -Algorithm SHA256).Hash
$checksums = @("$hash  e1001-dashboard.bin")
$files = @($image, $checksum, $guide)

if ($fsImage) {
    $configImage = Join-Path $bundle 'e1001-config.bin'
    Copy-Item -LiteralPath $fsImage -Destination $configImage
    $configHash = (Get-FileHash -LiteralPath $configImage -Algorithm SHA256).Hash
    $checksums += "$configHash  e1001-config.bin"
    $files += $configImage
} else {
    Write-Warning 'config\device.json was not found; the bundle has no e1001-config.bin. A device without a valid installed config will show its setup screen.'
}

Set-Content -LiteralPath $checksum -Value $checksums -Encoding Ascii
$zip = Join-Path $out 'e1001-windows.zip'
Compress-Archive -LiteralPath $files -DestinationPath $zip -Force
Write-Output $zip
