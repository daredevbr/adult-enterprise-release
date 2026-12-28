// SPDX-License-Identifier: GPL-3.0-only
using System;
using System.Collections.Generic;
using System.IO;
using static AdultEnterprise.Setup.Files;
using static AdultEnterprise.Setup.Check;

namespace AdultEnterprise.Setup
{
    internal static class Library
    {
        static readonly HashSet<string> Extensions = new HashSet<string>(Names)
        {
            ".oanim", ".json", ".txt", ".png", ".jpg", ".jpeg", ".bmp", ".wav", ".dds", ".ogg"
        };

        static IEnumerable<string> Items(string root)
        {
            DirectoryChain(root);
            var folders = new Stack<string>();
            folders.Push(root);
            while (folders.Count != 0)
            {
                string folder = folders.Pop();
                Require(IsDirectory(folder), "unsafe_path");
                foreach (string path in Directory.EnumerateFileSystemEntries(folder))
                {
                    string leaf = Path.GetFileName(path);
                    Require(leaf.Length > 0 && !leaf.EndsWith(".") && !leaf.EndsWith(" ") &&
                            leaf.IndexOf(':') < 0, "unsafe_path");
                    var flags = Attributes(path);
                    Require(flags.HasValue, "changed_during_scan");
                    if ((flags & FileAttributes.Directory) != 0) folders.Push(path);
                    else if (Extensions.Contains(Path.GetExtension(path))) yield return path;
                }
            }
        }

        internal static void Import(string source, string destination, string history, Action<string> progress,
                                    Action recheck)
        {
            Require(IsDirectory(source) && !Exists(destination), "content_conflict");
            Assess(source, false, progress);
            string temp = Path.Combine(history, "library-" + Guid.NewGuid().ToString("N"));
            Require(!Exists(temp), "content_conflict");
            EnsureDirectory(temp);
            var folders = new HashSet<string>(Names) { temp };
            int n = 0;
            foreach (string item in Items(source))
            {
                string relative = item.Substring(source.Length + 1);
                // Only the root file is personal. A nested JSON may define a scene.
                if (Names.Equals(relative, "favorites.json")) continue;
                string parent = temp;
                string[] parts = relative.Split('\\');
                for (int i = 0; i + 1 < parts.Length; ++i)
                {
                    parent = Path.Combine(parent, parts[i]);
                    if (folders.Add(parent)) EnsureDirectory(parent);
                }
                string target = Path.Combine(temp, relative);
                Require(IsDirectory(parent) && IsFile(item), "unsafe_path");
                using (var input = File.OpenRead(item))
                using (var output = new FileStream(target, FileMode.CreateNew, FileAccess.Write, FileShare.None))
                    input.CopyTo(output);
                if (++n % 250 == 0) progress?.Invoke("Copiando dados locais…  " + n);
            }
            Assess(temp, false, progress);
            // This library belongs to the player, even after rollback.
            FinalizeWrite(() =>
            {
                recheck();
                DirectoryChain(temp);
                DirectoryChain(Path.GetDirectoryName(destination));
                Require(!Exists(destination), "content_conflict");
                Directory.Move(temp, destination);
            });
        }

        internal static Map Assess(string root, bool full, Action<string> progress)
        {
            Require(IsDirectory(root), "content_missing");
            progress?.Invoke("Verificando a estrutura da biblioteca…");
            var definitions = new List<string>();
            var clips = new List<string>();
            string scenes = Path.Combine(root, "data", "scenes") + @"\";
            string animations = Path.Combine(root, "animations");
            foreach (string path in Items(root))
            {
                string extension = Path.GetExtension(path);
                if (Names.Equals(extension, ".json") && path.StartsWith(scenes, StringComparison.OrdinalIgnoreCase))
                    definitions.Add(path);
                if (Names.Equals(extension, ".oanim") && Names.Equals(Path.GetDirectoryName(path), animations))
                    clips.Add(path);
            }
            Require(definitions.Count > 0 && clips.Count > 0, "content_incomplete");
            var result = new Map { {"definitions", definitions.Count}, {"clips", clips.Count},
                {"validation", full ? "catalog" : "layout"} };
            if (full)
            {
                var index = new Catalog(animations, clips).Index(definitions, progress);
                result.Add("indexed", index.Count);
                result.Add("gestures", index.Contains("ostim2pstandinghugmf") && index.Contains("ostim2pstandingkissmf"));
            }
            return result;
        }
    }
}
