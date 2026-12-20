# Builds the radio with ESP-IDF (idf/) on Windows.
#
# ESP-IDF does not work from a path with a space ("Smart spiker"): some components pass
# -L <path> to the linker unquoted, and idf.py resolves subst drives and junctions to the real
# path. So, as build-xiaozhi.ps1 does, the sources are mirrored to a work folder without
# spaces and built there; the image comes back to firmware/.
#
# Usage:  .\scripts\build-radio-idf.ps1
#         .\scripts\build-radio-idf.ps1 -Flash            (app only, keeps settings; COM8)
param(
    [string]$IdfPath = "C:\esp\esp-idf-v6.1.1",
    [string]$WorkDir = "C:\esp\work\radio-idf",
    [string]$Port = "COM8",
    [switch]$Flash
)

$ErrorActionPreference = "Stop"
$repo = Split-Path $PSScriptRoot -Parent
$outDir = Join-Path $repo "firmware"

# In CI idf.py is already on PATH; on a workstation export.ps1 sets the environment up.
if (-not (Get-Command idf.py -ErrorAction SilentlyContinue)) {
    . (Join-Path $IdfPath "export.ps1") | Out-Null
}

# The version is taken from the release tag here, because the mirror has no .git folder.
$version = "dev"
$tag = (& git -C $repo describe --tags --abbrev=0 --match "v[0-9]*" 2>$null)
if ($LASTEXITCODE -eq 0 -and $tag -match '^v(\d+\.\d+\.\d+)$') { $version = "$($Matches[1])+idf" }

# build/ and sdkconfig stay in the work folder, so that the next build is incremental. But
# ESP-IDF takes from sdkconfig.defaults only the options that sdkconfig does not have yet, so a
# changed default would never reach a kept sdkconfig: it is removed when a defaults file in the
# repository is newer. A build/ made by another ESP-IDF installation goes as a whole.
$workIdf = Join-Path $WorkDir "idf"
$workConfig = Join-Path $workIdf "sdkconfig"
$workBuild = Join-Path $workIdf "build"
$description = Join-Path $workBuild "project_description.json"
if ((Test-Path $description) -and $env:IDF_PATH) {
    $builtWith = (Get-Content $description -Raw | ConvertFrom-Json).idf_path
    if ([IO.Path]::GetFullPath($builtWith) -ne [IO.Path]::GetFullPath($env:IDF_PATH)) {
        Write-Host "The work folder was built by $builtWith, starting afresh"
        Remove-Item -Recurse -Force $workBuild
        Remove-Item -Force $workConfig -ErrorAction SilentlyContinue
    }
}
if (Test-Path $workConfig) {
    $configTime = (Get-Item $workConfig).LastWriteTimeUtc
    $newer = Get-ChildItem (Join-Path $repo "idf") -Filter "sdkconfig.defaults*" |
        Where-Object { $_.LastWriteTimeUtc -gt $configTime }
    if ($newer) {
        Write-Host "sdkconfig is older than $($newer.Name -join ', '), making it again"
        Remove-Item -Force $workConfig
    }
}

# Mirror idf/, radio/ and tools/ (the build needs all three, at these relative places). build/,
# managed_components/, sdkconfig and the cloned libraries stay in the work folder (see above).
# dependencies.lock is mirrored: it pins the component versions that releases are built with.
foreach ($dir in "idf", "radio", "tools") {
    $from = Join-Path $repo $dir
    $to = Join-Path $WorkDir $dir
    robocopy $from $to /MIR /NFL /NDL /NJH /NJS /NP `
        /XD (Join-Path $from "build") (Join-Path $from "managed_components") `
            (Join-Path $to "build") (Join-Path $to "managed_components") `
            (Join-Path $to "components\ESP32-audioI2S\4.0.0") (Join-Path $to "components\Adafruit_NeoPixel\1.15.5") `
        /XF sdkconfig sdkconfig.old | Out-Null
    if ($LASTEXITCODE -ge 8) { throw "robocopy failed for $dir ($LASTEXITCODE)" }
}

$env:RADIO_VERSION = $version
Push-Location (Join-Path $WorkDir "idf")
try {
    idf.py build
    if ($LASTEXITCODE -ne 0) { throw "The build failed" }
}
finally {
    Pop-Location
}

New-Item -ItemType Directory -Force $outDir | Out-Null
$image = Join-Path $outDir "radio-idf-app.bin"
Copy-Item (Join-Path $WorkDir "idf\build\radio.bin") $image -Force
Write-Host "Image ($version): $image"

if ($Flash) {
    # Only the program: the bootloader, the settings and the files stay.
    python -m esptool --chip esp32s3 --port $Port erase-region 0xe000 0x2000
    if ($LASTEXITCODE -ne 0) { throw "erase-region failed" }
    python -m esptool --chip esp32s3 --port $Port -b 921600 write-flash 0x10000 $image
    if ($LASTEXITCODE -ne 0) { throw "write-flash failed" }
}
