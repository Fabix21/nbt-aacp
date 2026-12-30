# Windows PowerShell 5.1. Binary stream over one SSH connection.
# Only read fixed audio program paths from the head unit. Save locally.
$ErrorActionPreference = 'Stop'
$wire = [Text.Encoding]::GetEncoding(28591)
function Read-F32Reply([string]$Command, [int]$Seconds=45) {
    $id='F32_'+[guid]::NewGuid().ToString('N')
    $cmd="echo $id; "+$Command+'; echo '+$id+'_RC_$?'
    $ssh.StandardInput.WriteLine($cmd)
    $ssh.StandardInput.Flush()
    $buf=New-Object byte[] 32768
    $s=New-Object Text.StringBuilder
    $stream=$ssh.StandardOutput.BaseStream
    $timer=[Diagnostics.Stopwatch]::StartNew()
    do {
        $ms=[int]($Seconds*1000-$timer.ElapsedMilliseconds)
        if ($ms -le 0) { throw 'Timeout ENET.' }
        $r=$stream.ReadAsync($buf,0,$buf.Length)
        if (!$r.Wait($ms)) { throw 'Timeout SSH. Sprawdz ENET i logowanie.' }
        if (!$r.Result) { throw 'Koniec sesji SSH.' }
        [void]$s.Append($wire.GetString($buf,0,$r.Result))
        if ($s.Length -gt 33554432) { throw 'Odpowiedz przekroczyla 32 MiB.' }
        $offset=[Math]::Max(0,$s.Length-84)
    } until ($s.ToString($offset,$s.Length-$offset) -match ($id+'_RC_(\d+)\n$'))
    $status=[int]$Matches[1]
    $data=$s.ToString()
    $pos=$data.IndexOf($id+"`n",[StringComparison]::Ordinal)
    if ($pos -lt 0) { throw 'Nieprawidlowa odpowiedz SSH.' }
    $pos+=$id.Length+1
    [pscustomobject]@{Status=$status; Body=$data.Substring($pos,$data.LastIndexOf($id,[StringComparison]::Ordinal)-$pos)}
}
function Save-F32Program($item, [string]$dir) {
    foreach ($path in $item.Paths) {
        # Paths are constants supplied by the script. Never use a remote filename on the PC.
        if ($path -notmatch '^/[A-Za-z0-9_/-]+$') { throw 'Bledna sciezka.' }
        $probe=Read-F32Reply ('if test -f '+$path+' && test -r '+$path+'; then wc -c < '+$path+' 2>/dev/null || cksum '+$path+'; else false; fi') 12
        if ($probe.Status -ne 0) { continue }
        $n=0
        if ($probe.Body -match '^\s*(\d+)\s*$') { $n=[long]$Matches[1] }
        elseif ($probe.Body -match '^\s*\d+\s+(\d+)\s') { $n=[long]$Matches[1] }
        if ($n -lt 52 -or $n -gt 32000000) { Write-Warning "Brak pewnego rozmiaru $path"; continue }
        $resp=Read-F32Reply ('cat '+$path) 90
        $data=$wire.GetBytes($resp.Body)
        if ($resp.Status -ne 0 -or $data.Length -ne $n) { Write-Warning "Niepelny plik $path"; continue }
        if ([BitConverter]::ToString($data,0,6) -ne '7F-45-4C-46-01-01' -or
            [BitConverter]::ToUInt16($data,18) -ne $item.Machine) {
            Write-Warning "Nieoczekiwany format lub procesor $path"
            continue
        }
        $file=Join-Path $dir $item.Name
        [IO.File]::WriteAllBytes($file,$data)
        $sha=(Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash.ToLowerInvariant()
        Add-Content -LiteralPath (Join-Path $dir 'SHA256SUMS.txt') -Encoding Ascii -Value "$sha  $($item.Name)"
        Add-Content -LiteralPath (Join-Path $dir 'report.txt') -Encoding Ascii -Value "OK $($item.Name) bytes=$n source=$path"
        Write-Host "OK $($item.Name) ($n B)" -ForegroundColor Green
        return $true
    }
    Add-Content -LiteralPath (Join-Path $dir 'report.txt') -Encoding Ascii -Value "UNAVAILABLE $($item.Name) checked=$($item.Paths -join ',')"
    Write-Warning "Brak dostepnej kopii $($item.Name). Zachowuje pozostale pliki."
    return $false
}
function Get-F32Programs([string]$dir) {
    $result=0
    $null=Read-F32Reply 'PATH=/boot/bin:/bin:/usr/bin:/opt/sys/bin:$PATH; export PATH' 100
    foreach ($item in @(
        @{Name='dev-ioamp-router-intel'; Machine=3; Paths=@('/opt/sys/bin/dev-ioamp-router','/opt/mm/bin/dev-ioamp-router')},
        @{Name='NBTMediaMainApp'; Machine=3; Paths=@('/opt/mm/bin/zipped/NBTMediaMainApp','/opt/mm/bin/NBTMediaMainApp')}
    )) {
        Write-Host "Pobieranie $($item.Name) z hu-intel"
        if (Save-F32Program $item $dir) { $result++ }
    }
    # ARM watchdog log from this F32 puts both programs in opt/mm/bin.
    # Only use a filesystem export already available on the head unit.
    Write-Host 'Sprawdzam, czy NBT udostepnia pliki z ARM przez Qnet.'
    $nodes=@()
    foreach ($node in @('/net/hu-jacinto','/net/hu_jacinto','/net/jacinto')) {
        $mount=Read-F32Reply ('test -d '+$node+'/opt/mm/bin || test -d '+$node+'/bin') 12
        if ($mount.Status -eq 0) { $nodes+=$node; break }
    }
    Add-Content -LiteralPath (Join-Path $dir 'report.txt') -Encoding Ascii -Value "ARM exports visible=$($nodes.Count)"
    if (!$nodes.Count) { Write-Warning 'Nie widac systemu plikow ARM przez Qnet.' }
    $armPaths=@(foreach ($node in $nodes) {
        "$node/opt/mm/bin/AudioProcess"; "$node/opt/mm/bin/zipped/AudioProcess"
        "$node/bin/AudioProcess"; "$node/opt/sys/bin/AudioProcess"
    })
    $routerPaths=@(foreach ($node in $nodes) {
        "$node/opt/mm/bin/dev-ioamp-router"; "$node/opt/sys/bin/dev-ioamp-router"
    })
    foreach ($item in @(
        @{Name='AudioProcess'; Machine=40; Paths=$armPaths},
        @{Name='dev-ioamp-router-arm'; Machine=40; Paths=$routerPaths}
    )) {
        Write-Host "Pobieranie $($item.Name) z ARM"
        if (Save-F32Program $item $dir) { $result++ }
    }
    return $result
}
function Start-F32Copy {
    Write-Host 'NBT F32 / ENET - tylko odczyt. Na postoju wlacz iDrive. Muzyka i CarPlay nie sa wymagane.' -ForegroundColor Cyan
    $target=Read-Host 'Adres SSH [root@169.254.199.99]'
    if (!$target) { $target='root@169.254.199.99' }
    if ($target -notmatch '^(?:[a-zA-Z0-9_][a-zA-Z0-9_.-]*@)?[a-zA-Z0-9][a-zA-Z0-9_.-]*\z') { throw 'Niepoprawny adres.' }
    $port=Read-Host 'Port SSH [22]'
    if (!$port) { $port='22' }
    if ($port -notmatch '^[0-9]{1,5}\z' -or [int]$port -lt 1 -or [int]$port -gt 65535) { throw 'Niepoprawny port.' }
    $ssh=New-Object Diagnostics.Process
    $ssh.StartInfo.FileName=(Get-Command ssh.exe -CommandType Application).Source
    $ssh.StartInfo.Arguments="-T -p $port -o ConnectTimeout=8 -o ConnectionAttempts=1 -o HostKeyAlgorithms=+ssh-rsa -o MACs=+hmac-sha1 $target /bin/sh -s"
    $ssh.StartInfo.UseShellExecute=$false
    $ssh.StartInfo.RedirectStandardInput=$true
    $ssh.StartInfo.RedirectStandardOutput=$true
    $base=Join-Path $env:USERPROFILE 'NBT-Logi'
    $dir=Join-Path $base ("F32-audio-$(Get-Date -Format yyyyMMdd-HHmmss-fff)")
    New-Item -ItemType Directory -Path $dir -Force | Out-Null
    $report=Join-Path $dir 'report.txt'
    Set-Content -LiteralPath $report -Encoding Ascii -Value "F32 audio $(Get-Date -Format o)"
    $started=$false
    $n=0
    try {
        Write-Host 'Podaj haslo tylko w lokalnym monicie SSH.'
        $started=$ssh.Start()
        $ssh.StandardInput.NewLine="`n"
        $n=Get-F32Programs $dir
    } catch {
        Write-Warning $_.Exception.Message
        Add-Content -LiteralPath $report -Encoding Ascii -Value 'SSH or transfer interrupted. See console.'
    } finally {
        if ($started -and !$ssh.HasExited) {
            $ssh.StandardInput.Close()
            if (!$ssh.WaitForExit(2000)) { $ssh.Kill() }
        }
        $ssh.Dispose()
    }
    $zip=$dir+'.zip'
    Compress-Archive -LiteralPath $dir -DestinationPath $zip
    if ($n -eq 4) { Write-Host 'Pobrano wszystkie 4 pliki.' -ForegroundColor Green }
    else { Write-Warning 'Zapis czesciowy. W ZIP jest raport i wszystkie poprawnie pobrane pliki.' }
    Write-Host "Przekaz prywatnie ZIP: $zip" -ForegroundColor Cyan
    return $n
}
if ($MyInvocation.InvocationName -ne '.') {
    try { if ((Start-F32Copy) -ne 4) { exit 2 } }
    catch { Write-Host ("Blad: " + $_.Exception.Message) -ForegroundColor Red; exit 1 }
}
