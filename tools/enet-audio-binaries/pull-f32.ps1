# Windows PowerShell 5.1. Binary stream over one SSH connection.
# Only read fixed audio program paths from the head unit. Save locally.
param([switch]$Resume, [switch]$ArmOnly, [switch]$ArmVersion)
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
function Test-F32Program([byte[]]$data, [int]$machine) {
    if ($data.Length -lt 52 -or [BitConverter]::ToString($data,0,6) -ne '7F-45-4C-46-01-01' -or
        [BitConverter]::ToUInt16($data,18) -ne $machine) { return $false }
    # ELF32 little endian: both tables and every loadable file range must fit.
    $ph=[long][BitConverter]::ToUInt32($data,28)
    $sh=[long][BitConverter]::ToUInt32($data,32)
    $stride=[int][BitConverter]::ToUInt16($data,42)
    $count=[int][BitConverter]::ToUInt16($data,44)
    if ($ph -lt 52 -or $stride -lt 32 -or !$count -or $ph+$stride*$count -gt $data.Length) { return $false }
    if ($sh + [long][BitConverter]::ToUInt16($data,46)*[BitConverter]::ToUInt16($data,48) -gt $data.Length) { return $false }
    $loads=0
    for ($i=0; $i -lt $count; $i++) {
        $at=$ph+$i*$stride
        if ([BitConverter]::ToUInt32($data,$at) -ne 1) { continue }
        $loads++
        if ([long][BitConverter]::ToUInt32($data,$at+4)+[BitConverter]::ToUInt32($data,$at+16) -gt $data.Length) { return $false }
    }
    return ($loads -gt 0)
}
function Save-F32Program($item, [string]$dir) {
    $log=Join-Path $dir 'report.txt'
    $prefix=if ($item.OnArm) { 'on -f hu-jacinto ' } else { '' }
    foreach ($path in $item.Paths) {
        # Dynamic long names must have passed the tighter program-specific check below.
        if ($path -cnotmatch '^/(?:[A-Za-z0-9_-][A-Za-z0-9_.-]*/)*[A-Za-z0-9_-]+\z') { throw 'Bledna sciezka.' }
        $source=if ($item.OnArm) { 'hu-jacinto:'+$path } else { $path }
        # QNX ziploader entries may be readable even though test -f is false.
        # ls is diagnostic only. Its size may describe a compressed backing file.
        $meta=Read-F32Reply ($prefix+'ls -ld '+$path+' 2>&1') 12
        $line=($meta.Body.Trim() -replace '[^ -~]',' ')
        Add-Content -LiteralPath $log -Encoding Ascii -Value "STAT $source rc=$($meta.Status) $($line.Substring(0,[Math]::Min(240,$line.Length)))"
        $resp=Read-F32Reply ($prefix+'cat '+$path+' 2>&1') 90
        if ($resp.Status -ne 0) {
            $reason='unknown'
            if ($resp.Body.Length -lt 512 -and $resp.Body -match '^[\x20-\x7e\r\n\t]+$') {
                $reason=$resp.Body.Trim() -replace '[\r\n\t]+',' '
            }
            Add-Content -LiteralPath $log -Encoding Ascii -Value "READ $source rc=$($resp.Status) $reason"
            continue
        }
        $data=$wire.GetBytes($resp.Body)
        $n=$data.Length
        if (!(Test-F32Program $data $item.Machine)) {
            Add-Content -LiteralPath $log -Encoding Ascii -Value "INVALID_ELF $path bytes=$n expectedMachine=$($item.Machine)"
            continue
        }
        $probe=if ($item.OnArm) {
            # Shell redirection on hu-intel would open the Intel path instead.
            Read-F32Reply ($prefix+'cksum '+$path+' 2>/dev/null') 30
        } else {
            Read-F32Reply ('wc -c < '+$path+' 2>/dev/null || cksum '+$path+' 2>/dev/null') 30
        }
        $expected=0
        if ($probe.Status -eq 0 -and $probe.Body -match '^\s*(\d+)\s*$') { $expected=[long]$Matches[1] }
        elseif ($probe.Status -eq 0 -and $probe.Body -match '^\s*\d+\s+(\d+)\s') { $expected=[long]$Matches[1] }
        if (!$expected) {
            # With no usable byte count require two identical successful reads.
            $again=Read-F32Reply ($prefix+'cat '+$path+' 2>&1') 90
            if ($again.Status -ne 0 -or ![string]::Equals($resp.Body,$again.Body,[StringComparison]::Ordinal)) {
                Add-Content -LiteralPath $log -Encoding Ascii -Value "RECHECK_FAILED $path bytes=$n"
                continue
            }
        } elseif ($expected -ne $n) {
            Add-Content -LiteralPath $log -Encoding Ascii -Value "SIZE_MISMATCH $path bytes=$n expected=$expected"
            continue
        }
        $file=Join-Path $dir $item.Name
        [IO.File]::WriteAllBytes($file,$data)
        $sha=(Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash.ToLowerInvariant()
        Add-Content -LiteralPath (Join-Path $dir 'SHA256SUMS.txt') -Encoding Ascii -Value "$sha  $($item.Name)"
        Add-Content -LiteralPath (Join-Path $dir 'report.txt') -Encoding Ascii -Value "OK $($item.Name) bytes=$n source=$source"
        Write-Host "OK $($item.Name) ($n B)" -ForegroundColor Green
        return $true
    }
    if ($item.OnArm) {
        Add-Content -LiteralPath $log -Encoding Ascii -Value "RETRY via Qnet $($item.Name)"
        Write-Host "Sprawdzam druga sciezke dla $($item.Name)."
        return $false
    }
    Add-Content -LiteralPath (Join-Path $dir 'report.txt') -Encoding Ascii -Value "UNAVAILABLE $($item.Name) checked=$($item.Paths -join ',')"
    Write-Warning "Brak dostepnej kopii $($item.Name). Zachowuje pozostale pliki."
    return $false
}
function Get-F32ArmPaths([string]$name,[string]$log) {
    if ($name -cnotin 'AudioProcess','dev-ioamp-router') { throw 'Nieznany plik ARM.' }
    # Only request the executable name of these two programs, never arguments or environment.
    $pattern='^/(?:opt|fs|bin|usr|proc/boot|boot|ram)(?:/[A-Za-z0-9_-][A-Za-z0-9_.-]*)*/'+[regex]::Escape($name)+'\z'
    $found=@()
    foreach ($query in @('pidin -n hu-jacinto','on -f hu-jacinto pidin')) {
        $reply=Read-F32Reply ($query+' -p '+$name+" -F '%180n' 2>&1") 15
        foreach ($line in ($reply.Body -split '\n')) {
            $candidate='/'+$line.Trim().TrimStart('/')
            if ($candidate.Length -le 180 -and $candidate -cmatch $pattern) {
                $found+=$candidate
            }
        }
        Add-Content -LiteralPath $log -Encoding Ascii -Value "PROCESS $query $name rc=$($reply.Status) paths=$($found -join ',')"
        if ($found.Count) { break }
    }
    # Names seen in this F32's ARM watchdog dump.
    $found+='/opt/mm/bin/'+$name
    $found | Select-Object -Unique
}
function Get-F32ArmOnly([string]$dir) {
    $log=Join-Path $dir 'report.txt'
    $result=0
    foreach ($name in @('AudioProcess','dev-ioamp-router')) {
        Write-Host "Jacinto - sprawdzam sciezke $name" -ForegroundColor Cyan
        $paths=@(Get-F32ArmPaths $name $log)
        $file=if ($name -eq 'AudioProcess') { $name } else { 'dev-ioamp-router-arm' }
        $item=@{Name=$file; Machine=40; Paths=$paths; OnArm=$true}
        if (Save-F32Program $item $dir) { $result++; continue }
        # The F32's qnet_stats_arm log identifies the full name hu-jacinto.nbt.
        $mounted=@(foreach ($path in $paths) {
            if ($path -ne "/opt/mm/bin/$name") { '/net/hu-jacinto'+$path }
            '/net/hu-jacinto.nbt'+$path
        })
        if (Save-F32Program @{Name=$file; Machine=40; Paths=$mounted} $dir) { $result++ }
    }
    if ($result -lt 2) {
        # Restrict diagnostics to the two program paths and their directory links.
        foreach ($cmd in @('ls -ld /net/hu-jacinto/opt /net/hu-jacinto/opt/mm /net/hu-jacinto/opt/mm/bin',
                           'on -f hu-jacinto ls -ld /opt /opt/mm /opt/mm/bin')) {
            $resp=Read-F32Reply ($cmd+' 2>&1') 15
            $text=$resp.Body.Trim() -replace '[^ -~]',' '
            Add-Content -LiteralPath $log -Encoding Ascii -Value "DIR $cmd rc=$($resp.Status) $($text.Substring(0,[Math]::Min(512,$text.Length)))"
        }
    }
    return $result
}
function Get-F32ArmVersion([string]$dir) {
    $log=Join-Path $dir 'report.txt'
    $node='/net/hu-jacinto'
    $result=0
    Write-Host 'Odczyt oznaczen wersji BMW i rozmiarow programow audio.' -ForegroundColor Cyan
    # Keep only software labels. Never include full system logs or unrelated identifiers.
    foreach ($root in @('',$node)) {
        foreach ($suffix in @('/opt/sys/etc/nbt_version.txt','/fs/sda0/opt/sys/etc/nbt_version.txt','/etc/nbt_version.txt')) {
            $path=$root+$suffix
            $r=Read-F32Reply ('cat '+$path+' 2>/dev/null') 10
            $labels=@([regex]::Matches($r.Body,'(?i)\b(?:NBT[_-][A-Z]\d{4,6}[A-Z0-9]?|(?:swfl|btld)_[0-9a-f]{8}\.bin\.\d{3}_\d{3}_\d{3}|3D\d{4}(?:-\d{3}-\d{4}[A-Z])?)\b') |
                ForEach-Object {$_.Value} | Select-Object -Unique -First 12)
            Add-Content -LiteralPath $log -Encoding Ascii -Value "VERSION $path rc=$($r.Status) labels=$($labels -join ',')"
            if ($labels.Count) { break }
        }
    }
    $files=@('AudioProcess','dev-ioamp-router')
    foreach ($name in ($files + 'dev_signalpath_configurator')) {
        # pidin %c and %d are size summaries only. No process memory is read.
        $r=Read-F32Reply ("pidin -n hu-jacinto -p "+$name+" -F '%160n %c %d' 2>&1") 15
        $rows=@($r.Body -split '\n' | ForEach-Object { $_.Trim() -replace '\s+',' ' } |
            Where-Object { $_ -cmatch ('^/?(?:(?:opt/)?(?:mm|sys)/bin/)?'+[regex]::Escape($name)+' [0-9.,KkMmGgBb +?*-]{1,60}$') } |
            Select-Object -Unique -First 2)
        Add-Content -LiteralPath $log -Encoding Ascii -Value "SIZE $name rc=$($r.Status) code,data=$($rows -join ',')"
    }
    # The F32 watchdog shows the running paths but the two files are absent there.
    # Check only these two exact names in normal software directories on mounted filesystems.
    $dirs=@("$node/fs/*/opt/mm/bin","$node/fs/*/opt/mm/bin/zipped","$node/fs/*/opt/sys/bin",
            "$node/boot/opt/mm/bin","$node/proc/boot/opt/mm/bin","$node/opt/mm/bin")
    $list=Read-F32Reply ('ls -1 '+$node+'/opt/mm/bin 2>/dev/null') 12
    $seen=@($list.Body -split '\n' | Where-Object {
        $_ -cmatch '^(AudioProcess|dev-ioamp-router|dev_signalpath_configurator)(\.(?:bin|zip|gz|z))?$'
    })
    Add-Content -LiteralPath $log -Encoding Ascii -Value "AUDIO_DIR rc=$($list.Status) matches=$($seen -join ',')"
    foreach ($name in $files) {
        $patterns=@($dirs | ForEach-Object { $_+'/'+$name })
        $query='for p in '+($patterns -join ' ')+'; do if test -e "$p"; then echo "$p"; fi; done'
        $r=Read-F32Reply $query 20
        $pattern='^/net/hu-jacinto/(?:fs/[a-zA-Z0-9_-][a-zA-Z0-9_.-]*/|boot/|proc/boot/)?opt/(?:mm|sys)/bin/(?:zipped/)?'+[regex]::Escape($name)+'\z'
        $paths=@($r.Body -split '\n' | Where-Object { $_ -cmatch $pattern } | Select-Object -Unique -First 6)
        Add-Content -LiteralPath $log -Encoding Ascii -Value "CANDIDATES $name rc=$($r.Status) paths=$($paths -join ',')"
        if ($paths.Count) {
            $file=if ($name -eq 'AudioProcess') { $name } else { 'dev-ioamp-router-arm' }
            if (Save-F32Program @{Name=$file; Machine=40; Paths=$paths} $dir) { $result++ }
        }
    }
    Add-Content -LiteralPath $log -Encoding Ascii -Value "ARM_FILES=$result/2"
    return $result
}
function Get-F32Programs([string]$dir) {
    $result=0
    $null=Read-F32Reply 'PATH=/boot/bin:/bin:/usr/bin:/opt/sys/bin:$PATH; export PATH' 100
    if ($ArmVersion) { return (Get-F32ArmVersion $dir) }
    if ($ArmOnly) { return (Get-F32ArmOnly $dir) }
    if (!$Resume) {
        $item=@{Name='dev-ioamp-router-intel'; Machine=3; Paths=@('/opt/sys/bin/dev-ioamp-router','/opt/mm/bin/dev-ioamp-router')}
        Write-Host 'Pobieranie dev-ioamp-router z hu-intel'
        if (Save-F32Program $item $dir) { $result++ }
    } else {
        Add-Content -LiteralPath (Join-Path $dir 'report.txt') -Encoding Ascii -Value 'SKIP dev-ioamp-router-intel (resume)'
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
        "$node/bin/AudioProcess"; "$node/opt/sys/bin/AudioProcess"; "$node/proc/boot/AudioProcess"
    })
    $routerPaths=@(foreach ($node in $nodes) {
        "$node/opt/mm/bin/dev-ioamp-router"; "$node/opt/mm/bin/zipped/dev-ioamp-router"
        "$node/opt/sys/bin/dev-ioamp-router"; "$node/bin/dev-ioamp-router"; "$node/proc/boot/dev-ioamp-router"
    })
    foreach ($item in @(
        @{Name='AudioProcess'; Machine=40; Paths=$armPaths},
        @{Name='dev-ioamp-router-arm'; Machine=40; Paths=$routerPaths}
    )) {
        Write-Host "Pobieranie $($item.Name) z ARM"
        if (Save-F32Program $item $dir) { $result++ }
    }
    $item=@{Name='NBTMediaMainApp'; Machine=3; Paths=@('/opt/mm/bin/zipped/NBTMediaMainApp','/opt/mm/bin/NBTMediaMainApp')}
    Write-Host 'Pobieranie NBTMediaMainApp z hu-intel'
    if (Save-F32Program $item $dir) { $result++ }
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
    $tag=if ($ArmVersion) { 'F32-ARM-version-v5' } elseif ($ArmOnly) { 'F32-ARM-v4' } else { 'F32-audio' }
    $dir=Join-Path $base ("$tag-$(Get-Date -Format yyyyMMdd-HHmmss-fff)")
    New-Item -ItemType Directory -Path $dir -Force | Out-Null
    $report=Join-Path $dir 'report.txt'
    Set-Content -LiteralPath $report -Encoding Ascii -Value "F32 audio $tag $(Get-Date -Format o)"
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
    $total=if ($ArmVersion -or $ArmOnly) {2} elseif ($Resume) {3} else {4}
    if ($n -eq $total) { Write-Host "Pobrano wszystkie pliki ($n)." -ForegroundColor Green }
    elseif ($ArmVersion) { Write-Host "Kopie ARM: $n/2. Zachowaj raport o wersjach, nawet jesli nie znaleziono plikow." -ForegroundColor Yellow }
    else { Write-Warning 'Zapis czesciowy. W ZIP jest raport i wszystkie poprawnie pobrane pliki.' }
    Write-Host "Przekaz prywatnie ZIP: $zip" -ForegroundColor Cyan
    return ($n -eq $total)
}
if ($MyInvocation.InvocationName -ne '.') {
    try { if (!(Start-F32Copy)) { exit 2 } }
    catch { Write-Host ("Blad: " + $_.Exception.Message) -ForegroundColor Red; exit 1 }
}
