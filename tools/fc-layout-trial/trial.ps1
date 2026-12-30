# Windows PowerShell 5.1. Only the two fixed test modes are offered.
$ErrorActionPreference = 'Stop'
$log = $null
$exitCode = 1
try {
    Write-Host 'NBT 00FC / CarPlay 5.1 - proba przez ENET' -ForegroundColor Cyan
    Write-Host '1  AUDIO_CHANNEL_0 - proba zmiany 0x0001 na 0x000C i 30 s obserwacji.'
    Write-Host '   Poczekaj na RESTORE. Zmiana zrodla lub przerwanie moze pozostawic 0x000C.'
    Write-Host '2  A2I - ok. 200 ms stereo, powrot do normalnego trybu i ok. 10 s obserwacji.'
    $mode = Read-Host 'Tryb [1]'
    if ([string]::IsNullOrWhiteSpace($mode)) { $mode = '1' }
    if ($mode -eq '1') {
        $remote = 'cd /fs/ram3/nbt-aa-native && LD_LIBRARY_PATH=/opt/sys/lib:/lib:/usr/lib ./nbt_carplay --fc-layout-test'
    } elseif ($mode -eq '2') {
        $remote = 'cd /fs/ram3/nbt-aa-native && LD_LIBRARY_PATH=/opt/sys/lib:/lib:/usr/lib ./nbt_carplay --fc-layout-refresh'
    } else { throw 'Wybierz 1 lub 2.' }

    $target = Read-Host 'Adres SSH [root@169.254.199.99]'
    if ([string]::IsNullOrWhiteSpace($target)) { $target = 'root@169.254.199.99' }
    if ($target -notmatch '^(?:[a-zA-Z0-9_][a-zA-Z0-9_.-]*@)?[a-zA-Z0-9][a-zA-Z0-9_.-]*\z') {
        throw 'Nieprawidlowy adres SSH.'
    }
    $port = Read-Host 'Port SSH [22]'
    if ([string]::IsNullOrWhiteSpace($port)) { $port = '22' }
    if ($port -notmatch '^[0-9]{1,5}\z' -or [int]$port -lt 1 -or [int]$port -gt 65535) {
        throw 'Nieprawidlowy port SSH.'
    }

    Write-Host 'Potwierdz przed startem' -ForegroundColor Yellow
    Write-Host '  Auto stoi, glosnosc jest niska i wybrano zrodlo 00FC.'
    Write-Host '  W BMW wybierz 2.0 i pozostaw odtwarzanie bez wyciszenia. W CarPlay zapetl SpeakerCheck 5.1.'
    Write-Host '  Unikaj rozmow, Siri i nawigacji. Nie odlaczaj ENET podczas proby.'
    Write-Host 'Sluchaj osobno srodka i obu tylnych kanalow. Pierwsze 5 s to punkt odniesienia.'
    if ((Read-Host 'Wpisz TAK, aby rozpoczac') -ne 'TAK') {
        Write-Host 'Anulowano. Nie polaczono z NBT.'
        exit 2
    }

    $ssh = (Get-Command ssh.exe -CommandType Application).Source
    $desktop = [Environment]::GetFolderPath('Desktop')
    $path = Join-Path $desktop ("NBT-FC-Test-$(Get-Date -Format yyyyMMdd-HHmmss-fff).txt")
    $log = [IO.StreamWriter]::new($path, $false, [Text.UTF8Encoding]::new($false))
    $log.AutoFlush = $true
    $log.WriteLine("NBT 00FC mode=$mode start=$(Get-Date -Format o)")
    $log.WriteLine($remote)
    Write-Host "Raport na pulpicie: $path"
    Write-Host 'Logowanie SSH. Po zalogowaniu obserwuj komunikaty NBT.' -ForegroundColor Cyan
    $lines = 0
    # Windows PowerShell wraps native stderr in ErrorRecord. Keep streaming it
    # through the remote cleanup and record the actual process exit code.
    $ErrorActionPreference = 'Continue'
    try {
        & $ssh -T -p $port -o ConnectTimeout=8 -o ConnectionAttempts=1 -o HostKeyAlgorithms=+ssh-rsa -o MACs=+hmac-sha1 $target $remote 2>&1 | ForEach-Object {
            $line = [string]$_
            Write-Host $line
            $log.WriteLine($line)
            if ($_ -is [string] -and $line.Trim()) { $lines++ }
        }
        $rc = $LASTEXITCODE
    } finally { $ErrorActionPreference = 'Stop' }
    $log.WriteLine("SSH exit=$rc stdout_lines=$lines end=$(Get-Date -Format o)")
    if ($rc -ne 0 -or !$lines) {
        Write-Warning "Brak potwierdzenia pelnego przebiegu proby (SSH $rc). Sprawdz komunikaty i zachowaj raport."
    } else {
        Write-Host 'Polecenie zakonczone. O dzialaniu 5.1 rozstrzyga odsluch.' -ForegroundColor Cyan
        $exitCode = 0
    }
    if ($lines) {
        $track = Read-Host 'Plik wybrany w BMW przed CarPlay (2 = stereo, 5 = 5.1, Enter = nie wiem)'
        if ($track -notin '2','5') { $track = '?' }
        $log.WriteLine("BMW track = $track")
        Write-Host 'Odsluch opcjonalny. 5 = osobny srodek i oba tyly, 2 = stereo, 0 = cisza, Enter = brak oceny.'
        foreach ($stage in @('Przed', 'W trakcie', 'Po')) {
            do { $heard = Read-Host $stage } until ($heard -in '5','2','0','?','')
            if (!$heard) { $heard = '?' }
            $log.WriteLine("Odsluch $stage = $heard")
        }
    }
    Write-Host "Zachowaj raport: $path"
} catch {
    Write-Host ("BLAD: " + $_.Exception.Message) -ForegroundColor Red
    $exitCode = 1
} finally {
    if ($log) { $log.Dispose() }
}
exit $exitCode
