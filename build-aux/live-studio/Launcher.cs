// Starts LiveStudio from the top of the download, so nobody has to look for bin\64bit\obs64.exe.
// Copyright (C) 2026 ConsoftRix Ltd. GNU General Public License, version 2 or any later version.
using System;
using System.Diagnostics;
using System.IO;
using System.Reflection;
using System.Windows.Forms;

[assembly: AssemblyTitle("LiveStudio")]
[assembly: AssemblyProduct("LiveStudio")]
[assembly: AssemblyCompany("ConsoftRix Ltd")]
[assembly: AssemblyCopyright("(C) 2026 ConsoftRix Ltd, Lain Bailey and contributors")]

static class Launcher
{
    [STAThread]
    static int Main(string[] args)
    {
        string folder = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, @"bin\64bit");
        string app = Path.Combine(folder, "obs64.exe");
        if (!File.Exists(app))
        {
            MessageBox.Show("LiveStudio is not complete here.\n\nRight-click the downloaded zip file, choose \"Extract all\", " +
                "and start LiveStudio from the new folder.", "LiveStudio", MessageBoxButtons.OK, MessageBoxIcon.Information);
            return 1;
        }
        string line = "";
        foreach (string arg in args)
        {
            line += "\"" + arg.Replace("\"", "\\\"") + "\" ";
        }
        try
        {
            Process.Start(new ProcessStartInfo(app, line) { WorkingDirectory = folder, UseShellExecute = false });
            return 0;
        }
        catch (Exception error)
        {
            MessageBox.Show("LiveStudio could not start.\n\n" + error.Message, "LiveStudio", MessageBoxButtons.OK, MessageBoxIcon.Error);
            return 1;
        }
    }
}
