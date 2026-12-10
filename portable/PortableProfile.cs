// Local snapshot and settings migration for the Windows portable editor.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Text;
using System.Xml;

internal static class PortableProfile
{
    internal const string Prefix = "NotepadSASPortable-8.9.8-";
    internal const string Suffix = "-data";
    internal const string ExtractionMarker = ".portable-complete";

    internal static void CheckDirectory(string path)
    {
        var current = new DirectoryInfo(Path.GetFullPath(path));
        string drive = current.Root.FullName;
        if (!drive.Equals(@"C:\", StringComparison.OrdinalIgnoreCase) &&
            !drive.Equals(@"D:\", StringComparison.OrdinalIgnoreCase))
            throw new IOException("The portable app needs an ordinary folder on C: or D: " + path);
        while (current != null)
        {
            if (current.Exists && (current.Attributes & FileAttributes.ReparsePoint) != 0)
                throw new IOException("Choose an ordinary folder instead of a linked folder: " + current.FullName);
            current = current.Parent;
        }
    }

    private static void CheckFile(string path)
    {
        CheckDirectory(Path.GetDirectoryName(path));
        if ((File.GetAttributes(path) & FileAttributes.ReparsePoint) != 0)
            throw new IOException("A linked file cannot be copied into the portable profile: " + path);
    }

    private static XmlDocument ReadXml(string path)
    {
        var document = new XmlDocument();
        document.XmlResolver = null;
        document.PreserveWhitespace = true;
        var settings = new XmlReaderSettings { DtdProcessing = DtdProcessing.Prohibit, XmlResolver = null };
        using (var reader = XmlReader.Create(path, settings)) document.Load(reader);
        return document;
    }

    private static XmlElement RequireElement(XmlDocument document, string xpath)
    {
        var element = document.SelectSingleNode(xpath) as XmlElement;
        if (element == null) throw new IOException("Missing portable settings element: " + xpath);
        return element;
    }

    private static void SaveXml(XmlDocument document, string path)
    {
        if (!File.Exists(path))
        {
            using (var stream = new FileStream(path, FileMode.CreateNew)) document.Save(stream);
            return;
        }
        string pending = path + ".pending-" + Guid.NewGuid().ToString("N");
        using (var stream = new FileStream(pending, FileMode.CreateNew)) document.Save(stream);
        File.Replace(pending, path, path + ".before-" + Guid.NewGuid().ToString("N"));
    }

    internal static string PreviousProfile(string root, Version current)
    {
        string best = null;
        var bestVersion = new Version(0, 0);
        foreach (string directory in Directory.GetDirectories(Path.GetDirectoryName(root), Prefix + "*" + Suffix))
        {
            string name = Path.GetFileName(directory);
            Version version;
            if (!name.StartsWith(Prefix, StringComparison.OrdinalIgnoreCase) ||
                !name.EndsWith(Suffix, StringComparison.OrdinalIgnoreCase) ||
                (File.GetAttributes(directory) & FileAttributes.ReparsePoint) != 0 ||
                !Version.TryParse(name.Substring(Prefix.Length, name.Length - Prefix.Length - Suffix.Length), out version) ||
                version.CompareTo(current) >= 0 || version.CompareTo(bestVersion) <= 0 ||
                !File.Exists(Path.Combine(directory, ExtractionMarker))) continue;
            bestVersion = version;
            best = directory;
        }
        return best;
    }

    private static string FileHash(string path)
    {
        using (var stream = File.Open(path, FileMode.Open, FileAccess.Read, FileShare.Read))
            return PortableLauncher.Hash(stream);
    }

    private static void CopyChecked(string source, string target, bool replace)
    {
        CheckFile(source);
        Directory.CreateDirectory(Path.GetDirectoryName(target));
        if (replace && File.Exists(target))
        {
            string pending = target + ".pending-" + Guid.NewGuid().ToString("N");
            CopyChecked(source, pending, false);
            File.Replace(pending, target, target + ".before-" + Guid.NewGuid().ToString("N"));
            return;
        }
        File.Copy(source, target, false);
        if (!FileHash(source).Equals(FileHash(target), StringComparison.Ordinal))
            throw new IOException("The profile copy did not match its source: " + source);
    }

    private static void Snapshot(string source, string target, string relative, List<string> manifest)
    {
        CheckDirectory(source);
        Directory.CreateDirectory(target);
        foreach (string file in Directory.GetFiles(source))
        {
            string name = Path.GetFileName(file);
            string saved = Path.Combine(target, name);
            CopyChecked(file, saved, false);
            manifest.Add(FileHash(saved) + " *" + Path.Combine(relative, name).Replace('\\', '/'));
        }
        foreach (string directory in Directory.GetDirectories(source))
        {
            string name = Path.GetFileName(directory);
            Snapshot(directory, Path.Combine(target, name), Path.Combine(relative, name), manifest);
        }
    }

    private static void ImportTheme(string snapshot, string stage)
    {
        string originalConfig = Path.Combine(snapshot, "config.xml");
        string currentConfig = Path.Combine(stage, "config.xml");
        if (!File.Exists(originalConfig) || !File.Exists(currentConfig)) return;

        var previous = ReadXml(originalConfig);
        var current = ReadXml(currentConfig);
        var oldMode = previous.SelectSingleNode("/NotepadPlus/GUIConfigs/GUIConfig[@name='DarkMode']") as XmlElement;
        if (oldMode != null)
        {
            var configs = RequireElement(current, "/NotepadPlus/GUIConfigs");
            var currentMode = configs.SelectSingleNode("GUIConfig[@name='DarkMode']");
            var migrated = (XmlElement)current.ImportNode(oldMode, true);
            foreach (string property in new[] { "lightThemeName", "darkThemeName" })
            {
                string name = migrated.GetAttribute(property);
                if (name.Length == 0) continue;
                if (Path.GetFileName(name) != name || name.Contains(":"))
                    throw new IOException("A saved theme is not an ordinary file name: " + name);
                string relative = Path.Combine("themes", name);
                string source = Path.Combine(snapshot, relative);
                if (!File.Exists(source)) continue;
                string target = Path.Combine(stage, relative);
                // Keep the new palette when upgrading from the unmodified Notepad++ 8.9.8 theme.
                if (name.Equals("Deep Black.xml", StringComparison.OrdinalIgnoreCase) && File.Exists(target) &&
                    FileHash(source) == "3F88640801A161A9E3DA54B689E9568EB7B4E289862AD4583E000A050B126B0A")
                    continue;
                CopyChecked(source, target, true);
            }
            if (currentMode == null) configs.AppendChild(migrated);
            else configs.ReplaceChild(migrated, currentMode);
        }
        foreach (string preference in new[] { "RememberLastSession", "Backup", "globalOverride" })
        {
            var configs = RequireElement(current, "/NotepadPlus/GUIConfigs");
            string selector = "GUIConfig[@name='" + preference + "']";
            var oldValue = previous.SelectSingleNode("/NotepadPlus/GUIConfigs/" + selector) as XmlElement;
            if (oldValue == null) continue;
            var copy = (XmlElement)current.ImportNode(oldValue, true);
            if (preference == "Backup")
            {
                copy.RemoveAttribute("dir");
                copy.SetAttribute("useCustumDir", "no");
            }
            var existing = configs.SelectSingleNode(selector);
            if (existing == null) configs.AppendChild(copy);
            else configs.ReplaceChild(copy, existing);
        }
        SaveXml(current, currentConfig);
        string styles = Path.Combine(snapshot, "stylers.xml");
        if (File.Exists(styles)) CopyChecked(styles, Path.Combine(stage, "stylers.xml"), true);
    }

    private static void ImportSession(string snapshot, string stage, string destination)
    {
        string original = Path.Combine(snapshot, "session.xml");
        if (!File.Exists(original)) return;
        var session = ReadXml(original);
        var copied = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        foreach (XmlElement tab in session.SelectNodes("/NotepadPlus/Session/mainView/File | /NotepadPlus/Session/subView/File"))
        {
            string reference = tab.GetAttribute("backupFilePath");
            if (String.IsNullOrEmpty(reference)) continue;
            string name = Path.GetFileName(reference);
            if (String.IsNullOrEmpty(name) || name == "." || name == ".." || name.Contains(":"))
                throw new IOException("A recovered document has an invalid backup file name: " + reference);
            string relative = Path.Combine("backup", name);
            string source = Path.Combine(snapshot, relative);
            if (!File.Exists(source))
                throw new IOException("The previous session references a missing recovery file. Open the previous version, save the document if available, and retry: " + reference);
            if (copied.Add(name)) CopyChecked(source, Path.Combine(stage, relative), false);
            tab.SetAttribute("backupFilePath", Path.Combine(destination, relative));
        }
        SaveXml(session, Path.Combine(stage, "session.xml"));
    }

    internal static string Migrate(string previous, string stage, string destination)
    {
        if (previous == null) return null;
        EnsureClosed(previous, "Close the previous SAS portable editor normally before moving its settings.");
        string previousName = Path.GetFileName(previous);
        string previousVersion = previousName.Substring(Prefix.Length, previousName.Length - Prefix.Length - Suffix.Length);
        string archive = Path.Combine(Path.GetDirectoryName(destination), "Backups",
            previousVersion + "-" + DateTime.UtcNow.ToString("yyyyMMdd-HHmmss-fff") + "-" + Guid.NewGuid().ToString("N").Substring(0, 8));
        CheckDirectory(archive);
        string profile = Path.Combine(archive, "profile");
        var manifest = new List<string>();
        Snapshot(previous, profile, "profile", manifest);
        EnsureClosed(previous, "The previous SAS portable editor opened during backup. Close it and retry.");
        manifest.Sort(StringComparer.Ordinal);
        using (var stream = new FileStream(Path.Combine(archive, "SHA256SUMS"), FileMode.CreateNew))
        using (var writer = new StreamWriter(stream, new UTF8Encoding(false)))
            foreach (string row in manifest) writer.WriteLine(row);

        foreach (string relative in new[] { @"plugins\config\SASOutline.ini", "shortcuts.xml" })
        {
            string source = Path.Combine(profile, relative);
            if (File.Exists(source)) CopyChecked(source, Path.Combine(stage, relative), true);
        }
        ImportTheme(profile, stage);
        ImportSession(profile, stage, destination);
        return archive;
    }

    private static void EnsureClosed(string previous, string message)
    {
        using (Process editor = PortableLauncher.FindEditor(previous))
            if (editor != null) throw new IOException(message);
    }

    internal static void OpenOutlineOnRight(string profile)
    {
        string path = Path.Combine(profile, "config.xml");
        if (!File.Exists(path)) return;
        var config = ReadXml(path);
        var settings = RequireElement(config, "/NotepadPlus/GUIConfigs");
        var docking = settings.SelectSingleNode("GUIConfig[@name='DockingManager']") as XmlElement;
        if (docking == null)
        {
            docking = config.CreateElement("GUIConfig");
            docking.SetAttribute("name", "DockingManager");
            settings.AppendChild(docking);
        }
        var outline = docking.SelectSingleNode("PluginDlg[@pluginName='SASOutline.dll' and @id='0']") as XmlElement;
        if (outline != null && outline.GetAttribute("curr") == "1" && outline.GetAttribute("prev") == "1" &&
            outline.GetAttribute("isVisible") == "yes") return;
        if (outline == null)
        {
            outline = config.CreateElement("PluginDlg");
            outline.SetAttribute("pluginName", "SASOutline.dll");
            outline.SetAttribute("id", "0");
            docking.AppendChild(outline);
        }
        outline.SetAttribute("curr", "1");
        outline.SetAttribute("prev", "1");
        outline.SetAttribute("isVisible", "yes");
        SaveXml(config, path);
    }
}
