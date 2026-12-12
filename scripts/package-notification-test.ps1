param(
    [Parameter(Mandatory=$true)][string]$ExePath,
    [Parameter(Mandatory=$true)][string]$OutputDirectory
)
$ErrorActionPreference='Stop'
if(Test-Path -LiteralPath $OutputDirectory){throw 'Use a new output directory.'}
$root=(New-Item -ItemType Directory -Path $OutputDirectory).FullName
$layout=Join-Path $root 'layout'
$helper=Join-Path $PSScriptRoot 'prepare-notification-test.ps1'
& powershell.exe -NoProfile -File $helper -ExePath $ExePath -OutputDirectory $layout
if($LASTEXITCODE -ne 0){throw 'Notification layout preparation failed.'}
$cmake=Get-Content (Join-Path $PSScriptRoot '../CMakeLists.txt') -Raw
$match=[regex]::Match($cmake,'project\(Nagi\s+VERSION\s+(\d+\.\d+\.\d+)')
if(!$match.Success){throw 'Missing project version.'}
$manifest=Join-Path $layout 'AppxManifest.xml'
[xml]$xml=Get-Content -LiteralPath $manifest -Raw
$xml.Package.Identity.Version=$match.Groups[1].Value+'.0'
$xml.Save($manifest)
$sdk=Join-Path ${env:ProgramFiles(x86)} 'Windows Kits\10\bin'
$makeappx=Get-ChildItem -LiteralPath $sdk -Directory |
    Where-Object { $_.Name -match '^\d+\.\d+\.\d+\.\d+$' } |
    Sort-Object { [version]$_.Name } -Descending |
    ForEach-Object { Join-Path $_.FullName 'x64\makeappx.exe' } |
    Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
if(!$makeappx){throw 'Windows SDK MakeAppx not found.'}
$package=Join-Path $root 'Nagi-notification-test-UNSIGNED.msix'
& $makeappx pack /d $layout /p $package
if($LASTEXITCODE -ne 0){throw "MakeAppx failed ($LASTEXITCODE)."}
$hash=(Get-FileHash -LiteralPath $package -Algorithm SHA256).Hash.ToLowerInvariant()
"$hash  Nagi-notification-test-UNSIGNED.msix" | Set-Content (Join-Path $root 'SHA256SUMS.txt') -Encoding ascii
Write-Host 'Unsigned developer test package only. No certificate or registration changes.'
