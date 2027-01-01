[CmdletBinding()]
param([switch]$CheckOnly)
$ErrorActionPreference = 'Stop'
$file = Join-Path $PSScriptRoot 'nbt_source_map'
$bytes = [IO.File]::ReadAllBytes($file)
$sha = [Security.Cryptography.SHA256]::Create()
try { $digest = [BitConverter]::ToString($sha.ComputeHash($bytes)).Replace('-','') }
finally { $sha.Dispose() }
if ($digest -ne '@SHA256@') { throw 'Bledna suma SHA256. Rozpakuj oryginalny ZIP ponownie.' }

# No user-supplied shell fragments. Only the nonce, byte count and build-time CRC vary.
$remote = @'
PATH=/boot/bin:/bin:/usr/bin:/opt/sys/bin:$PATH; export PATH;
umask 077; d=/fs/ram3/nbt-map-NONCE; mkdir $d || exit 11;
trap 'rm -f $d/map; rmdir $d' 0;
cat >$d/map || exit 12;
if command -v cksum >/dev/null 2>&1; then
set -- $(cksum $d/map); test x$1 = x@CKSUM@ && test x$2 = xLENGTH || exit 13;
else
set -- $(ls -ln $d/map); test x$5 = xLENGTH || exit 13;
fi;
chmod 700 $d/map || exit 14;
LD_LIBRARY_PATH=/opt/sys/lib:/lib:/usr/lib $d/map --read; exit $?
'@
$remote = $remote.Replace('NONCE',[guid]::NewGuid().ToString('N')).Replace('LENGTH',[string]$bytes.Length) -replace '[\r\n]+',' '
$ssh = Join-Path $env:SystemRoot 'System32\OpenSSH\ssh.exe'
if (!(Test-Path -LiteralPath $ssh)) { throw 'Brak klienta Windows OpenSSH.' }
if ($CheckOnly) { Write-Output "OK offline SHA256 $digest"; return }

$folder = Join-Path $env:USERPROFILE 'NBT-Logi'
New-Item -ItemType Directory -Force -Path $folder | Out-Null
$report = Join-Path $folder ("NBT-MAP-$(Get-Date -Format yyyyMMdd-HHmmss-fff).txt")
Write-Host "Odczyt F3 i 00FC przez ENET. Raport $report"
$p = New-Object Diagnostics.Process
$p.StartInfo.FileName = $ssh
$p.StartInfo.Arguments = '-T -o ConnectTimeout=8 -o ConnectionAttempts=1 -o ClearAllForwardings=yes root@169.254.199.99 "' + $remote + '"'
$p.StartInfo.UseShellExecute = $false
$p.StartInfo.RedirectStandardInput = $true
$p.StartInfo.RedirectStandardOutput = $true
try {
    if (!$p.Start()) { throw 'Nie udalo sie uruchomic SSH.' }
    $output = $p.StandardOutput.ReadToEndAsync()
    $pipe = $p.StandardInput.BaseStream
    try { $pipe.Write($bytes,0,$bytes.Length) }
    finally { $pipe.Close() }
    if (!$p.WaitForExit(30000)) { $p.Kill(); throw 'Przekroczono czas odczytu SSH.' }
    $rc = $p.ExitCode
    $rows = @($output.Result -split '\r?\n' | Where-Object { $_ -match '^MAP (00F3|00FC) ESource=0x(88|6C) [a-zA-Z0-9=_ /-]{1,96}$' })
    $lines = @("NBT source map v1 SHA256=$digest SSH_RC=$rc") + $rows
    $lines | Set-Content -LiteralPath $report -Encoding UTF8
    $lines | Write-Host
    if ($rc -ne 0 -or $rows.Count -ne 2) { throw 'Brak pelnej odpowiedzi. Zachowaj raport. Nie zmieniaj zrodla.' }
}
finally { $p.Dispose() }
