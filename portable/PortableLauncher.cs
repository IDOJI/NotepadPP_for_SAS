// SAS Outline portable launcher, licensed under GNU GPL v3.
// Extracts into a per-user AppData folder. It never deletes files.
using System;
using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Text;
using System.Threading;
using System.Windows.Forms;

internal static class PortableLauncher
{
    // Keep the release spelling (e.g. 3.01) in the profile path. Numeric
    // assembly versions drop leading zeros and are still used for comparisons.
    static readonly string PortableVersion = GetPortableVersion();

    static string GetPortableVersion()
    {
        Assembly assembly = Assembly.GetExecutingAssembly();
        var info = (AssemblyInformationalVersionAttribute)Attribute.GetCustomAttribute(
            assembly, typeof(AssemblyInformationalVersionAttribute));
        return info == null ? assembly.GetName().Version.ToString(2) : info.InformationalVersion;
    }

    static readonly string FolderName = PortableProfile.Prefix + PortableVersion + PortableProfile.Suffix;

    internal static string Hash(Stream stream)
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

    static string EntryPath(string root, string name)
    {
        if (String.IsNullOrEmpty(name) || name.IndexOf(':') >= 0 || Path.IsPathRooted(name))
            throw new IOException("Invalid archive path.");
        string result = Path.GetFullPath(Path.Combine(root, name.Replace('/', '\\')));
        if (!result.StartsWith(root + Path.DirectorySeparatorChar, StringComparison.OrdinalIgnoreCase))
            throw new IOException("Archive path escapes the portable folder.");
        return result;
    }

    static bool HasOtherBuild(string root, string digest)
    {
        PortableProfile.CheckDirectory(root);
        string marker = Path.Combine(root, PortableProfile.ExtractionMarker);
        if (!File.Exists(marker) || !File.Exists(Path.Combine(root, "notepad++.exe")) ||
            !File.Exists(Path.Combine(root, "plugins", "SASOutline", "SASOutline.dll"))) return false;
        string installedDigest = File.ReadAllText(marker).Trim();
        if (installedDigest.Length != digest.Length || installedDigest == digest) return false;
        foreach (char digit in installedDigest)
            if (!Uri.IsHexDigit(digit)) return false;
        return true;
    }

    static void Prepare(string root, string digest, Version profileVersion)
    {
        PortableProfile.CheckDirectory(root);
        if (Directory.Exists(root))
        {
            string marker = Path.Combine(root, PortableProfile.ExtractionMarker);
            if (File.Exists(marker) && File.ReadAllText(marker).Trim() == digest &&
                File.Exists(Path.Combine(root, "notepad++.exe")) &&
                File.Exists(Path.Combine(root, "plugins", "SASOutline", "SASOutline.dll"))) return;
            throw new IOException("The portable folder already exists but is incomplete or belongs to a different build: " + root);
        }

        string stage = Path.Combine(Path.GetDirectoryName(root), "staging-" + Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(Path.GetDirectoryName(root));
        string previous = PortableProfile.PreviousProfile(root, profileVersion);
        Directory.CreateDirectory(stage);
        using (var stream = Payload())
        using (var archive = new ZipArchive(stream, ZipArchiveMode.Read))
        {
            foreach (var entry in archive.Entries)
            {
                string destination = EntryPath(stage, entry.FullName);
                bool directory = entry.FullName.EndsWith("/") || entry.FullName.EndsWith("\\");
                string parent = directory ? destination : Path.GetDirectoryName(destination);
                PortableProfile.CheckDirectory(parent);
                Directory.CreateDirectory(parent);
                if (directory) continue;
                using (var input = entry.Open())
                using (var output = new FileStream(destination, FileMode.CreateNew, FileAccess.Write, FileShare.None))
                    input.CopyTo(output);
            }
        }
        string backup = PortableProfile.Migrate(previous, stage, root);
        if (backup != null) File.WriteAllText(Path.Combine(stage, ".migrated-from"), backup, Encoding.UTF8);
        using (var file = new FileStream(Path.Combine(stage, PortableProfile.ExtractionMarker), FileMode.CreateNew))
        using (var writer = new StreamWriter(file, Encoding.UTF8)) writer.Write(digest);
        Directory.Move(stage, root);
    }

    // Keep the editable welcome document beside this launcher, even with a warm cache.
    static string EnsureWelcome(string root, string launcherDirectory, out bool created)
    {
        PortableProfile.CheckDirectory(launcherDirectory);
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

    static string TemplateDirectory(string root, string launcherDirectory)
    {
        string bundled = Path.Combine(root, "Templates");
        string personal = Path.Combine(launcherDirectory, "Templates");
        try
        {
            PortableProfile.CheckDirectory(personal);
            if (!Directory.Exists(personal))
            {
                PortableProfile.CheckDirectory(bundled);
                string[] templates = Directory.GetFiles(bundled, "*.sas");
                Directory.CreateDirectory(personal);
                foreach (string template in templates)
                {
                    if ((File.GetAttributes(template) & FileAttributes.ReparsePoint) != 0) continue;
                    File.Copy(template, Path.Combine(personal, Path.GetFileName(template)), false);
                }
            }
            return personal;
        }
        catch (IOException) { return bundled; }
        catch (UnauthorizedAccessException) { return bundled; }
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

    static string DocumentArguments(string[] args, string callerDirectory)
    {
        // Resolve each document before changing the editor's working directory.
        return String.Join(" ", Array.ConvertAll(args, arg =>
            Quote(Path.GetFullPath(Path.Combine(callerDirectory, arg)))));
    }

#if STABLE_LAUNCHER
    // A stable file association can follow newer, separately distributed builds.
    static string FindNewerBuild(string directory, Version current)
    {
        PortableProfile.CheckDirectory(directory);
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

    [StructLayout(LayoutKind.Sequential)]
    struct CopyData
    {
        public IntPtr Tag;
        public int Bytes;
        public IntPtr Text;
    }

    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    static extern IntPtr GetProp(IntPtr window, string name);
    [DllImport("user32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    static extern IntPtr SendMessageTimeout(IntPtr window, uint message, IntPtr wParam,
        ref CopyData data, uint flags, uint timeout, out IntPtr result);
    [DllImport("user32.dll")]
    static extern bool SetForegroundWindow(IntPtr window);
    [DllImport("user32.dll")]
    static extern bool ShowWindowAsync(IntPtr window, int command);
    [DllImport("user32.dll")]
    static extern bool IsIconic(IntPtr window);
    [DllImport("kernel32.dll", SetLastError = true)]
    static extern IntPtr OpenProcess(uint access, bool inherit, int pid);
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    static extern bool QueryFullProcessImageName(IntPtr process, int flags, StringBuilder path, ref int length);
    [DllImport("kernel32.dll")]
    static extern bool CloseHandle(IntPtr handle);

    internal static Process FindEditor(string profile, bool primaryOnly = false)
    {
        string path = Path.Combine(profile, "notepad++.exe");
        Process match = null;
        foreach (var candidate in Process.GetProcessesByName("notepad++"))
        {
            IntPtr handle = OpenProcess(0x1000, false, candidate.Id);
            if (handle != IntPtr.Zero)
            {
                try
                {
                    int length = 32768;
                    var image = new StringBuilder(length);
                    if (match == null && QueryFullProcessImageName(handle, 0, image, ref length) &&
                        image.ToString().Equals(path, StringComparison.OrdinalIgnoreCase) &&
                        (!primaryOnly || GetProp(candidate.MainWindowHandle, "SASOutline.DetachedWorkspace") == IntPtr.Zero))
                        match = candidate;
                }
                finally { CloseHandle(handle); }
            }
            if (!Object.ReferenceEquals(match, candidate)) candidate.Dispose();
        }
        return match;
    }

    static void OpenInEditor(Process editor, bool full, string[] documents)
    {
        var timer = Stopwatch.StartNew();
        IntPtr window = IntPtr.Zero;
        int mode = 0;
        while (!editor.HasExited && timer.Elapsed < TimeSpan.FromSeconds(15))
        {
            editor.Refresh();
            window = editor.MainWindowHandle;
            if (window != IntPtr.Zero) mode = GetProp(window, "SASOutline.PortableWorkspace").ToInt32();
            if (mode != 0) break;
            Thread.Sleep(40);
        }
        if (mode == 0) throw new IOException("The existing editor has not finished starting. Try again shortly.");
        // An Explorer file association supplies paths without a workspace preference.
        bool openInCurrentWorkspace = !full && documents.Length > 0;
        if (!openInCurrentWorkspace && mode != (full ? 2 : 1))
            throw new IOException("Close the current portable editor normally before opening the other workspace mode.");

        if (IsIconic(window)) ShowWindowAsync(window, 9);
        SetForegroundWindow(window);
        foreach (string path in documents)
        {
            IntPtr text = Marshal.StringToHGlobalUni(path);
            try
            {
                var payload = new CopyData { Tag = new IntPtr(0x53415301), Bytes = (path.Length + 1) * 2, Text = text };
                IntPtr opened;
                if (SendMessageTimeout(window, 0x004A, IntPtr.Zero, ref payload, 0x0002, 8000, out opened) == IntPtr.Zero ||
                    opened == IntPtr.Zero)
                    throw new IOException("The portable editor could not open: " + path);
            }
            finally { Marshal.FreeHGlobal(text); }
        }
    }

    [STAThread]
    static int Main(string[] args)
    {
        try
        {
            bool extractOnly = args.Length == 1 && args[0] == "--extract-only";
            bool full = args.Length > 0 && args[0] == "--full";
            string[] paths = args;
            if (full || extractOnly)
            {
                paths = new string[args.Length - 1];
                Array.Copy(args, 1, paths, 0, paths.Length);
            }
            string callerDirectory = Environment.CurrentDirectory;
#if STABLE_LAUNCHER
            if (!extractOnly)
            {
                string next = FindNewerBuild(Path.GetDirectoryName(Assembly.GetExecutingAssembly().Location), new Version(PortableVersion));
                if (next != null)
                {
                    var newer = new ProcessStartInfo(next, (full ? "--full " : "") + DocumentArguments(paths, callerDirectory));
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

            Process editor;
            bool held = false;
            using (var mutex = new Mutex(false, mutexName))
            {
                try
                {
                    try { held = mutex.WaitOne(TimeSpan.FromSeconds(60)); }
                    catch (AbandonedMutexException) { held = true; }
                    if (!held) throw new IOException("Another copy is preparing this portable folder. Try again shortly.");
                    var profileVersion = new Version(PortableVersion);
                    if (HasOtherBuild(root, digest))
                    {
                        // A preview can already have a complete profile at this release number.
                        profileVersion = new Version(profileVersion.Major, profileVersion.Minor, 0);
                        root = Path.Combine(Path.GetDirectoryName(root), PortableProfile.Prefix + PortableVersion + ".0" + PortableProfile.Suffix);
                    }
                    Prepare(root, digest, profileVersion);
                    bool created;
                    string welcome = EnsureWelcome(root, Path.GetDirectoryName(Assembly.GetExecutingAssembly().Location), out created);
                    if (extractOnly) return 0;

                    using (var running = FindEditor(root, primaryOnly: true))
                    {
                        if (running != null)
                        {
                            string[] documents = Array.ConvertAll(paths, path => Path.GetFullPath(Path.Combine(callerDirectory, path)));
                            OpenInEditor(running, full, documents);
                            return 0;
                        }
                    }

                    if (!full) PortableProfile.OpenOutlineOnRight(root);
                    var start = new ProcessStartInfo(Path.Combine(root, "notepad++.exe"),
                        "-multiInst " + DocumentArguments(paths, callerDirectory));
                    start.WorkingDirectory = root;
                    start.UseShellExecute = false;
                    start.EnvironmentVariables["SAS_OUTLINE_PORTABLE_MODE"] = full ? "full" : "minimal";
                    start.EnvironmentVariables["SAS_OUTLINE_PORTABLE_EXAMPLE"] = welcome;
                    start.EnvironmentVariables["SAS_OUTLINE_TEMPLATE_DIR"] = TemplateDirectory(root, Path.GetDirectoryName(welcome));
                    editor = Process.Start(start);
                }
                finally { if (held) mutex.ReleaseMutex(); }
            }
            using (editor)
            {
                editor.WaitForExit();
                return editor.ExitCode;
            }
        }
        catch (Exception error)
        {
            Console.Error.WriteLine(error.Message);
#if !LAUNCHER_TEST
            if (args.Length != 1 || args[0] != "--extract-only")
                MessageBox.Show("포터블 실행을 완료하지 못했습니다.\r\n\r\n" + error.Message,
                    "Notepad++ SAS Outline", MessageBoxButtons.OK, MessageBoxIcon.Error);
#endif
            return 1;
        }
    }
}
