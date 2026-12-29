$ErrorActionPreference = 'Stop'
try {
    $ssh = (Get-Command ssh.exe -CommandType Application -ErrorAction Stop).Source
    $hostName = Read-Host 'SSH address or alias [root@169.254.199.99]'
    if ([string]::IsNullOrWhiteSpace($hostName)) { $hostName = 'root@169.254.199.99' }
    if ($hostName -notmatch '^(?:[a-zA-Z0-9_][a-zA-Z0-9_.-]*@)?[a-zA-Z0-9][a-zA-Z0-9_.-]*$') { throw 'Invalid SSH address or alias.' }
    $port = Read-Host 'SSH port [22]'
    if ([string]::IsNullOrWhiteSpace($port)) { $port = '22' }
    $number = 0
    if (-not [int]::TryParse($port, [ref]$number) -or $number -lt 1 -or $number -gt 65535) { throw 'Invalid port.' }
    $dir = Join-Path ([Environment]::GetFolderPath('Desktop')) 'NBT-Router-Test'
    New-Item -ItemType Directory -Force $dir | Out-Null
    $session = Get-Date -Format 'yyyyMMdd-HHmmss'
    foreach ($phase in @('stereo','5.1')) {
        Write-Host "`nPHASE $phase" -ForegroundColor Cyan
        Write-Host "Disconnect CarPlay. Select and play the $phase file in BMW's native player."
        Write-Host 'Keep CarPlay disconnected for now. Enter the SSH password if requested.'
        Write-Host 'After CONNECT NOW, connect CarPlay and start audio immediately.'
        Read-Host 'Press Enter when the native track is playing' | Out-Null
        $file = Join-Path $dir "$session-$phase.txt"
        $remote = 'echo NBT_CAPTURE_ARMED; sleep 30; echo NBT_SLOG_BEGIN; sloginfo; rc=$?; echo NBT_SLOG_END_RC_$rc; exit $rc'
        $writer = New-Object System.IO.StreamWriter($file, $false, (New-Object System.Text.UTF8Encoding($false)))
        $ok = $false
        try {
            & $ssh -T -p $number -o ConnectTimeout=8 -o ConnectionAttempts=1 -o HostKeyAlgorithms=+ssh-rsa -o MACs=+hmac-sha1 $hostName $remote | ForEach-Object {
                $writer.WriteLine([string]$_)
                if ($_ -eq 'NBT_CAPTURE_ARMED') { Write-Host 'CONNECT NOW: connect CarPlay and play audio. Capturing in 30 seconds.' -ForegroundColor Yellow }
                if ($_ -eq 'NBT_SLOG_BEGIN') { Write-Host 'Collecting system log. Please wait...' }
                if ($_ -eq 'NBT_SLOG_END_RC_0') { $ok = $true }
            }
            $code = $LASTEXITCODE
        } finally { $writer.Dispose() }
        if ($code -ne 0 -or !$ok) { throw "Capture incomplete: $file. Check SSH and retry the test." }
        Write-Host "Saved: $file" -ForegroundColor Green
    }
    Write-Host 'Review both logs before sharing: they are unfiltered and may contain personal data.'
} catch { Write-Host ('Error: ' + $_.Exception.Message) -ForegroundColor Red }
