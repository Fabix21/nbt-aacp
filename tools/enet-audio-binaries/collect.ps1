$ErrorActionPreference = 'Stop'
try {
    Write-Host 'NBT ENET: pobranie dwoch plikow audio' -ForegroundColor Cyan
    Write-Host 'Podlacz ENET, wlacz iDrive i pozostaw auto na postoju.'
    Write-Host 'SSH moze poprosic o klucz i haslo. Wpisz je lokalnie; haslo moze byc potrzebne dwukrotnie.'
    $target = Read-Host 'Adres lub alias SSH [root@169.254.199.99]'
    if ([string]::IsNullOrWhiteSpace($target)) { $target = 'root@169.254.199.99' }
    if ($target -notmatch '^(?:[a-zA-Z0-9_][a-zA-Z0-9_.-]*@)?[a-zA-Z0-9][a-zA-Z0-9_.-]*$') { throw 'Nieprawidlowy adres SSH.' }
    $portText = Read-Host 'Port SSH [22]'
    if ([string]::IsNullOrWhiteSpace($portText)) { $portText = '22' }
    $port = 0
    if (-not [int]::TryParse($portText,[ref]$port) -or $port -lt 1 -or $port -gt 65535) { throw 'Nieprawidlowy port.' }
    $ssh = (Get-Command ssh.exe -CommandType Application -ErrorAction Stop).Source
    $base = Join-Path ([Environment]::GetFolderPath('Desktop')) 'NBT-Audio-Binaries'
    $dir = Join-Path $base (Get-Date -Format 'yyyyMMdd-HHmmss-fff')
    New-Item -ItemType Directory -Force -Path $dir | Out-Null
    $items = @(
        @{ Name='dev-ioamp-router'; Command='if [ -f /opt/sys/bin/dev-ioamp-router ]; then exec cat /opt/sys/bin/dev-ioamp-router; elif [ -f /opt/mm/bin/dev-ioamp-router ]; then exec cat /opt/mm/bin/dev-ioamp-router; else echo router-not-found >&2; exit 44; fi' },
        @{ Name='liba2i_client.so'; Command='if [ -f /opt/sys/lib/liba2i_client.so ]; then exec cat /opt/sys/lib/liba2i_client.so; elif [ -f /opt/mm/lib/liba2i_client.so ]; then exec cat /opt/mm/lib/liba2i_client.so; else echo a2i-library-not-found >&2; exit 44; fi' }
    )
    foreach ($item in $items) {
        Write-Host ('Pobieranie: ' + $item.Name) -ForegroundColor Yellow
        $file = Join-Path $dir $item.Name
        $process = New-Object System.Diagnostics.Process
        $process.StartInfo.FileName = $ssh
        $process.StartInfo.Arguments = '-T -p ' + $port + ' -o ConnectTimeout=8 -o ConnectionAttempts=1 -o HostKeyAlgorithms=+ssh-rsa -o MACs=+hmac-sha1 ' + $target + ' "' + $item.Command + '"'
        $process.StartInfo.UseShellExecute = $false
        $process.StartInfo.RedirectStandardOutput = $true
        $out = [System.IO.File]::Open($file,[System.IO.FileMode]::CreateNew,[System.IO.FileAccess]::Write)
        try {
            if (-not $process.Start()) { throw 'Nie udalo sie uruchomic SSH.' }
            $process.StandardOutput.BaseStream.CopyTo($out)
            $out.Flush()
            $process.WaitForExit()
            if ($process.ExitCode -ne 0) { throw ('SSH zakonczyl sie bledem ' + $process.ExitCode + ' dla ' + $item.Name) }
        } finally { $out.Dispose(); $process.Dispose() }
        $data = [System.IO.File]::ReadAllBytes($file)
        if ($data.Length -lt 64 -or $data[0] -ne 0x7f -or $data[1] -ne 0x45 -or $data[2] -ne 0x4c -or $data[3] -ne 0x46) { throw ('Niepoprawny plik ELF: ' + $item.Name) }
        Write-Host ('OK: ' + $item.Name + ', ' + $data.Length + ' bajtow') -ForegroundColor Green
    }
    $hashes = foreach ($item in $items) { $h=Get-FileHash -LiteralPath (Join-Path $dir $item.Name) -Algorithm SHA256; $h.Hash.ToLowerInvariant() + '  ' + $item.Name }
    $hashes | Set-Content -LiteralPath (Join-Path $dir 'SHA256SUMS.txt') -Encoding ascii
    $zip = $dir + '.zip'
    Compress-Archive -LiteralPath (Join-Path $dir 'dev-ioamp-router'),(Join-Path $dir 'liba2i_client.so'),(Join-Path $dir 'SHA256SUMS.txt') -DestinationPath $zip
    Write-Host ('Gotowe: ' + $zip) -ForegroundColor Cyan
    Write-Host 'Pliki BMW sa prywatne: wgraj ZIP na nasza strone lub przekaz mi go lokalnie. Nie publikuj go publicznie.'
} catch {
    Write-Host ('BLAD: ' + $_.Exception.Message) -ForegroundColor Red
    Write-Host 'Nie powstal kompletny ZIP. Sprawdz ENET, SSH i komunikat powyzej.'
}
