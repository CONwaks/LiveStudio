<#
Makes the downloads for the website from the finished RelWithDebInfo build:
  LiveStudio-<version>-windows-setup.msi     the installer, see installer.ps1
  LiveStudio-<version>-windows-portable.zip  the same program without installing, without debugging files and without anybody's settings
  LiveStudio-<version>-source.tar.gz         the source code as it is now, with its submodules (required by the GPL)

  powershell -ExecutionPolicy Bypass -File build-aux\live-studio\package.ps1 -Out ..\LiveStudio.Web\App_Data\downloads

-SourceOnly makes only the last one, for example after a Linux package.
-Program takes another obs64.exe than the one of the build, for example one made for the public address.
-Address refuses a program that was not made for this website.
-Sign puts a digital signature on every program that has none, and on the installer. It takes the words for signtool that name
 the certificate, for example '/sha1 <thumbprint>' for one in this account, or '/dlib <file> /dmdf <file>' for a signing service.
#>
param([Parameter(Mandatory)][string]$Out, [switch]$SourceOnly, [string]$Program, [string]$Address, [string]$Sign, [string]$TimeServer = 'http://timestamp.digicert.com', [string]$Work = "$env:TEMP\live-studio-package")
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path "$PSScriptRoot\..\..").Path
$built = "$root\build_x64\rundir\RelWithDebInfo"

$version = (git -C $root describe --tags --match '[0-9]*' --abbrev=0)
New-Item -ItemType Directory -Force $Out | Out-Null
$Out = (Resolve-Path $Out).Path
# Only ever a folder of its own is emptied.
if (Test-Path $Work) {
    if (-not (Test-Path "$Work\.live-studio-package")) { throw "$Work is not a folder made by this script." }
    Remove-Item -Recurse -Force $Work
}
$app = New-Item -ItemType Directory -Force "$Work\app\LiveStudio"
$code = New-Item -ItemType Directory -Force "$Work\code"
New-Item -ItemType File "$Work\.live-studio-package" | Out-Null

function Add-Signature([string[]]$files) {
    $tool = Get-ChildItem "${env:ProgramFiles(x86)}\Windows Kits\10\bin\*\x64\signtool.exe" | Sort-Object FullName | Select-Object -Last 1
    $quoted = ($files | ForEach-Object { "`"$_`"" }) -join ' '
    $time = if ($TimeServer) { "/tr $TimeServer /td SHA256" }
    $run = Start-Process $tool.FullName "sign /q /fd SHA256 $time $Sign $quoted" -NoNewWindow -Wait -PassThru
    if ($run.ExitCode) { throw 'The files could not be signed.' }
}

if (-not $SourceOnly) {
# The program. Never "config": it holds settings, stream keys and the sign-in of whoever built it.
foreach ($part in 'bin', 'core', 'data') {
    robocopy "$built\$part" "$app\$part" /E /MT:8 /XF *.pdb *.ilk .keepme /NFL /NDL /NJH /NJS /NP | Out-Null
    if ($LASTEXITCODE -ge 8) { throw "Could not copy $part" }
}
if ($Program) { Copy-Item -Force $Program "$app\bin\64bit\obs64.exe" }
if ($Address -and -not [Text.Encoding]::Unicode.GetString([IO.File]::ReadAllBytes("$app\bin\64bit\obs64.exe")).Contains($Address)) {
    throw "The program was not made for $Address"
}
foreach ($model in 'ggml-small.en-q5_1.bin', 'ggml-nigeria-small-q5_1.bin') {
    if (-not (Test-Path "$app\data\obs-studio\models\$model")) { throw "The speech model $model is missing." }
}
# Computers without the Visual C++ runtime need these next to the programs that use them.
$vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -prerelease -property installationPath
$crt = Get-ChildItem "$vs\VC\Redist\MSVC\*\x64\Microsoft.VC*.CRT" | Sort-Object FullName | Select-Object -Last 1
foreach ($to in "$app\bin\64bit", "$app\core\obs-browser") {
    foreach ($place in @($to) + @(Get-ChildItem $to -Directory -Recurse | Where-Object { Get-ChildItem $_.FullName -Filter *.exe } | ForEach-Object FullName)) {
        if (Get-ChildItem $place -Filter *.exe) { Copy-Item "$($crt.FullName)\*.dll" $place }
    }
}
& "$env:windir\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo /target:winexe /platform:x64 /optimize `
    "/win32icon:$root\frontend\cmake\windows\obs-studio.ico" /r:System.Windows.Forms.dll "/out:$app\LiveStudio.exe" "$PSScriptRoot\Launcher.cs"
if ($LASTEXITCODE) { throw 'The launcher was not built.' }
Copy-Item "$root\COPYING" "$app\COPYING.txt"
Copy-Item "$root\frontend\data\license\THIRD-PARTY.txt" "$app\THIRD-PARTY.txt"
Copy-Item "$PSScriptRoot\READ-ME-FIRST.txt" $app

# Compilers write the folder of the source code into programs. Take the name of the person out, keeping the length.
$latin = [Text.Encoding]::GetEncoding(28591)
$user = Split-Path $env:USERPROFILE -Leaf
foreach ($file in Get-ChildItem $app -Recurse -Include *.exe, *.dll, *.pyd | Where-Object Length -lt 60MB) {
    $old = $latin.GetString([IO.File]::ReadAllBytes($file.FullName))
    $new = $old
    foreach ($slash in '\', '/') {
        $new = $new.Replace("${slash}Users$slash$user$slash", "${slash}Users$slash$('x' * $user.Length)$slash")
    }
    if ($new -cne $old) { [IO.File]::WriteAllBytes($file.FullName, $latin.GetBytes($new)) }
}

$private = Get-ChildItem $app -Recurse -Force | Where-Object { $_.Name -match '^(config|account\.dat|service\.json|destinations\.json|global\.ini|user\.ini|basic\.ini)$' -or $_.Extension -eq '.pdb' }
if ($private) { throw "Private files in the package: $($private.FullName -join ', ')" }
& "$PSScriptRoot\label.ps1" -App $app -Version $version
if ($Sign) {
    # Files signed by their own makers keep that signature. In groups, because a command has a greatest length.
    $open = @(Get-ChildItem $app -Recurse -Include *.exe, *.dll, *.pyd | Where-Object { (Get-AuthenticodeSignature $_.FullName).Status -ne 'Valid' } | ForEach-Object FullName)
    for ($i = 0; $i -lt $open.Count; $i += 20) { Add-Signature $open[$i..([math]::Min($i + 19, $open.Count - 1))] }
}
& "$PSScriptRoot\installer.ps1" -App $app -Out "$Work\setup.msi" -Version $version
if ($Sign) { Add-Signature "$Work\setup.msi" }
}

# The source code: everything as it is now, also when it is not committed, and the exact commit of every submodule, joined without unpacking them, because
# Windows cannot unpack the symbolic links they contain.
$parts = New-Object System.Collections.ArrayList
function Save-Source([string]$repository, [string]$prefix, [string]$what = 'HEAD', [string[]]$extra = @()) {
    $tar = "$code\{0:d2}.tar" -f $parts.Count
    # Unix line ends, or the scripts would not run on Linux and Mac.
    git -C $repository -c core.autocrlf=false -c core.eol=lf archive --format=tar "--prefix=$prefix/" @extra "--output=$tar" $what
    if ($LASTEXITCODE) { throw "git archive: $repository" }
    [void]$parts.Add($tar)
    if (Test-Path "$repository\.gitmodules") {
        foreach ($line in git -C $repository config --file .gitmodules --get-regexp '\.path$') {
            $path = $line.Split(' ', 2)[1]
            Save-Source "$repository\$path" "$prefix/$path"
        }
    }
}
# A list of files of its own, so what was prepared for a commit stays as it is.
Copy-Item (Join-Path $root (git -C $root rev-parse --git-path index)) "$Work\index"
$env:GIT_INDEX_FILE = "$Work\index"
try {
    git -C $root -c core.safecrlf=false add --all
    $tree = git -C $root write-tree
    if ($LASTEXITCODE) { throw 'The source code could not be collected.' }
} finally { Remove-Item Env:GIT_INDEX_FILE }
$name = "LiveStudio-$version-source"
Save-Source $root $name $tree @("--prefix=$name/", '--add-file=CMakeUserPresets.json')

Get-ChildItem $Out -Filter '*.part.*' | Remove-Item
$files = [ordered]@{
    "LiveStudio-$version-windows-portable.zip" = @('-C', "$Work\app", 'LiveStudio')
    "LiveStudio-$version-source.tar.gz"   = @($parts | ForEach-Object { "@$_" })
}
if ($SourceOnly) { $files.RemoveAt(0) }
$jobs = foreach ($file in $files.Keys) {
    Start-Job -ArgumentList $files[$file], "$Out\$file" {
        param($from, $to)
        $part = $to -replace '(\.zip|\.tar\.gz)$', '.part$1'
        & "$env:windir\System32\tar.exe" -a -c -f $part @from
        if ($LASTEXITCODE) { throw "tar: $to" }
        Move-Item -Force $part $to
        $hash = (Get-FileHash $to -Algorithm SHA256).Hash.ToLower()
        [IO.File]::WriteAllText("$to.sha256", "$hash  $(Split-Path $to -Leaf)`n")
    }
}
if (-not $SourceOnly) {
    $setup = "$Out\LiveStudio-$version-windows-setup.msi"
    Move-Item -Force "$Work\setup.msi" $setup
    [IO.File]::WriteAllText("$setup.sha256", "$((Get-FileHash $setup -Algorithm SHA256).Hash.ToLower())  $(Split-Path $setup -Leaf)`n")
}
$jobs | Wait-Job | Receive-Job
if ($jobs | Where-Object State -ne 'Completed') { throw 'A package was not made.' }
Get-ChildItem $Out | ForEach-Object { '{0,8:N1} MB  {1}' -f ($_.Length / 1MB), $_.Name }
