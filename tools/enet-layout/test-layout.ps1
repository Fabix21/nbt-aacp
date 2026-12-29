# Local tests only. Use Git Bash as a stand-in for the SSH /bin/sh stream.
param([string]$Bash = 'C:\Program Files\Git\bin\bash.exe')
. "$PSScriptRoot\layout.ps1"
function Assert-Layout($condition,[string]$why) { if (!$condition) { throw $why } }
$report = [IO.Path]::GetTempFileName()
$ssh = New-Object Diagnostics.Process
$ssh.StartInfo.FileName = $Bash
$ssh.StartInfo.Arguments = '--noprofile --norc -s'
$ssh.StartInfo.UseShellExecute = $false
$ssh.StartInfo.RedirectStandardInput = $true
$ssh.StartInfo.RedirectStandardOutput = $true
$started = $false
try {
    $started = $ssh.Start()
    $mock = @'
dd() { case "$*" in "if=/dev/sysregs/AUDIO_CHANNEL_0 bs=2 count=1") printf '\014\000';; *) return 3;; esac; }
cat() { echo 00FC; }
ls() { echo /mock/carplay-4.log; }
grep() { echo '[CP103] pcm index=65 codec=APAC channels=6 rate=48000 apac6=42 apac8=0 aac=1 active=0x40'; }
sloginfo() {
 echo 'Jan 01 00:01:00    2 20003   490 nbt_carplay: A2I_Client_Open: DV-Info: numCh:8  FrSize:256  V:0x2000000'
 echo 'Jan 01 00:01:00    2 20002   480 shmobj_RequestMemory: Id:20   rs:45056   sctl:45056'
 echo 'Jan 01 00:01:00    2 20002   480 a2i_server_setFormatDevctl: InstId:4  MemId:20  ShmR:2  ShmW:0  (FtoSet:0)'
 echo 'Jan 01 00:01:00    2 20002   480 private-track-name'
 if [ "$extra" = yes ]; then
  echo 'Jan 01 00:01:00    2 20002   480 a2i_server_getdata: Act_TRF:0x0  NewTRF:0xc00800  (SR:44100/0xac44) (CC:0xc00000) upField:0x12'
 fi
}
'@
    $null = Invoke-NbtRead $mock
    Assert-Layout ((Read-Layout 'TEST') -eq '0x000C [0C-00]') 'Binary register read'
    Assert-Layout ((Format-NbtLayout (Invoke-NbtRead "printf '\001\000'")) -eq '0x0001 [01-00]') 'Stereo value'
    Assert-Layout ((Format-NbtLayout (Invoke-NbtRead "printf '\014'")) -like 'UNKNOWN*') 'Short read'
    Assert-Layout ((Format-NbtLayout (Invoke-NbtRead "printf '\014\000'; false")) -like 'UNKNOWN*') 'Failed read'
    $script:prevEvents = @()
    Save-Snapshot 'BASE'
    $null = Invoke-NbtRead 'extra=yes'
    Save-Snapshot 'TEST'
    Save-Snapshot 'REPEAT'
    $null = Invoke-NbtRead "sloginfo() { echo 'Jan 01 00:02:22    2 20002   480 shmobj_RequestMemory: Id:23   rs:131072   sctl:131072'; }"
    Save-Snapshot 'ROLLOVER'
    $s = Get-Content -Raw -LiteralPath $report
    Assert-Layout (([regex]::Matches($s,'CC:0xc00000')).Count -eq 1) 'Cumulative snapshots'
    Assert-Layout ($s.Contains('Weak/no overlap')) 'Rollover'
    Assert-Layout ($s.Contains('codec=APAC channels=6')) 'CP103'
    Assert-Layout ($s.Contains('Package source=00FC')) 'Package source'
    Assert-Layout (!$s.Contains('private-track-name')) 'Log filtering'
    Write-Output 'OK - binary transport, register, errors, CP103, overlap, rollover, filtering'
} finally {
    if ($started -and !$ssh.HasExited) { $ssh.StandardInput.Close(); if (!$ssh.WaitForExit(2000)) { $ssh.Kill() } }
    $ssh.Dispose()
    Remove-Item -LiteralPath $report
}
