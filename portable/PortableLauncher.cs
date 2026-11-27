// SAS Outline portable launcher, licensed under GNU GPL v3.
// Extracts into a per-user AppData folder. It never deletes files.
using System;
using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Reflection;
using System.Security.Cryptography;
using System.Text;
using System.Threading;
using System.Windows.Forms;

internal static class PortableLauncher
{
    static readonly string PortableVersion = Assembly.GetExecutingAssembly().GetName().Version.ToString(2);
    static readonly string FolderName = "NotepadSASPortable-8.9.8-" + PortableVersion + "-data";
    const string MarkerName = ".portable-complete";

    static string Hash(Stream stream)
    {
        using (var sha = SHA256.Create())
            return BitConverter.ToString(sha.ComputeHash(stream)).Replace("-", "");
    }

    static Stream Payload()
    {
        var stream = Assembly.GetExecutingAssembly().GetManifestResourceStream("payload.zip");
        if (stream == null) throw new IOException("The embedded application is missing.");
        return stream;
    }

    static void CheckDirectory(string directory)
    {
        var current = new DirectoryInfo(directory);
        while (current != null)
        {
            if (current.Exists && (current.Attributes & FileAttributes.ReparsePoint) != 0)
                throw new IOException("Choose a regular folder instead of a linked folder: " + directory);
            current = current.Parent;
        }
    }

    static string EntryPath(string root, string name)
    {
        if (String.IsNullOrEmpty(name) || name.IndexOf(':') >= 0 || Path.IsPathRooted(name))
            throw new IOException("Invalid archive path.");
        string result = Path.GetFullPath(Path.Combine(root, name.Replace('/', '\\')));
        if (!result.StartsWith(root + Path.DirectorySeparatorChar, StringComparison.OrdinalIgnoreCase))
            throw new IOException("Archive path escapes the portable folder.");
        return result;
    }

    static bool Prepare(string root, string digest)
    {
        CheckDirectory(root);
        if (Directory.Exists(root))
        {
            string marker = Path.Combine(root, MarkerName);
            if (File.Exists(marker) && File.ReadAllText(marker).Trim() == digest &&
                File.Exists(Path.Combine(root, "notepad++.exe")) &&
                File.Exists(Path.Combine(root, "plugins", "SASOutline", "SASOutline.dll")))
                return false;
            throw new IOException("The portable folder already exists but is incomplete or belongs to a different build. " +
                "Move this launcher to a new empty folder and try again. Existing files have been preserved.\r\n\r\n" + root);
        }
        Directory.CreateDirectory(root);
        using (var stream = Payload())
        using (var archive = new ZipArchive(stream, ZipArchiveMode.Read))
        {
            foreach (var entry in archive.Entries)
            {
                string destination = EntryPath(root, entry.FullName);
                bool directory = entry.FullName.EndsWith("/") || entry.FullName.EndsWith("\\");
                string parent = directory ? destination : Path.GetDirectoryName(destination);
                CheckDirectory(parent);
                Directory.CreateDirectory(parent);
                if (directory) continue;
                using (var input = entry.Open())
                using (var output = new FileStream(destination, FileMode.CreateNew, FileAccess.Write, FileShare.None))
                    input.CopyTo(output);
            }
        }
        using (var file = new FileStream(Path.Combine(root, MarkerName), FileMode.CreateNew, FileAccess.Write))
        using (var writer = new StreamWriter(file, Encoding.UTF8)) writer.Write(digest);
        return true;
    }

    // Keep the editable welcome document beside this launcher, even with a warm cache.
    static string EnsureWelcome(string root, string launcherDirectory, out bool created)
    {
        CheckDirectory(launcherDirectory);
        string welcome = Path.Combine(launcherDirectory, "Welcome.sas");
        created = false;
        if (File.Exists(welcome))
        {
            if ((File.GetAttributes(welcome) & FileAttributes.ReparsePoint) != 0)
                throw new IOException("Choose a regular Welcome.sas file instead of a linked file: " + welcome);
            return welcome;
        }
        File.Copy(Path.Combine(root, "Welcome.sas"), welcome, false);
        created = true;
        return welcome;
    }

    // Windows argv quoting: preserve spaces, quotes and trailing backslashes.
    static string Quote(string value)
    {
        var result = new StringBuilder("\"");
        int slashes = 0;
        foreach (char c in value)
        {
            if (c == '\\') { ++slashes; continue; }
            if (c == '"') result.Append('\\', slashes * 2 + 1);
            else result.Append('\\', slashes);
            result.Append(c); slashes = 0;
        }
        result.Append('\\', slashes * 2); result.Append('"');
        return result.ToString();
    }

#if STABLE_LAUNCHER
    // A stable file association can follow newer, separately distributed builds.
    static string FindNewerBuild(string directory, Version current)
    {
        CheckDirectory(directory);
        string best = null;
        Version bestVersion = current;
        const string prefix = "NotepadSASPortable-";
        const string suffix = "-x64.exe";
        foreach (string path in Directory.GetFiles(directory, prefix + "*" + suffix))
        {
            if ((File.GetAttributes(path) & FileAttributes.ReparsePoint) != 0) continue;
            string name = Path.GetFileName(path);
            if (!name.StartsWith(prefix, StringComparison.OrdinalIgnoreCase) ||
                !name.EndsWith(suffix, StringComparison.OrdinalIgnoreCase)) continue;
            Version version;
            string text = name.Substring(prefix.Length, name.Length - prefix.Length - suffix.Length);
            if (!Version.TryParse(text, out version) || version.Build != -1 || version.Revision != -1) continue;
            if (version.CompareTo(bestVersion) > 0) { bestVersion = version; best = path; }
        }
        return best;
    }
#endif

    [STAThread]
    static int Main(string[] args)
    {
        try
        {
            bool extractOnly = args.Length == 1 && args[0] == "--extract-only";
            string callerDirectory = Environment.CurrentDirectory;
#if STABLE_LAUNCHER
            if (!extractOnly)
            {
                string next = FindNewerBuild(Path.GetDirectoryName(Assembly.GetExecutingAssembly().Location), new Version(PortableVersion));
                if (next != null)
                {
                    var forwarded = new StringBuilder();
                    foreach (string arg in args)
                    {
                        string path = Path.GetFullPath(Path.IsPathRooted(arg) ? arg : Path.Combine(callerDirectory, arg));
                        if (forwarded.Length != 0) forwarded.Append(' ');
                        forwarded.Append(Quote(path));
                    }
                    var newer = new ProcessStartInfo(next, forwarded.ToString());
                    newer.WorkingDirectory = callerDirectory;
                    newer.UseShellExecute = false;
                    using (var process = Process.Start(newer)) { process.WaitForExit(); return process.ExitCode; }
                }
            }
#endif
            string localData = Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData);
            if (String.IsNullOrEmpty(localData)) throw new IOException("The local application data folder is unavailable.");
            string root = Path.GetFullPath(Path.Combine(localData, "SAS_Notepad_Outline", FolderName));
            string digest;
            using (var stream = Payload()) digest = Hash(stream);
            string mutexName;
            using (var stream = new MemoryStream(Encoding.UTF8.GetBytes(root.ToUpperInvariant())))
                mutexName = "Local\\SASOutlinePortable-" + Hash(stream);
            string welcome;
            bool firstRun, welcomeCreated, held = false;
            using (var mutex = new Mutex(false, mutexName))
            {
                try
                {
                    try { held = mutex.WaitOne(TimeSpan.FromSeconds(60)); }
                    catch (AbandonedMutexException) { held = true; }
                    if (!held) throw new IOException("Another copy is preparing this portable folder. Try again shortly.");
                    firstRun = Prepare(root, digest);
                    welcome = EnsureWelcome(root, Path.GetDirectoryName(Assembly.GetExecutingAssembly().Location), out welcomeCreated);
                }
                finally { if (held) mutex.ReleaseMutex(); }
            }
            if (extractOnly) return 0;
            var command = new StringBuilder("-multiInst");
            if ((firstRun || welcomeCreated) && args.Length == 0)
                command.Append(" ").Append(Quote(welcome));
            foreach (string arg in args)
            {
                // Launcher arguments are document paths, never Notepad++ switches.
                string path = Path.GetFullPath(Path.IsPathRooted(arg) ? arg : Path.Combine(callerDirectory, arg));
                command.Append(" ").Append(Quote(path));
            }
            var start = new ProcessStartInfo(Path.Combine(root, "notepad++.exe"), command.ToString());
            start.WorkingDirectory = root;
            start.UseShellExecute = false;
            using (var editor = Process.Start(start))
            {
                editor.WaitForExit();
                return editor.ExitCode;
            }
        }
        catch (Exception error)
        {
            if (args.Length == 1 && args[0] == "--extract-only")
                Console.Error.WriteLine(error.Message);
            else MessageBox.Show("포터블 실행을 완료하지 못했습니다.\r\n" +
                "쓰기 가능한 일반 폴더에 EXE를 두고 다시 실행해 주세요.\r\n\r\n" + error.Message,
                "Notepad++ SAS Outline", MessageBoxButtons.OK, MessageBoxIcon.Error);
            return 1;
        }
    }
}
