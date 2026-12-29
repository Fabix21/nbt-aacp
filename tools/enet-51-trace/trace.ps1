$ErrorActionPreference = 'Stop'
try {
    Write-Host 'NBT - stereo / 5.1 switching diagnostics' -ForegroundColor Cyan
    Write-Host 'Connect ENET, switch on iDrive and prepare 2.0 and 5.1 files in the BMW player.'
    Write-Host 'Select the 2.0 file in the BMW player. Keep the vehicle parked.'
    Write-Host 'SSH may ask you to confirm the host key and enter a password locally.'
    $hostName = Read-Host 'SSH address or alias [root@169.254.199.99]'
    if ([string]::IsNullOrWhiteSpace($hostName)) { $hostName = 'root@169.254.199.99' }
    if ($hostName -notmatch '^(?:[a-zA-Z0-9_][a-zA-Z0-9_.-]*@)?[a-zA-Z0-9][a-zA-Z0-9_.-]*$') { throw 'Invalid SSH address or alias.' }
    $port = Read-Host 'SSH port [22]'
    if ([string]::IsNullOrWhiteSpace($port)) { $port = '22' }
    $portNumber = 0
    if (-not [int]::TryParse($port, [ref]$portNumber) -or $portNumber -lt 1 -or $portNumber -gt 65535) { throw 'Invalid SSH port.' }
    $ssh = (Get-Command ssh.exe -CommandType Application -ErrorAction Stop).Source
    $folder = Join-Path ([Environment]::GetFolderPath('Desktop')) 'NBT-Trace-51'
    New-Item -ItemType Directory -Force -Path $folder | Out-Null
    $log = Join-Path $folder ('trace-' + (Get-Date -Format 'yyyyMMdd-HHmmss-fff') + '.txt')
    $remote = 'cd /fs/ram3/nbt-aa-native || exit 11; if [ ! -x ./nbt_knob ]; then echo NBT_TRACE_MISSING; exit 12; fi; echo NBT_TRACE_START; LD_LIBRARY_PATH=/opt/sys/lib:/lib:/usr/lib ./nbt_knob --trace --seconds 60 --fifo /fs/ram3/nbt-trace-dummy.fifo; rc=$?; echo NBT_TRACE_END_RC_$rc; echo NBT_SLOG_BEGIN; sloginfo; slogrc=$?; echo NBT_SLOG_END_RC_$slogrc; exit $rc'
    $writer = New-Object System.IO.StreamWriter($log, $false, (New-Object System.Text.UTF8Encoding($false)))
    $started = $false
    $ended = $false
    $slogOk = $false
    try {
        Write-Host 'Connecting to NBT. Wait for START TEST...' -ForegroundColor Yellow
        & $ssh -T -p $portNumber -o ConnectTimeout=8 -o ConnectionAttempts=1 -o ServerAliveInterval=10 -o ServerAliveCountMax=2 -o HostKeyAlgorithms=+ssh-rsa -o MACs=+hmac-sha1 $hostName $remote | ForEach-Object {
            $line = [string]$_
            $writer.WriteLine($line)
            if ($line -eq 'NBT_TRACE_START') {
                $started = $true
                Write-Host 'START TEST: switch 2.0 -> 5.1 -> 2.0 in the BMW player now.' -ForegroundColor Green
                Write-Host 'You can repeat the switch during the 60-second trace. Keep this window open.'
            } elseif ($line -eq 'NBT_TRACE_END_RC_0') { $ended = $true; Write-Host 'Trace finished. Collecting the system log; please wait...' }
            elseif ($line -eq 'NBT_SLOG_END_RC_0') { $slogOk = $true }
            elseif ($line -eq 'NBT_TRACE_MISSING') { Write-Host 'nbt_knob was not found in the active NBT installation.' -ForegroundColor Red }
        }
        $sshExit = $LASTEXITCODE
    } finally { $writer.Dispose() }
    if ($sshExit -ne 0 -or -not $started -or -not $ended) {
        Write-Host 'INCOMPLETE CAPTURE. Check the SSH connection and messages above.' -ForegroundColor Red
    } elseif (!$slogOk) { Write-Host 'Trace saved, but sloginfo collection could not be confirmed.' -ForegroundColor Yellow }
    else { Write-Host 'Trace and system log capture completed.' -ForegroundColor Green }
    Write-Host "File: $log" -ForegroundColor Cyan
    Write-Host 'Review the file before sharing: it may contain track names and phone information.'
} catch {
    Write-Host ('Error: ' + $_.Exception.Message) -ForegroundColor Red
}
