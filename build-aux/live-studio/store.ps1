<#
Makes LiveStudio-<version>-store.msix for the Microsoft Store. Run package.ps1 first: this uses the program it prepared.

  powershell -ExecutionPolicy Bypass -File build-aux\live-studio\store.ps1 -Out <folder> -Name <..> -Publisher <..> -PublisherName <..>

-Name, -Publisher and -PublisherName must be exactly what Partner Center shows under "Product identity", after the name of the
app was reserved. Without them the package is only for tests, and is called so.
The package is not signed: Microsoft signs it in the Store. It cannot be installed by double-clicking.
#>
param([Parameter(Mandatory)][string]$Out, [string]$App = "$env:TEMP\live-studio-package\app\LiveStudio", [string]$Version = '33.0.3',
    [string]$Name, [string]$Publisher, [string]$PublisherName, [string]$Work = "$env:TEMP\live-studio-store")
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path "$PSScriptRoot\..\..").Path
$given = @($Name, $Publisher, $PublisherName | Where-Object { $_ }).Count
if ($given -notin 0, 3) { throw 'Give all of -Name, -Publisher and -PublisherName, or none of them for a test.' }
$test = $given -eq 0
if ($test) { $Name = 'ConsoftRix.LiveStudio.Test'; $Publisher = 'CN=ConsoftRix Test'; $PublisherName = 'ConsoftRix Ltd' }
if ($Publisher -notlike 'CN=*') { throw '-Publisher starts with CN=' }
foreach ($need in 'LiveStudio.exe', 'bin\64bit\obs64.exe', 'core', 'data\obs-studio\models', 'COPYING.txt') {
    if (-not (Test-Path "$App\$need")) { throw "$need is missing in $App. Run package.ps1 first." }
}
$tools = Get-ChildItem "${env:ProgramFiles(x86)}\Windows Kits\10\bin\*\x64\makeappx.exe" | Sort-Object FullName | Select-Object -Last 1 | Split-Path
New-Item -ItemType Directory -Force $Out | Out-Null
$Out = (Resolve-Path $Out).Path
# Only ever a folder of its own is emptied.
if (Test-Path $Work) {
    if (-not (Test-Path "$Work\.live-studio-store")) { throw "$Work is not a folder made by this script." }
    Remove-Item -Recurse -Force $Work
}
$files = "$Work\files"
New-Item -ItemType Directory -Force "$files\Images" | Out-Null
New-Item -ItemType File "$Work\.live-studio-store" | Out-Null

# What does not work in a Store package stays out: setting up the virtual camera needs an administrator and a normal folder.
robocopy $App $files /E /MT:8 /XF READ-ME-FIRST.txt virtualcam-install.bat virtualcam-uninstall.bat /NFL /NDL /NJH /NJS /NP | Out-Null
if ($LASTEXITCODE -ge 8) { throw 'Could not copy the program.' }

# The logo in every size that Windows asks for.
Add-Type -AssemblyName System.Drawing
$logo = [Drawing.Image]::FromFile("$root\frontend\cmake\linux\icons\obs-logo-512.png")
function Save-Logo([string]$path, [int]$width, [int]$height, [double]$part) {
    $picture = New-Object Drawing.Bitmap $width, $height
    $g = [Drawing.Graphics]::FromImage($picture)
    $g.InterpolationMode = 'HighQualityBicubic'; $g.PixelOffsetMode = 'HighQuality'; $g.CompositingQuality = 'HighQuality'
    $size = [int]([math]::Min($width, $height) * $part)
    $g.DrawImage($logo, [int](($width - $size) / 2), [int](($height - $size) / 2), $size, $size)
    $g.Dispose(); $picture.Save($path, [Drawing.Imaging.ImageFormat]::Png); $picture.Dispose()
}
foreach ($scale in 100, 125, 150, 200, 400) {
    foreach ($tile in @('StoreLogo', 50, 50, 1.0), @('Square44x44Logo', 44, 44, 1.0), @('Square71x71Logo', 71, 71, 0.7),
        @('Square150x150Logo', 150, 150, 0.6), @('Wide310x150Logo', 310, 150, 0.6), @('Square310x310Logo', 310, 310, 0.6)) {
        Save-Logo "$files\Images\$($tile[0]).scale-$scale.png" ([math]::Ceiling($tile[1] * $scale / 100)) ([math]::Ceiling($tile[2] * $scale / 100)) $tile[3]
    }
}
foreach ($size in 16, 20, 24, 30, 32, 36, 40, 48, 60, 64, 72, 80, 96, 256) {
    foreach ($kind in '', '_altform-unplated', '_altform-lightunplated') { Save-Logo "$files\Images\Square44x44Logo.targetsize-$size$kind.png" $size $size 1.0 }
}
$logo.Dispose()

$x = { param($text) [Security.SecurityElement]::Escape($text) }
$manifest = @"
<?xml version="1.0" encoding="utf-8"?>
<Package xmlns="http://schemas.microsoft.com/appx/manifest/foundation/windows10" xmlns:uap="http://schemas.microsoft.com/appx/manifest/uap/windows10"
  xmlns:rescap="http://schemas.microsoft.com/appx/manifest/foundation/windows10/restrictedcapabilities" IgnorableNamespaces="uap rescap">
  <Identity Name="$(& $x $Name)" Publisher="$(& $x $Publisher)" Version="$Version.0" ProcessorArchitecture="x64" />
  <Properties>
    <DisplayName>LiveStudio</DisplayName>
    <PublisherDisplayName>$(& $x $PublisherName)</PublisherDisplayName>
    <Logo>Images\StoreLogo.png</Logo>
  </Properties>
  <Dependencies>
    <TargetDeviceFamily Name="Windows.Desktop" MinVersion="10.0.17763.0" MaxVersionTested="10.0.26100.0" />
  </Dependencies>
  <Resources><Resource Language="en-us" /></Resources>
  <Applications>
    <!-- The launcher and not obs64.exe: Windows starts packaged programs in its own folder, and obs64.exe looks for its files from bin\64bit. -->
    <Application Id="LiveStudio" Executable="LiveStudio.exe" EntryPoint="Windows.FullTrustApplication">
      <uap:VisualElements DisplayName="LiveStudio" Description="Live production, recording and streaming for churches and events" BackgroundColor="transparent"
        Square150x150Logo="Images\Square150x150Logo.png" Square44x44Logo="Images\Square44x44Logo.png">
        <uap:DefaultTile Wide310x150Logo="Images\Wide310x150Logo.png" Square310x310Logo="Images\Square310x310Logo.png" Square71x71Logo="Images\Square71x71Logo.png" />
      </uap:VisualElements>
    </Application>
  </Applications>
  <Capabilities>
    <Capability Name="internetClient" />
    <rescap:Capability Name="runFullTrust" />
    <DeviceCapability Name="microphone" />
    <DeviceCapability Name="webcam" />
  </Capabilities>
</Package>
"@
[IO.File]::WriteAllText("$files\AppxManifest.xml", $manifest, (New-Object Text.UTF8Encoding $false))

# The list of logos. Only the folder Images is read, not the thousands of other files.
$list = New-Item -ItemType Directory -Force "$Work\list"
Copy-Item -Recurse "$files\Images" $list
& "$tools\makepri.exe" createconfig /cf "$Work\pri.xml" /dq en-US /o | Out-Null
# One list for all sizes: a package that is not split has no separate files per size.
$config = [xml](Get-Content -Raw "$Work\pri.xml")
$split = $config.SelectSingleNode('//packaging'); if ($split) { [void]$split.ParentNode.RemoveChild($split) }
$config.Save("$Work\pri.xml")
& "$tools\makepri.exe" new /pr $list /cf "$Work\pri.xml" /mn "$files\AppxManifest.xml" /of "$files\resources.pri" /o | Out-Null
if ($LASTEXITCODE) { throw 'The list of logos was not made.' }

$private = Get-ChildItem $files -Recurse -Force | Where-Object { $_.Name -match '^(config|account\.dat|service\.json|destinations\.json|global\.ini|user\.ini|basic\.ini)$' -or $_.Extension -eq '.pdb' -or
    ($_.Extension -in '.pem', '.key', '.pfx' -and ($_.Extension -eq '.pfx' -or (Select-String -Quiet 'PRIVATE KEY' $_.FullName))) }
if ($private) { throw "Private files in the package: $($private.FullName -join ', ')" }

$file = "$Out\LiveStudio-$Version-$(if ($test) { 'test-' })store.msix"
& "$tools\makeappx.exe" pack /d $files /p $file /o /h SHA256 | Select-Object -Last 2
if ($LASTEXITCODE) { throw 'The package was not made.' }
"{0:N1} MB  {1}" -f ((Get-Item $file).Length / 1MB), $file
