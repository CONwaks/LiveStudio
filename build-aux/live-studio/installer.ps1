<#
Makes the Windows installer from a folder with the finished program. Only parts of Windows are used for it.

  powershell -ExecutionPolicy Bypass -File build-aux\live-studio\installer.ps1 -App <folder LiveStudio> -Out <file .msi> -Version 33.0.3

It installs for the person who is signed in, under %LOCALAPPDATA%\Programs\LiveStudio, so no administrator is needed.
A newer installer replaces the installed version. Settings are in %APPDATA%\live-studio and always stay.
#>
param([Parameter(Mandatory)][string]$App, [Parameter(Mandatory)][string]$Out, [Parameter(Mandatory)][string]$Version,
    [string]$Site = 'https://livestudio.consoftrix.com', [string]$Work = "$env:TEMP\live-studio-installer")
$ErrorActionPreference = 'Stop'
$App = (Resolve-Path $App).Path.TrimEnd('\')
# The same for ever: it is how an installer finds the version it replaces.
$family = '{6B0F2B1E-58C4-4C0B-9E0D-3A7E1D5C4F92}'
if (Test-Path $Work) {
    if (-not (Test-Path "$Work\.live-studio-installer")) { throw "$Work is not a folder made by this script." }
    Remove-Item -Recurse -Force $Work
}
New-Item -ItemType Directory "$Work\tables", "$Work\cabs" -Force | Out-Null
New-Item -ItemType File "$Work\.live-studio-installer" | Out-Null
$ansi = [Text.Encoding]::GetEncoding(1252)

# Folders, and one component for the files of each.
$folderKeys = @{ $App = 'INSTALLDIR' }
$folders = @("TARGETDIR`t`tSourceDir", "LocalAppDataFolder`tTARGETDIR`t.", "ProgramsDir`tLocalAppDataFolder`tPrograms",
    "INSTALLDIR`tProgramsDir`tLIVESTUD|LiveStudio", "ProgramMenuFolder`tTARGETDIR`t.", "DesktopFolder`tTARGETDIR`t.")
$n = 0
foreach ($folder in Get-ChildItem $App -Recurse -Directory | Sort-Object FullName) {
    $n++; $key = "d$n"; $folderKeys[$folder.FullName] = $key
    $folders += "$key`t$($folderKeys[$folder.Parent.FullName])`tD$n|$($folder.Name)"
}

# The speech models cannot be made smaller. The rest is packed in three parts at the same time.
$all = @(Get-ChildItem $App -Recurse -File | Where-Object { $_.Name -ne 'READ-ME-FIRST.txt' } | Sort-Object DirectoryName, Name)
$rest = @($all | Where-Object { $_.Directory.Name -ne 'models' })
$groups = @{ 1 = @($all | Where-Object { $_.Directory.Name -eq 'models' }); 2 = @(); 3 = @(); 4 = @() }
$size = @{ 2 = 0; 3 = 0; 4 = 0 }
foreach ($file in $rest | Sort-Object Length -Descending) {
    $least = 2..4 | Sort-Object { $size[$_] } | Select-Object -First 1
    $groups[$least] += $file; $size[$least] += $file.Length
}
if (1..4 | Where-Object { -not $groups[$_].Count }) { throw 'The program is not complete.' }

$files = New-Object Collections.ArrayList; $components = [ordered]@{}; $keys = @{}; $media = @(); $sequence = 0
foreach ($part in 1..4) {
    $list = @('.OPTION EXPLICIT', ".Set DiskDirectoryTemplate=`"$Work\cabs`"", ".Set CabinetNameTemplate=part$part.cab",
        ".Set RptFileName=`"$Work\part$part.rpt`"", ".Set InfFileName=`"$Work\part$part.inf`"", '.Set Cabinet=on', '.Set MaxDiskSize=0',
        '.Set MaxDiskFileCount=0', '.Set MaxCabinetSize=0', '.Set CabinetFileCountThreshold=0', '.Set FolderFileCountThreshold=0', '.Set FolderSizeThreshold=0')
    $list += if ($part -eq 1) { '.Set Compress=off' } else { '.Set Compress=on', '.Set CompressionType=LZX', '.Set CompressionMemory=21' }
    foreach ($file in $groups[$part]) {
        $sequence++; $key = "f$sequence"; $keys[$file.FullName] = $key
        $folder = $folderKeys[$file.DirectoryName]
        if (-not $components.Contains($folder)) { $components[$folder] = $key }
        $short = 'F{0}{1}' -f $sequence, ($file.Extension -replace '[^A-Za-z0-9.]', '' -replace '^(\..{0,3}).*$', '$1')
        [void]$files.Add("$key`tc_$folder`t$($short.TrimEnd('.'))|$($file.Name)`t$($file.Length)`t`t`t512`t$sequence")
        $list += "`"$($file.FullName)`" $key"
    }
    $media += "$part`t$sequence`t`t#part$part`t`t"
    [IO.File]::WriteAllLines("$Work\part$part.ddf", $list, $ansi)
}
$packing = 1..4 | ForEach-Object { Start-Process "$env:windir\System32\makecab.exe" "/F `"$Work\part$_.ddf`"" -WindowStyle Hidden -PassThru }
foreach ($one in $packing) { $null = $one.Handle }

function Write-Table([string]$name, [string]$columns, [string]$types, [string]$key, [string[]]$rows) {
    $lines = @(($columns -replace ' ', "`t"), ($types -replace ' ', "`t"), "$name`t$($key -replace ' ', "`t")") + $rows
    [IO.File]::WriteAllLines("$Work\tables\$name.idt", $lines, $ansi)
}
$program = $keys["$App\bin\64bit\obs64.exe"]; $starter = $keys["$App\LiveStudio.exe"]; $programFolder = $folderKeys["$App\bin\64bit"]
if (-not $program -or -not $starter) { throw 'The program is not complete.' }
Write-Table Directory 'Directory Directory_Parent DefaultDir' 's72 S72 l255' 'Directory' $folders
Write-Table Component 'Component ComponentId Directory_ Attributes Condition KeyPath' 's72 S38 s72 i2 S255 S72' 'Component' `
    @($components.Keys | ForEach-Object { "c_$_`t{$([guid]::NewGuid().ToString().ToUpper())}`t$_`t256`t`t$($components[$_])" })
Write-Table File 'File Component_ FileName FileSize Version Language Attributes Sequence' 's72 s72 l255 i4 S72 S20 I2 i2' 'File' $files
Write-Table Media 'DiskId LastSequence DiskPrompt Cabinet VolumeLabel Source' 'i2 i2 L64 S255 S32 S72' 'DiskId' $media
Write-Table Feature 'Feature Feature_Parent Title Description Display Level Directory_ Attributes' 's38 S38 L64 L255 I2 i2 S72 i2' 'Feature' "Main`t`tLiveStudio`t`t1`t1`tINSTALLDIR`t0"
Write-Table FeatureComponents 'Feature_ Component_' 's38 s72' 'Feature_ Component_' @($components.Keys | ForEach-Object { "Main`tc_$_" })
Write-Table Shortcut 'Shortcut Directory_ Name Component_ Target Arguments Description Hotkey Icon_ IconIndex ShowCmd WkDir' `
    's72 s72 l128 s72 s72 S255 L255 I2 S72 I2 I2 S72' 'Shortcut' @(
    "InMenu`tProgramMenuFolder`tLIVESTUD|LiveStudio`tc_$programFolder`t[#$program]`t`tStream, record and present`t`t`t`t`t$programFolder",
    "OnDesktop`tDesktopFolder`tLIVESTUD|LiveStudio`tc_$programFolder`t[#$program]`t`tStream, record and present`t`t`t`t`t$programFolder")
Write-Table Property 'Property Value' 's72 l0' 'Property' @(
    "ProductCode`t{$([guid]::NewGuid().ToString().ToUpper())}", "UpgradeCode`t$family", "ProductName`tLiveStudio", "ProductVersion`t$Version",
    "ProductLanguage`t1033", "Manufacturer`tConsoftRix Ltd", "ARPPRODUCTICON`tLiveStudio.ico", "ARPNOMODIFY`t1", "ARPNOREPAIR`t1",
    # Every file is written again. Otherwise an update skips files that look the same and then removes them with the old version.
    "REINSTALLMODE`tamus", "ARPURLINFOABOUT`t$Site", "SecureCustomProperties`tOLDVERSION")
Write-Table Upgrade 'UpgradeCode VersionMin VersionMax Language Attributes Remove ActionProperty' 's38 S20 S20 S255 i4 S255 s72' `
    'UpgradeCode VersionMin VersionMax Language Attributes' "$family`t0.0.0`t`t`t256`t`tOLDVERSION"
# Windows tells installers that it is 8.1 (603, build 9600), also when it is 10 or 11.
Write-Table LaunchCondition 'Condition Description' 's255 l255' 'Condition' "Installed OR VersionNT64 >= 603`tLiveStudio needs Windows 10 or 11, 64-bit."
Write-Table CustomAction 'Action Type Source Target' 's72 i2 S72 S255' 'Action' "OpenLiveStudio`t210`t$starter`t"
$order = "LaunchConditions`t`t100", "FindRelatedProducts`t`t200", "ValidateProductID`t`t700", "CostInitialize`t`t800", "FileCost`t`t900", "CostFinalize`t`t1000"
Write-Table InstallUISequence 'Action Condition Sequence' 's72 S255 I2' 'Action' ($order + "ExecuteAction`t`t1300")
Write-Table InstallExecuteSequence 'Action Condition Sequence' 's72 S255 I2' 'Action' ($order + @(
    "InstallValidate`t`t1400", "InstallInitialize`t`t1500", "RemoveExistingProducts`t`t1501", "ProcessComponents`t`t1600", "UnpublishFeatures`t`t1800",
    "RemoveShortcuts`t`t3200", "RemoveFiles`t`t3500", "InstallFiles`t`t4000", "CreateShortcuts`t`t4500", "RegisterUser`t`t6000", "RegisterProduct`t`t6100",
    "PublishFeatures`t`t6300", "PublishProduct`t`t6400", "InstallFinalize`t`t6600", "OpenLiveStudio`tNOT Installed AND UILevel > 2`t6700"))

$packing | Wait-Process
if ($packing | Where-Object ExitCode -ne 0) { throw 'The files could not be packed.' }

function Invoke-Com($object, [string]$name, [object[]]$with = @(), $kind = 'InvokeMethod') { $object.GetType().InvokeMember($name, $kind, $null, $object, $with) }
$part = "$Work\LiveStudio.msi"
$installer = New-Object -ComObject WindowsInstaller.Installer
$database = Invoke-Com $installer OpenDatabase @($part, 3)
foreach ($table in Get-ChildItem "$Work\tables" -Filter *.idt) { Invoke-Com $database Import @("$Work\tables", $table.Name) | Out-Null }
function Add-Stream([string]$sql, [string]$file) {
    $view = Invoke-Com $database OpenView @($sql); $record = Invoke-Com $installer CreateRecord @(1)
    Invoke-Com $record SetStream @(1, $file) | Out-Null
    Invoke-Com $view Execute @($record) | Out-Null; Invoke-Com $view Close | Out-Null
}
$view = Invoke-Com $database OpenView @('CREATE TABLE `Icon` (`Name` CHAR(72) NOT NULL, `Data` OBJECT NOT NULL PRIMARY KEY `Name`)')
Invoke-Com $view Execute | Out-Null; Invoke-Com $view Close | Out-Null
Add-Stream "INSERT INTO ``Icon`` (``Name``, ``Data``) VALUES ('LiveStudio.ico', ?)" "$PSScriptRoot\..\..\frontend\cmake\windows\obs-studio.ico"
foreach ($number in 1..4) { Add-Stream "INSERT INTO ``_Streams`` (``Name``, ``Data``) VALUES ('part$number', ?)" "$Work\cabs\part$number.cab" }
$about = Invoke-Com $database SummaryInformation @(20) 'GetProperty'
$notes = [ordered]@{ 1 = 1252; 2 = 'Installation Database'; 3 = 'LiveStudio'; 4 = 'ConsoftRix Ltd'; 5 = 'Installer'; 7 = 'x64;1033'
    9 = "{$([guid]::NewGuid().ToString().ToUpper())}"; 14 = 500; 15 = 10; 18 = 'LiveStudio'; 19 = 2 }
foreach ($id in $notes.Keys) { Invoke-Com $about Property @($id, $notes.Item([object]$id)) 'SetProperty' | Out-Null }
Invoke-Com $about Persist | Out-Null
Invoke-Com $database Commit | Out-Null
foreach ($object in $about, $view, $database, $installer) { [void][Runtime.InteropServices.Marshal]::ReleaseComObject($object) }
[GC]::Collect(); [GC]::WaitForPendingFinalizers()
Move-Item -Force $part $Out
Remove-Item -Recurse -Force "$Work\cabs"
'{0:N1} MB  {1}, {2} files' -f ((Get-Item $Out).Length / 1MB), (Split-Path $Out -Leaf), $files.Count
