$ErrorActionPreference = 'Stop'
try {
    Write-Host 'NBT - diagnostyka przelaczania stereo / 5.1' -ForegroundColor Cyan
    Write-Host 'Podlacz kabel ENET, wlacz iDrive i przygotuj pendrive z plikami 2.0 i 5.1.'
    Write-Host 'W odtwarzaczu BMW wybierz plik 2.0. Auto powinno stac na postoju.'
    Write-Host 'SSH moze poprosic o potwierdzenie klucza i haslo. Haslo wpisujesz lokalnie.'
    $hostName = Read-Host 'Adres lub alias SSH [root@169.254.199.99]'
    if ([string]::IsNullOrWhiteSpace($hostName)) { $hostName = 'root@169.254.199.99' }
    if ($hostName -notmatch '^(?:[a-zA-Z0-9_][a-zA-Z0-9_.-]*@)?[a-zA-Z0-9][a-zA-Z0-9_.-]*$') { throw 'Nieprawidlowy adres lub alias SSH.' }
    $port = Read-Host 'Port SSH [22]'
    if ([string]::IsNullOrWhiteSpace($port)) { $port = '22' }
    $portNumber = 0
    if (-not [int]::TryParse($port, [ref]$portNumber) -or $portNumber -lt 1 -or $portNumber -gt 65535) { throw 'Nieprawidlowy port SSH.' }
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
        Write-Host 'Laczenie z NBT. Czekaj na komunikat START TESTU...' -ForegroundColor Yellow
        & $ssh -T -p $portNumber -o ConnectTimeout=8 -o ConnectionAttempts=1 -o ServerAliveInterval=10 -o ServerAliveCountMax=2 -o HostKeyAlgorithms=+ssh-rsa -o MACs=+hmac-sha1 $hostName $remote | ForEach-Object {
            $line = [string]$_
            $writer.WriteLine($line)
            if ($line -eq 'NBT_TRACE_START') {
                $started = $true
                Write-Host 'START TESTU: teraz przelacz 2.0 -> 5.1 -> 2.0 w odtwarzaczu BMW.' -ForegroundColor Green
                Write-Host 'Mozesz przelaczyc kilka razy w ciagu 60 sekund. Nie zamykaj okna.'
            } elseif ($line -eq 'NBT_TRACE_END_RC_0') { $ended = $true; Write-Host 'Slad zakonczony, pobieram log systemowy. Czekaj...' }
            elseif ($line -eq 'NBT_SLOG_END_RC_0') { $slogOk = $true }
            elseif ($line -eq 'NBT_TRACE_MISSING') { Write-Host 'Brak nbt_knob w aktywnej instalacji NBT.' -ForegroundColor Red }
        }
        $sshExit = $LASTEXITCODE
    } finally { $writer.Dispose() }
    if ($sshExit -ne 0 -or -not $started -or -not $ended) {
        Write-Host 'ZAPIS NIEKOMPLETNY. Sprawdz polaczenie SSH i komunikaty powyzej.' -ForegroundColor Red
    } elseif (!$slogOk) { Write-Host 'Slad zapisany, ale nie udalo sie potwierdzic pobrania sloginfo.' -ForegroundColor Yellow }
    else { Write-Host 'Zapis sladu i logu systemowego zakonczony.' -ForegroundColor Green }
    Write-Host "Plik: $log" -ForegroundColor Cyan
    Write-Host 'Przed publikacja sprawdz plik: moze zawierac nazwy utworow i dane telefonu.'
} catch {
    Write-Host ('Blad: ' + $_.Exception.Message) -ForegroundColor Red
}
