# Installs the built plugin into the OBS Studio 33+ modern plugin layout.
# Modern path (ProgramData): C:\ProgramData\obs-studio\plugins\<plugin>\<plugin>.dll
#                            C:\ProgramData\obs-studio\plugins\<plugin>\data\...
# Run elevated (writes to ProgramData).
$ErrorActionPreference = "Continue"
$log = Join-Path $PSScriptRoot "install.log"
try {
    $src = Split-Path -Parent $PSScriptRoot
    $dll = Join-Path $src "build\obs-subtitles-plugin.dll"
    if (-not (Test-Path $dll)) { throw "DLL not built: $dll" }

    # Remove previously misplaced copies (old core/ and legacy data dirs).
    $oldCore = "C:\Program Files\obs-studio\core\obs-subtitles-plugin"
    if (Test-Path $oldCore) { Remove-Item -Recurse -Force $oldCore }
    $oldLegacyData = "C:\Program Files\obs-studio\data\obs-plugins\obs-subtitles-plugin"
    if (Test-Path $oldLegacyData) { Remove-Item -Recurse -Force $oldLegacyData }

    # Modern third-party plugin layout under ProgramData.
    $modDir = "C:\ProgramData\obs-studio\plugins\obs-subtitles-plugin"
    New-Item -ItemType Directory -Force -Path $modDir | Out-Null
    Copy-Item $dll -Destination (Join-Path $modDir "obs-subtitles-plugin.dll") -Force

    $dataSrc = Join-Path $src "data\obs-plugins\obs-subtitles-plugin"
    $dataDst = Join-Path $modDir "data"
    New-Item -ItemType Directory -Force -Path $dataDst | Out-Null
    Copy-Item (Join-Path $dataSrc "*") -Destination $dataDst -Recurse -Force

    "INSTALLED OK: $modDir\obs-subtitles-plugin.dll" | Out-File -FilePath $log -Encoding utf8
    exit 0
} catch {
    ("INSTALL FAILED: " + $_.Exception.Message) | Out-File -FilePath $log -Encoding utf8
    exit 1
}
