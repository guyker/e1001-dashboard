param(
    [Parameter(Mandatory)]
    [ValidateSet('Firmware', 'Preview', 'CompileDb')]
    [string]$Target
)

$ErrorActionPreference = 'Stop'
$env:PYTHONIOENCODING = 'utf-8'
$root = Split-Path -Parent $PSScriptRoot
$pio = Get-Command pio -ErrorAction SilentlyContinue
$pioPath = if ($pio) { $pio.Source } else { Join-Path $HOME '.platformio\penv\Scripts\pio.exe' }
if (-not (Test-Path -LiteralPath $pioPath -PathType Leaf)) {
    throw 'PlatformIO Core was not found. Install PlatformIO IDE in VS Code and open this folder.'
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
$out = Join-Path $root 'out'
New-Item -ItemType Directory -Path $out -Force | Out-Null

if ($Target -eq 'Preview') {
    $previewDir = Join-Path $out 'preview'
    if (Test-Path -LiteralPath $previewDir) { Remove-Item -LiteralPath $previewDir -Recurse -Force }
    New-Item -ItemType Directory -Path $previewDir -Force | Out-Null
    & (Join-Path $buildDir 'program.exe') $previewDir
    if ($LASTEXITCODE -ne 0) { throw "Preview renderer failed (exit $LASTEXITCODE)." }
    $sheet = Join-Path $out 'dashboard.png'
    py -3 (Join-Path $PSScriptRoot 'preview-png.py') $previewDir $sheet
    if ($LASTEXITCODE -ne 0) { throw 'PNG conversion failed. Install Pillow (py -3 -m pip install pillow).' }
    return
}

$factory = Join-Path $buildDir 'firmware.factory.bin'
$app = Join-Path $buildDir 'firmware.bin'
$partitions = Join-Path $buildDir 'partitions.bin'
py -3 (Join-Path $PSScriptRoot 'verify-image.py') $factory $app $partitions
if ($LASTEXITCODE -ne 0) { throw 'Merged firmware verification failed; no new bundle was created.' }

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

# The configuration (with the Wi-Fi password) travels as a separate LittleFS image so that
# it never enters git or the firmware binary.
$deviceConfig = Join-Path $root 'config\device.json'
if (Test-Path -LiteralPath $deviceConfig -PathType Leaf) {
    $configBytes = (Get-Item -LiteralPath $deviceConfig).Length
    if ($configBytes -gt 8192) { throw "config\device.json is $configBytes bytes; the device reads at most 8192." }
    try { Get-Content -LiteralPath $deviceConfig -Raw | ConvertFrom-Json | Out-Null }
    catch { throw "config\device.json is not valid JSON: $($_.Exception.Message)" }
    $dataDir = Join-Path $root '.pio\config-image'
    if (Test-Path -LiteralPath $dataDir) { Remove-Item -LiteralPath $dataDir -Recurse -Force }
    New-Item -ItemType Directory -Path $dataDir -Force | Out-Null
    Copy-Item -LiteralPath $deviceConfig -Destination (Join-Path $dataDir 'device.json')
    $env:PLATFORMIO_DATA_DIR = $dataDir
    try { & $pioPath run -d $root -e e1001 -t buildfs }
    finally { Remove-Item Env:PLATFORMIO_DATA_DIR }
    if ($LASTEXITCODE -ne 0) { throw "Configuration image build failed (exit $LASTEXITCODE)." }
    $fsImage = Join-Path $buildDir 'littlefs.bin'
    $expectedFsBytes = 0x6C0000  # the spiffs partition in default_32MB.csv
    if ((Get-Item -LiteralPath $fsImage).Length -ne $expectedFsBytes) {
        throw "littlefs.bin does not match the $expectedFsBytes-byte spiffs partition."
    }
    $configImage = Join-Path $bundle 'e1001-config.bin'
    Copy-Item -LiteralPath $fsImage -Destination $configImage
    $configHash = (Get-FileHash -LiteralPath $configImage -Algorithm SHA256).Hash
    $checksums += "$configHash  e1001-config.bin"
    $files += $configImage
} else {
    Write-Warning 'config\device.json was not found; the bundle has no e1001-config.bin and the device will show its setup screen. Copy config\device.example.json to config\device.json and fill it in.'
}

Set-Content -LiteralPath $checksum -Value $checksums -Encoding Ascii
$zip = Join-Path $out 'e1001-windows.zip'
Compress-Archive -LiteralPath $files -DestinationPath $zip -Force
Write-Output $zip
