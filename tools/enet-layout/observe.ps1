# Windows PowerShell 5.1. Passive sampling only, including during mute and source changes.
. "$PSScriptRoot\layout.ps1"
$routeQuery = @'
cd /fs/ram3 && {
echo SRC; cat nbt-aa-source 2>/dev/null; echo
echo CFG; cat nbt-aa-auxsource 2>/dev/null; echo
for f in nbt-aa-fc-playing nbt-aa-out-open nbt-aa-phonecall nbt-aa-call nbt-cp-siri-mic-want nbt-cp-tel-want; do
  if test -f "$f"; then echo "$f"; fi
done
echo END
}
'@
$knobQuery = 'grep -F "[Source] table:" /fs/ram3/nbt-aa-native/knob.log 2>/dev/null | tail -15'
$liveQuery = 'dd if=/dev/shmem/nbt-cp-fc141 bs=60 count=1 2>/dev/null'
function Get-RouteText([string]$body) {
    $src = '?'; $cfg = '?'
    if ($body -match 'SRC\n([0-9a-f]{2,4}|none)\s') { $src = $Matches[1] }
    if ($body -match 'CFG\n([0-9a-f]{2,4})\s') { $cfg = $Matches[1] }
    $flags = @($body -split '\n' | Where-Object { $_ -match '^nbt-(aa-(fc-playing|out-open|phonecall|call)|cp-(siri-mic|tel)-want)$' })
    "src=$src cfg=$cfg flags=$($flags -join ',')"
}
function Get-FcState($raw) {
    $b=$wire.GetBytes($raw.Body)
    if ($raw.RC -ne 0 -or $b.Length -ne 60) { $script:lastFc=$null; return 'fc141=?' }
    $a=@(0..14 | ForEach-Object {[BitConverter]::ToUInt32($b,4*$_)})
    # A cached format is not proof of ongoing playback. Check progression across samples.
    $progress = ($null -ne $script:lastFc -and $a[0] -gt 1 -and $a[0] -eq $script:lastFc[0] -and
        $a[1] -eq $script:lastFc[1] -and $a[3] -gt $script:lastFc[3] -and $a[4] -gt $script:lastFc[4])
    $script:lastFc=$a
    "pid=$($a[0]) gen=$($a[1]) fmt=$($a[2]) ms=$($a[3]) blocks=$($a[4]) progressing=$progress trial=$($a[5]) A2I=$($a[13])/$($a[14])"
}
function Save-ObservedAudio([string]$phase) {
    Save-Snapshot $phase
    if ($phase -eq 'BASE') {
        Write-Record 'Prior router context only, may predate this test'
        $script:prevEvents | Select-Object -Last 40 | ForEach-Object { Write-Record $_ }
    }
    Write-Record "$phase knob table history (may predate sample)"
    foreach ($line in ((Invoke-NbtRead $knobQuery).Body -split '\n')) {
        if ($line -match '(\d+(?:\.\d+)?\s+)?\[Source\] table:(?: [0-9a-f]{2})*\s*$') { Write-Record $Matches[0] }
    }
}
function Start-Observe {
    Write-Host 'NBT 0141 / ENET - tylko odczyt. Na postoju, mala glosnosc. Bez wyciszania BMW.' -ForegroundColor Cyan
    Write-Host 'Zostaw grajacy utwor 2.0 w Kolekcji muzyki. Jesli CarPlay juz gra, mozesz tez zebrac stan biezacy.'
    $target=Read-Host 'SSH [root@169.254.199.99]'
    if (!$target) { $target='root@169.254.199.99' }
    if ($target -notmatch '^(?:[a-zA-Z0-9_][a-zA-Z0-9_.-]*@)?[a-zA-Z0-9][a-zA-Z0-9_.-]*\z') { throw 'Nieprawidlowy adres.' }
    $port=Read-Host 'Port [22]'
    if (!$port) { $port='22' }
    if ($port -notmatch '^[0-9]{1,5}\z' -or [int]$port -lt 1 -or [int]$port -gt 65535) { throw 'Nieprawidlowy port.' }
    $report=Join-Path ([Environment]::GetFolderPath('Desktop')) ("NBT-Obserwacja-$(Get-Date -Format yyyyMMdd-HHmmss-fff).txt")
    Write-Host "Raport: $report"
    $ssh=New-Object Diagnostics.Process
    $ssh.StartInfo.FileName=(Get-Command ssh.exe -CommandType Application).Source
    $ssh.StartInfo.Arguments="-T -p $port -o ConnectTimeout=8 -o ConnectionAttempts=1 -o HostKeyAlgorithms=+ssh-rsa -o MACs=+hmac-sha1 $target /bin/sh -s"
    $ssh.StartInfo.UseShellExecute=$false
    $ssh.StartInfo.RedirectStandardInput=$true
    $ssh.StartInfo.RedirectStandardOutput=$true
    $script:lastFc=$null
    $script:prevCP=''
    $script:prevEvents=@()
    $started=$false
    try {
        $started=$ssh.Start()
        $null=Invoke-NbtRead 'PATH=/boot/bin:/bin:/usr/bin:/opt/sys/bin:$PATH; export PATH' 90
        Write-Record "NBT passive 0141 $(Get-Date -Format o)"
        $probe=Read-Layout 'BEFORE'
        if ($probe -like 'UNKNOWN(rc=127,*') {
            $readLayout='head -c 2 /dev/sysregs/AUDIO_CHANNEL_0 2>/dev/null'
            $liveQuery='head -c 60 /dev/shmem/nbt-cp-fc141 2>/dev/null'
        }
        Save-ObservedAudio 'BASE'
        Write-Host 'START. Teraz przejdz do CarPlay, wlacz SpeakerCheck 5.1. Nie wyciszaj BMW.' -ForegroundColor Yellow
        Write-Host 'Pomiar przez 60 s. Enter konczy wczesniej. Nie trzeba uruchamiac innego skryptu.'
        $clock=[Diagnostics.Stopwatch]::StartNew()
        $next=15
        $previous=''
        do {
            $stamp=Get-Date -Format 'HH:mm:ss.fff'
            $layout=Format-NbtLayout (Invoke-NbtRead $readLayout 6)
            $route=Get-RouteText (Invoke-NbtRead $routeQuery 6).Body
            $live=Get-FcState (Invoke-NbtRead $liveQuery 6)
            Write-Record "$stamp reg=$layout $route $live"
            if ($previous -ne "$layout $route") {
                Write-Host "$stamp  $layout  $route" -ForegroundColor Cyan
                $previous="$layout $route"
            }
            if ($clock.Elapsed.TotalSeconds -ge $next) {
                Save-ObservedAudio "AT-$next"
                $next+=15
            }
            if (![Console]::IsInputRedirected -and [Console]::KeyAvailable) {
                if ([Console]::ReadKey($true).Key -eq 'Enter') { break }
            }
            Start-Sleep -Milliseconds 480
        } while ($clock.Elapsed.TotalSeconds -lt 60)
        Save-ObservedAudio 'END'
    } finally {
        if ($started -and !$ssh.HasExited) {
            $ssh.StandardInput.Close()
            if (!$ssh.WaitForExit(2000)) { $ssh.Kill() }
        }
        $ssh.Dispose()
    }
    $track=Read-Host 'Plik BMW na poczatku (2 = stereo, 5 = 5.1, ? = nie wiem)'
    $heard=Read-Host 'CarPlay (2 = stereo, 5 = osobny srodek i tyly, 0 = cisza, ? = nie wiem)'
    if ($track -notin '2','5') { $track='?' }
    if ($heard -notin '2','5','0') { $heard='?' }
    Write-Record "RESULT BMW=$track heard=$heard"
    Write-Host "Gotowe. Przeslij $report" -ForegroundColor Green
}
if ($MyInvocation.InvocationName -ne '.') {
    try { Start-Observe } catch { Write-Host ("BLAD: " + $_.Exception.Message) -ForegroundColor Red; exit 1 }
}
