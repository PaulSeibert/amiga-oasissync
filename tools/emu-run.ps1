# Start one WinUAE instance on a preset, wait until the test disk has written the "done" file,
# then stop THAT instance (by process id: other sessions may have their own WinUAE running).
param([Parameter(Mandatory)][string]$Config, [Parameter(Mandatory)][string]$Done, [int]$Timeout = 1500)
$ErrorActionPreference = 'Stop'
$r = Invoke-CimMethod Win32_Process Create -Arguments @{
    CommandLine = "`"J:\amiga\WinUAE\winuae64.exe`" -f `"$Config`""; CurrentDirectory = 'J:\amiga\WinUAE' }
$procId = $r.ProcessId
"started WinUAE pid $procId"
$finished = $false
try {
    $deadline = (Get-Date).AddSeconds($Timeout)
    while ((Get-Date) -lt $deadline) {
        if ((Test-Path $Done) -and ((Get-Content $Done -Raw) -match 'done')) { $finished = $true; break }
        if (-not (Get-Process -Id $procId -ErrorAction SilentlyContinue)) { break }
        Start-Sleep 2
    }
    Start-Sleep 3
} finally {
    $p = Get-Process -Id $procId -ErrorAction SilentlyContinue
    if ($p) { Stop-Process -Id $procId -Force; $p.WaitForExit(10000) | Out-Null; "stopped pid $procId" }
}
if ($finished) { exit 0 } else { "timeout or emulator ended before done.txt"; exit 3 }
