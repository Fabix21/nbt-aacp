param([string]$Python='python')
$ErrorActionPreference='Stop'
$root=(Resolve-Path "$PSScriptRoot\..\..").Path
$out=Join-Path $root 'build\fc-route'
& $Python "$PSScriptRoot\build.py"
if ($LASTEXITCODE) {throw 'QNX build failed'}
& $Python "$PSScriptRoot\test_route.py"
if ($LASTEXITCODE) {throw 'Tests failed'}
& $Python -m PyInstaller --noconfirm --clean --onedir --console --log-level WARN --name NBT-FC-Route --specpath $out --distpath "$out\dist" --workpath "$out\pyi" --add-data "$out\fc_route;." "$PSScriptRoot\route.py"
if ($LASTEXITCODE) {throw 'Packaging failed'}
$folder="$out\dist\NBT-FC-Route"
Copy-Item -LiteralPath "$PSScriptRoot\README.txt" -Destination $folder
Copy-Item -LiteralPath "$root\LICENSE","$root\NOTICE.md" -Destination $folder
(Get-Content -LiteralPath "$PSScriptRoot\START.bat") | Set-Content -Encoding ascii -LiteralPath "$folder\START.bat"
& $Python -m zipfile -c "$out\NBT-FC-Route.zip" $folder
if ($LASTEXITCODE) {throw 'ZIP failed'}
