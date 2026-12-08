param(
    [Parameter(Mandatory=$true)][string]$ExePath,
    [Parameter(Mandatory=$true)][string]$OutputDirectory
)
$ErrorActionPreference = 'Stop'
$exe = (Resolve-Path -LiteralPath $ExePath).Path
if ([IO.Path]::GetExtension($exe) -ne '.exe') { throw 'Provide the Nagi test EXE from GitHub Actions.' }
if (Test-Path -LiteralPath $OutputDirectory) { throw 'Choose a new output directory; existing files are never overwritten.' }
$root = (New-Item -ItemType Directory -Path $OutputDirectory).FullName
$assets = (New-Item -ItemType Directory -Path (Join-Path $root 'Assets')).FullName
Copy-Item -LiteralPath $exe -Destination (Join-Path $root 'Nagi.exe')
Copy-Item -LiteralPath (Join-Path $PSScriptRoot '../packaging/notification-test/AppxManifest.xml') -Destination $root
Add-Type -AssemblyName System.Drawing
foreach ($entry in @(@{Name='StoreLogo';Size=50},@{Name='Square150x150Logo';Size=150},@{Name='Square44x44Logo';Size=44})) {
    $n = [int]$entry.Size
    $bitmap = [System.Drawing.Bitmap]::new($n,$n)
    $graphics = [System.Drawing.Graphics]::FromImage($bitmap)
    $pen = [System.Drawing.Pen]::new([System.Drawing.Color]::White, [single]($n/12))
    try {
        $graphics.Clear([System.Drawing.Color]::FromArgb(51,57,63))
        $graphics.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
        for($i=0;$i -lt 2;$i++){
            $y=[single]($n*(0.35+0.25*$i))
            $graphics.DrawBezier($pen,[single]($n*.20),$y,[single]($n*.40),[single]($y-$n*.18),[single]($n*.60),[single]($y+$n*.18),[single]($n*.80),$y)
        }
        $bitmap.Save((Join-Path $assets ($entry.Name+'.png')),[System.Drawing.Imaging.ImageFormat]::Png)
    } finally { $pen.Dispose();$graphics.Dispose();$bitmap.Dispose() }
}
Write-Host "Prepared developer-only layout: $root"
Write-Host 'No registration, certificate installation or Windows settings were changed.'
