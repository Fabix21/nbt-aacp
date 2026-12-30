# Tests use a local shell only, with fixture output in place of NBT.
param([string]$Bash = 'C:\Program Files\Git\bin\bash.exe')
. "$PSScriptRoot\observe.ps1"
function Assert-Observed($ok, [string]$reason) { if (!$ok) { throw $reason } }
$report=[IO.Path]::GetTempFileName()
$ssh=New-Object Diagnostics.Process
$ssh.StartInfo.FileName=$Bash
$ssh.StartInfo.Arguments='--noprofile --norc -s'
$ssh.StartInfo.UseShellExecute=$false
$ssh.StartInfo.RedirectStandardInput=$true
$ssh.StartInfo.RedirectStandardOutput=$true
$script:lastFc=$null
$script:prevCP=''
$script:prevEvents=@()
$started=$false
try {
    $started=$ssh.Start()
    $mock=@'
cd() { :; }
cat() { echo 00fc; }
test() { [ "$2" = nbt-aa-out-open ]; }
ls() { echo /mock/carplay-3.log; }
grep() { echo '842.300 [Source] table: 00 fc 01'; echo private-track; }
sloginfo() { echo 'Jan 01 00:01:00    2 20002   480 a2i_server_getdata: Act_TRF:0x0  NewTRF:0xc00800  (SR:44100/0xac44) (CC:0xc00000) upField:0x12'; }
dd() {
 if [ "$2" = bs=2 ]; then printf '\014\000'; else
 printf '\010\0\0\0\0\0\0\0\101\0\0\0'
 if [ "$advance" = y ]; then printf '\2\0\0\0\2\0\0\0'; else printf '\1\0\0\0\1\0\0\0'; fi
 for i in 1 2 3 4 5 6 7 8 9 10; do printf '\0\0\0\0'; done
 fi
}
'@
    $null=Invoke-NbtRead $mock
    Assert-Observed ((Format-NbtLayout (Invoke-NbtRead $readLayout 6)) -eq '0x000C [0C-00]') 'channel layout'
    $route=Get-RouteText (Invoke-NbtRead $routeQuery 6).Body
    Assert-Observed ($route -eq 'src=00fc cfg=00fc flags=nbt-aa-out-open') $route
    $state=Get-FcState (Invoke-NbtRead $liveQuery 6)
    Assert-Observed ($state -like '*fmt=65*progressing=False*') $state
    $null=Invoke-NbtRead 'advance=y'
    $state=Get-FcState (Invoke-NbtRead $liveQuery 6)
    Assert-Observed ($state -like '*progressing=True*') $state
    Assert-Observed ((Get-FcState (Invoke-NbtRead 'false')) -eq 'fc141=?') 'missing live state'
    Save-ObservedAudio 'BASE'
    Save-ObservedAudio 'END'
    $s=Get-Content -LiteralPath $report -Raw
    Assert-Observed ($s.Contains('CC:0xc00000') -and $s.Contains('table: 00 fc 01') -and !$s.Contains('private-track')) $s
    Write-Output 'OK - FC141 passive source, muted C03, live vs cached, missing telemetry, router, privacy'
} finally {
    if ($started -and !$ssh.HasExited) { $ssh.StandardInput.Close(); if (!$ssh.WaitForExit(2000)) { $ssh.Kill() } }
    $ssh.Dispose()
    Remove-Item -LiteralPath $report
}
