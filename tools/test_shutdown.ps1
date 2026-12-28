# Reproduction test: launch OBS (scene already contains the subtitle source),
# wait, close it gracefully via WM_CLOSE, and report whether it exited cleanly
# and whether a new crash dump was written.
$ErrorActionPreference = "Continue"
$crashes = Join-Path $env:APPDATA "obs-studio\crashes"
$logs = Join-Path $env:APPDATA "obs-studio\logs"
$before = @()
if (Test-Path $crashes) { $before = Get-ChildItem $crashes -File | ForEach-Object { $_.Name } }

$proc = Start-Process -FilePath "C:\Program Files\obs-studio\bin\64bit\obs64.exe" -WorkingDirectory "C:\Program Files\obs-studio\bin\64bit" -PassThru
Start-Sleep -Seconds 13

$alive = $null -ne (Get-Process -Id $proc.Id -ErrorAction SilentlyContinue)
Write-Output ("launched pid=" + $proc.Id + " alive=" + $alive)

# Graceful close (no confirmation dialog unless recording/streaming is active)
if ($alive) { [void]$proc.CloseMainWindow() }
$exited = $proc.WaitForExit(20000)
if (-not $exited) {
    Write-Output "still running after WM_CLOSE, killing"
    try { $proc.Kill() } catch {}
}

$after = @()
if (Test-Path $crashes) { $after = Get-ChildItem $crashes -File | ForEach-Object { $_.Name } }
$new = $after | Where-Object { $before -notcontains $_ }
Write-Output ("exited_cleanly=" + $exited)
Write-Output ("new_crashes=" + ($(if ($new) { $new -join ", " } else { "none" })))

$log = Get-ChildItem $logs -File | Sort-Object LastWriteTime -Descending | Select-Object -First 1
Write-Output ("latest_log=" + $log.FullName)
Get-Content $log.FullName -Tail 6 | ForEach-Object { Write-Output ("  " + $_) }

$out = $proc.ExitCode
Write-Output ("exit_code=" + $out)
