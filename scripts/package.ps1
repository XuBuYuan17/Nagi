$ErrorActionPreference = 'Stop'
Set-Location (Join-Path $PSScriptRoot '..')
$expected = @('build.yml', 'release.yml')
$actual = @(Get-ChildItem .github/workflows -Recurse -File | ForEach-Object {
    [IO.Path]::GetRelativePath((Resolve-Path .github/workflows).Path, $_.FullName)
})
if (Compare-Object ($expected | Sort-Object) ($actual | Sort-Object)) {
    throw 'Only .github/workflows/build.yml and release.yml are allowed.'
}
function Invoke-Checked {
    param([string]$Executable, [string[]]$Arguments)
    & $Executable @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Executable failed ($LASTEXITCODE)" }
}
$match = [regex]::Match((Get-Content CMakeLists.txt -Raw), 'project\(Nagi\s+VERSION\s+(\d+\.\d+\.\d+)')
if (!$match.Success) { throw 'Missing CMake project version' }
$version = $match.Groups[1].Value
if ($env:GITHUB_REF_TYPE -eq 'tag' -and $env:GITHUB_REF_NAME -ne "v$version") {
    throw "Release tag must match CMake project version v$version"
}
Invoke-Checked cmake @('-S','.','-B','build','-A','x64')
Invoke-Checked cmake @('--build','build','--config','Release','--parallel')
Invoke-Checked ctest @('--test-dir','build','-C','Release','--output-on-failure')
if (Test-Path dist) { Remove-Item dist -Recurse -Force }
New-Item -ItemType Directory -Path dist | Out-Null
Copy-Item build/Release/Nagi.exe dist/Nagi-windows-x64.exe
Compress-Archive -Path build/Release/Nagi.exe -DestinationPath dist/Nagi-windows-x64-portable.zip
$iscc = Get-Command ISCC.exe -ErrorAction SilentlyContinue
$compiler = if ($iscc) { $iscc.Source } else { Join-Path ${env:ProgramFiles(x86)} 'Inno Setup 6\ISCC.exe' }
if (!(Test-Path $compiler)) { throw 'Inno Setup compiler not found' }
$setupArgs = @("/DMyAppVersion=$version")
$chinese = Join-Path (Split-Path -Parent $compiler) 'Languages\ChineseSimplified.isl'
if (Test-Path -LiteralPath $chinese) { $setupArgs += '/DNagiFullChinese=1' }
else { Write-Warning 'Compiler lacks full Chinese language file; using existing Chinese common-flow messages.' }
$setupArgs += 'packaging/nagi.iss'
Invoke-Checked $compiler $setupArgs
$names = @('Nagi-windows-x64.exe','Nagi-windows-x64-portable.zip','Nagi-windows-x64-setup.exe')
$lines = foreach ($name in $names) {
    $hash = (Get-FileHash (Join-Path dist $name) -Algorithm SHA256).Hash.ToLowerInvariant()
    "$hash  $name"
}
$lines | Set-Content dist/SHA256SUMS.txt -Encoding ascii
