# Windows PowerShell 5.1. Only constant commands go to the non-PTY SSH shell.
$ErrorActionPreference = 'Stop'
$wire = [Text.Encoding]::GetEncoding(28591) # transport is binary, including 0x00 and 0x0c
$readLayout = 'dd if=/dev/sysregs/AUDIO_CHANNEL_0 bs=2 count=1 2>/dev/null'
$readAudio = @'
r=/fs/ram3/nbt-aa-native; p=/var/opt/hmi/data/rw/NbtAndroidAutoRT
echo NBT_SOURCE; cat "$p/audio-source" 2>/dev/null; echo
for f in $(ls -t "$r"/carplay-*.log "$p"/logs/carplay-*.log 2>/dev/null); do
  echo NBT_CP "$f"
  grep -e 'CP103.*pcm index=' -e 'CP103.*end packets=' "$f" 2>/dev/null | tail -4
  break
done
echo NBT_SLOG
sloginfo
'@
function Invoke-NbtRead([string]$Command, [int]$Seconds=15) {
    $mark = 'NBT_' + [guid]::NewGuid().ToString('N')
    $cmd = "echo $mark; " + $Command.Replace("`r","") + '; echo ' + $mark + '_RC_$?'
    $request = [Text.Encoding]::ASCII.GetBytes($cmd + "`n")
    $ssh.StandardInput.BaseStream.Write($request,0,$request.Length)
    $ssh.StandardInput.BaseStream.Flush()
    $buf = New-Object byte[] 16384
    $data = New-Object Text.StringBuilder
    $timer = [Diagnostics.Stopwatch]::StartNew()
    $stream = $ssh.StandardOutput.BaseStream
    do {
        $wait = [int]($Seconds * 1000 - $timer.ElapsedMilliseconds)
        if ($wait -le 0) { throw 'Timeout SSH.' }
        $pending = $stream.ReadAsync($buf,0,$buf.Length)
        if (!$pending.Wait($wait)) { throw 'Timeout SSH. Sprawdz ENET i logowanie.' }
        if (!$pending.Result) { throw 'SSH zakonczyl polaczenie.' }
        [void]$data.Append($wire.GetString($buf,0,$pending.Result))
        if ($data.Length -gt 8388608) { throw 'Zbyt duza odpowiedz SSH.' }
        $start = [Math]::Max(0,$data.Length - 80)
    } until ($data.ToString($start,$data.Length-$start) -match ($mark + '_RC_(\d+)\n$'))
    $rc = [int]$Matches[1]
    $raw = $data.ToString()
    $i = $raw.IndexOf($mark + "`n",[StringComparison]::Ordinal)
    if ($i -lt 0) { throw 'Nieprawidlowa ramka SSH.' }
    $i += $mark.Length + 1
    [pscustomobject]@{ RC=$rc; Body=$raw.Substring($i,$raw.LastIndexOf($mark,[StringComparison]::Ordinal)-$i) }
}

function Format-NbtLayout($Reply) {
    $bytes = $wire.GetBytes($Reply.Body)
    $hex = [BitConverter]::ToString($bytes)
    if ($Reply.RC -ne 0 -or $bytes.Length -ne 2) { return "UNKNOWN(rc=$($Reply.RC),bytes=$hex)" }
    return ('0x{0:X4} [{1}]' -f [BitConverter]::ToUInt16($bytes,0),$hex)
}

function Write-Record([string]$Line) {
    Add-Content -LiteralPath $report -Value $Line -Encoding UTF8
}

function Read-Layout([string]$Phase) {
    $stamp = Get-Date -Format 'HH:mm:ss.fff'
    $value = Format-NbtLayout (Invoke-NbtRead $readLayout 6)
    Write-Record "$stamp $Phase AUDIO_CHANNEL_0=$value"
    return $value
}

function Select-AudioEvents([string]$Body) {
    # Never save the full system log. Keep known numeric/event fields only.
    $pattern = '(?:nbt_carplay|io-nme): (?:A2I_Client_Open: DV-Info: numCh:\d+\s+FrSize:\d+|A2I_msgreceive_thread: End of Re\w+ Thread \(input_multich_0\)|print_parameter: (?:pDevIdentifier: input_multich_0|uNumberOfPackages:\s*\d+[^)]*\)\s+uSizeOfPackage:\s*\d+))' +
        '|shmobj_RequestMemory: Id:\d+\s+rs:\d+\s+sctl:\d+' +
        '|a2i_server_setFormatDevctl: InstId:\d+\s+MemId:\d+\s+ShmR:\d+\s+ShmW:\d+' +
        '|[+-]+a2i_server_RemoveMemory\(\) currentActiveMemID:\d+\s+toDeleteMemID:\d+ numShmem=\d+' +
        '|a2i_server_getdata: Act_TRF:0x[\da-f]+\s+NewTRF:0x[\da-f]+\s+\(SR:\d+/0x[\da-f]+\) \(CC:0x[\da-f]+\) upField:0x[\da-f]+' +
        '|ARC_streamParamsChanged\(\) failed|Write multichannel layout register value failed'
    foreach ($line in ($Body -split '\n')) {
        if ($line -match ('(\d{2}:\d{2}:\d{2})\s+\d+\s+\d+\s+\d+\s+('+$pattern+')')) {
            $Matches[1] + ' ' + $Matches[2]
        }
    }
}

function Save-Snapshot([string]$Phase) {
    $reply = Invoke-NbtRead $readAudio 25
    $sections = $reply.Body -split "NBT_SLOG`n",2
    if ($sections.Count -ne 2) { throw 'Brak znacznika slog.' }
    Write-Record "=== $Phase $(Get-Date -Format s) slogRC=$($reply.RC) ==="
    if ($sections[0] -match 'NBT_SOURCE\n([a-fA-F0-9]{2,4})\s') {
        Write-Record "Package source=$($Matches[1])"
        if ($Matches[1] -ne '00FC') { Write-Warning 'Sprawdz ustawienie zrodla 00FC.' }
    } else { Write-Record 'Package source=unknown' }
    $cp = @()
    foreach ($line in ($sections[0] -split '\n')) {
        if ($line -match 'carplay-\d+\.log|\[CP103\] (?:pcm index=\d+ codec=(?:APAC|AAC) channels=\d+ rate=\d+ apac6=\d+ apac8=\d+ aac=\d+ active=0x[\da-f]+|end packets=\d+ decoded=\d+)') {
            $cp += $Matches[0]
        }
    }
    $cpKey = $cp -join '|'
    if (!$cpKey -or $cpKey -eq $script:prevCP) { Write-Record 'CP tail missing or unchanged (not evidence of current codec)' }
    else { foreach ($entry in $cp) { Write-Record "CP tail: $entry" } }
    $script:prevCP = $cpKey
    $events = @(Select-AudioEvents $sections[1])
    if ($reply.RC -ne 0) { Write-Warning 'sloginfo niedostepne. Zachowuje pomiary rejestru.'; return }
    # Cumulative snapshots. Do not assign stale events to a new phase after rollover.
    $prev = $script:prevEvents
    $script:prevEvents = $events
    if ($Phase -eq 'BASE') { Write-Record "Baseline events=$($events.Count)"; return }
    $skip = 0
    for ($n=[Math]::Min($prev.Count,$events.Count); $n -gt 0; $n--) {
        if ($prev[-$n] -ne $events[0]) { continue }
        if (($prev[(-$n)..(-1)] -join '|') -ceq ($events[0..($n-1)] -join '|')) { $skip=$n; break }
    }
    if ($skip -lt 2) { Write-Record 'Weak/no overlap. Context only, events may predate this phase.'; $skip=0 }
    Write-Record "Slog overlap=$skip count=$($events.Count)"
    for ($j=$skip; $j -lt $events.Count; $j++) { Write-Record $events[$j] }
}

function Measure-Phase([string]$Phase) {
    $values = @()
    for ($i=0; $i -lt 3; $i++) {
        if ($i) { Start-Sleep -Milliseconds 800 }
        $values += Read-Layout $Phase
    }
    $unique = @($values | Select-Object -Unique)
    $result = $unique -join ' / '
    Write-Host "$Phase   $result" -ForegroundColor Cyan
    Save-Snapshot $Phase
    return $result
}

function Start-LayoutTest {
    Write-Host 'NBT 00FC / Music Collection. Auto na postoju, ENET, mala glosnosc. Bez instalacji i zapisu do NBT.'
    Write-Host 'Przygotuj pliki stereo i 5.1 w BMW oraz ten sam test kanalow SpeakerCheck na iPhonie.'
    $target = Read-Host 'SSH [root@169.254.199.99]'
    if (!$target) { $target = 'root@169.254.199.99' }
    if ($target -notmatch '^(?:[a-zA-Z0-9_][a-zA-Z0-9_.-]*@)?[a-zA-Z0-9][a-zA-Z0-9_.-]*$') { throw 'Nieprawidlowy adres.' }
    $port = Read-Host 'Port [22]'
    if (!$port) { $port = '22' }
    if ($port -notmatch '^\d{1,5}$' -or [int]$port -lt 1 -or [int]$port -gt 65535) { throw 'Nieprawidlowy port.' }
    $report = Join-Path ([Environment]::GetFolderPath('Desktop')) ("NBT-Layout-$(Get-Date -Format yyyyMMdd-HHmmss-fff).txt")
    Write-Record 'NBT layout v1. Laptop local time for samples. NBT clock for slog. CP tail may be from an earlier session.'
    Write-Host "Raport: $report"
    $ssh = New-Object Diagnostics.Process
    $ssh.StartInfo.FileName = (Get-Command ssh.exe -CommandType Application).Source
    $ssh.StartInfo.Arguments = "-T -p $port -o ConnectTimeout=8 -o ConnectionAttempts=1 -o HostKeyAlgorithms=+ssh-rsa -o MACs=+hmac-sha1 $target /bin/sh -s"
    $ssh.StartInfo.UseShellExecute = $false
    $ssh.StartInfo.RedirectStandardOutput = $true
    $ssh.StartInfo.RedirectStandardInput = $true
    $started = $false
    $script:prevEvents = @()
    $script:prevCP = ''
    try {
        $started = $ssh.Start()
        if (!$started) { throw 'SSH nie wystartowalo.' }
        $init = Invoke-NbtRead 'PATH=/boot/bin:/bin:/usr/bin:/opt/sys/bin:$PATH; export PATH; ls -l /dev/sysregs/AUDIO_CHANNEL_0 2>/dev/null' 90
        Write-Record "ls AUDIO_CHANNEL_0 rc=$($init.RC)"
        $probe = Read-Layout 'PROBE'
        if ($probe -like 'UNKNOWN(rc=127,*') {
            $readLayout = 'head -c 2 /dev/sysregs/AUDIO_CHANNEL_0 2>/dev/null'
            $probe = Read-Layout 'PROBE-HEAD'
        }
        if ($probe -like 'UNKNOWN*') {
            throw "Nie udalo sie odczytac 2 bajtow AUDIO_CHANNEL_0 ($probe). Przekaz raport, bez powtarzania testu."
        }
        Save-Snapshot 'BASE'
        foreach ($pair in @('A-2.0','B-5.1','A2-2.0')) {
            $track = $pair.Split('-')[1]
            Write-Host "`n$pair   Rozlacz CarPlay. W BMW wlacz plik $track z Kolekcji muzyki." -ForegroundColor Yellow
            Read-Host 'Gdy utwor gra od kilku sekund, nacisnij Enter' | Out-Null
            $native = Measure-Phase "$pair-BMW"
            Write-Host 'Teraz polacz CarPlay, uruchom SpeakerCheck 5.1. Sprawdz center i oba tylne kanaly.' -ForegroundColor Yellow
            Write-Host 'Gdy test gra, nacisnij Enter. Nie przerywaj odtwarzania podczas pomiaru.'
            $clock = [Diagnostics.Stopwatch]::StartNew()
            while ($clock.Elapsed.TotalSeconds -lt 60 -and ![Console]::IsInputRedirected -and ![Console]::KeyAvailable) {
                [void](Read-Layout "$pair-SWITCH")
                Start-Sleep -Milliseconds 950
            }
            Read-Host 'Enter podczas testu CarPlay' | Out-Null
            $cp = Measure-Phase "$pair-CP"
            do { $heard = Read-Host 'Wynik: 5 = osobny center i oba tyly, 2 = tylko stereo, 0 = cisza, ? = niepewne' }
            until ($heard -in '5','2','0','?')
            Write-Record "RESULT $pair BMW=$native CP=$cp heard=$heard"
        }
        Write-Host "`nWyniki (5 = separacja, 2 = stereo):" -ForegroundColor Green
        Get-Content -LiteralPath $report | Where-Object { $_ -like 'RESULT *' } | Write-Host
        Write-Host "Gotowe. Przekaz ten TXT: $report"
    } finally {
        if ($started -and !$ssh.HasExited) {
            $ssh.StandardInput.Close()
            if (!$ssh.WaitForExit(2000)) { $ssh.Kill() }
        }
        $ssh.Dispose()
    }
}
if ($MyInvocation.InvocationName -ne '.') {
    try { Start-LayoutTest } catch { Write-Host ("BLAD: " + $_.Exception.Message) -ForegroundColor Red; exit 1 }
}
