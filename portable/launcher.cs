// The whole app as one file. build.js puts the packed app inside this exe. The first start unpacks it to
// %LOCALAPPDATA%\Ring_predict, and every start opens it from there.
using System;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Text.RegularExpressions;
using System.Threading;
using System.Windows.Forms;

[assembly: AssemblyTitle("Ring predictor")]
[assembly: AssemblyProduct("Ring predictor")]
[assembly: System.Runtime.Versioning.TargetFramework(".NETFramework,Version=v4.7.2")]      // from this version on .NET unzips with its fast library: seconds instead of most of a minute

static class Launcher
{
    const string App = "Ring_predict.exe", Done = "unpacked";      // Done: an empty file written last, so a copy that was cut off halfway is never opened

    [DllImport("user32.dll")] static extern bool AllowSetForegroundWindow(int process);

    [STAThread]
    static int Main(string[] args)
    {
        string all = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "Ring_predict");
        string home = Path.Combine(all, typeof(Launcher).Module.ModuleVersionId.ToString("N"));      // a new name for every build, so versions never mix
        try
        {
            if (Ready(home)) Open(home, args);
            else BehindNote(() => { Unpack(all, home); Open(home, args); });
            return 0;
        }
        catch (Exception e)
        {
            MessageBox.Show("Ring predictor couldn't be opened.\n\n" + e.Message, "Ring predictor", MessageBoxButtons.OK, MessageBoxIcon.Error);
            return 1;
        }
    }

    static bool Ready(string home) { return File.Exists(Path.Combine(home, Done)) && File.Exists(Path.Combine(home, App)); }

    static void Unpack(string all, string home)
    {
        using (var turn = new Mutex(false, "Ring_predict-unpack"))
        {
            try { turn.WaitOne(); } catch (AbandonedMutexException) { }
            try
            {
                if (Ready(home)) return;                                       // clicked twice: the other start has just done it
                if (Directory.Exists(home)) Directory.Delete(home, true);
                using (var data = typeof(Launcher).Assembly.GetManifestResourceStream("app"))
                using (var zip = new ZipArchive(data)) zip.ExtractToDirectory(home);
                File.WriteAllText(Path.Combine(home, Done), "");
                foreach (string old in Directory.GetDirectories(all).Where(d => d != home && Regex.IsMatch(Path.GetFileName(d), "^[0-9a-f]{32}$")))
                    try { File.Delete(Path.Combine(old, App)); Directory.Delete(old, true); }      // Windows won't delete the exe of a version that is still open, so that one stays whole
                    catch (IOException) { }
                    catch (UnauthorizedAccessException) { }
            }
            finally { turn.ReleaseMutex(); }
        }
    }

    static void Open(string home, string[] args)
    {
        var start = new ProcessStartInfo(Path.Combine(home, App), string.Join(" ", args.Select(a => '"' + a + '"'))) { WorkingDirectory = home, UseShellExecute = false };
        using (var app = Process.Start(start))
        {
            AllowSetForegroundWindow(app.Id);                                  // its window comes to the front, as if it had been opened directly
            for (int i = 0; i < 200 && !app.HasExited && app.MainWindowHandle == IntPtr.Zero; i++) { Thread.Sleep(100); app.Refresh(); }
            if (app.HasExited && app.ExitCode != 0) throw new Exception("It closed right after starting, with code 0x" + app.ExitCode.ToString("X8") + ".");
        }
    }

    // A small window while it unpacks, so the first start doesn't look as if nothing happened
    static void BehindNote(Action work)
    {
        Exception problem = null;
        using (var note = new Form { Text = "Ring predictor", FormBorderStyle = FormBorderStyle.None, StartPosition = FormStartPosition.CenterScreen, ClientSize = new Size(440, 120), BackColor = ColorTranslator.FromHtml("#ffd801"), Padding = new Padding(2) })
        {
            note.Controls.Add(new Label { Text = "OPENING RING PREDICTOR\nThe first time takes a few seconds", Dock = DockStyle.Fill, TextAlign = ContentAlignment.MiddleCenter, Font = new Font("Consolas", 12), ForeColor = ColorTranslator.FromHtml("#ffd801"), BackColor = ColorTranslator.FromHtml("#060606") });
            var hand = new Thread(() =>
            {
                try { work(); } catch (Exception e) { problem = e; }
                try { note.BeginInvoke(new Action(note.Close)); } catch (InvalidOperationException) { }      // closed by hand already
            });
            note.Shown += delegate { hand.Start(); };
            Application.Run(note);
            hand.Join();
        }
        if (problem != null) throw problem;
    }
}
