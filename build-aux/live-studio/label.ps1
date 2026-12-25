# Tells what the small helper programs are and where they come from. They are built from OBS without any description, and
# virus scanners and careful people do not trust programs without one. Used by package.ps1 on its own copy of the files.
param([Parameter(Mandatory)][string]$App, [Parameter(Mandatory)][string]$Version)
$ErrorActionPreference = 'Stop'
Add-Type @'
using System; using System.ComponentModel; using System.IO; using System.Runtime.InteropServices; using System.Text;
public static class ProgramLabel
{
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)] static extern IntPtr BeginUpdateResource(string file, bool delete);
    [DllImport("kernel32.dll", SetLastError = true)] static extern bool UpdateResource(IntPtr h, IntPtr type, IntPtr name, ushort language, byte[] data, int size);
    [DllImport("kernel32.dll", SetLastError = true)] static extern bool EndUpdateResource(IntPtr h, bool discard);

    static byte[] Block(string key, byte[] value, bool text, params byte[][] children)
    {
        var s = new MemoryStream(); var w = new BinaryWriter(s);
        w.Write((ushort)0); w.Write((ushort)(text ? value.Length / 2 : value.Length)); w.Write((ushort)(text ? 1 : 0));
        w.Write(Encoding.Unicode.GetBytes(key + "\0")); Pad(w); w.Write(value);
        foreach (var child in children) { Pad(w); w.Write(child); }
        w.Flush(); s.Position = 0; w.Write((ushort)s.Length); w.Flush();
        return s.ToArray();
    }
    static void Pad(BinaryWriter w) { w.Flush(); while (w.BaseStream.Position % 4 != 0) w.Write((byte)0); }

    public static void Write(string file, string version, string[] pairs)
    {
        var v = new Version(version); var f = new MemoryStream(); var w = new BinaryWriter(f);
        uint high = (uint)(v.Major << 16 | v.Minor), low = (uint)(Math.Max(0, v.Build) << 16);
        foreach (uint x in new uint[] { 0xFEEF04BD, 0x10000, high, low, high, low, 0x3F, 0, 0x40004, 1, 0, 0, 0 }) w.Write(x);
        w.Flush();
        var strings = new byte[pairs.Length / 2][];
        for (int i = 0; i < strings.Length; i++) strings[i] = Block(pairs[2 * i], Encoding.Unicode.GetBytes(pairs[2 * i + 1] + "\0"), true);
        var none = new byte[0];
        byte[] data = Block("VS_VERSION_INFO", f.ToArray(), false, Block("StringFileInfo", none, true, Block("040904b0", none, true, strings)),
            Block("VarFileInfo", none, true, Block("Translation", new byte[] { 9, 4, 0xB0, 4 }, false)));
        IntPtr h = BeginUpdateResource(file, false);
        if (h == IntPtr.Zero) throw new Win32Exception();
        bool done = UpdateResource(h, (IntPtr)16, (IntPtr)1, 1033, data, data.Length);
        if (!EndUpdateResource(h, !done) || !done) throw new Win32Exception();
    }
}
'@
$what = [ordered]@{
    'bin\64bit\obs-amf-test.exe'                       = 'Checks for AMD video encoders'
    'bin\64bit\obs-nvenc-test.exe'                     = 'Checks for NVIDIA video encoders'
    'bin\64bit\obs-qsv-test.exe'                       = 'Checks for Intel video encoders'
    'bin\64bit\obs-ffmpeg-mux.exe'                     = 'Writes recordings to files'
    'core\win-capture\data\get-graphics-offsets32.exe' = 'Prepares the capture of games, 32-bit'
    'core\win-capture\data\get-graphics-offsets64.exe' = 'Prepares the capture of games, 64-bit'
    'core\win-capture\data\inject-helper32.exe'        = 'Captures games that were chosen as a source, 32-bit'
    'core\win-capture\data\inject-helper64.exe'        = 'Captures games that were chosen as a source, 64-bit'
}
foreach ($file in $what.Keys) {
    $path = Join-Path $App $file
    [ProgramLabel]::Write($path, $Version, @('CompanyName', 'ConsoftRix Ltd', 'FileDescription', "LiveStudio: $($what[$file])", 'FileVersion', $Version,
        'InternalName', [IO.Path]::GetFileNameWithoutExtension($file), 'LegalCopyright', '(C) Lain Bailey and contributors, 2026 ConsoftRix Ltd. GNU GPL',
        'OriginalFilename', (Split-Path $file -Leaf), 'ProductName', 'LiveStudio, based on OBS Studio', 'ProductVersion', $Version))
    $read = (Get-Item $path).VersionInfo
    if ($read.CompanyName -ne 'ConsoftRix Ltd' -or $read.FileVersion -ne $Version) { throw "No description in $file" }
}
