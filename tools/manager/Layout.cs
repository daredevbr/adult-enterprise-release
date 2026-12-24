// SPDX-License-Identifier: GPL-3.0-only
using System;
using System.Collections.Generic;
using System.IO;
using System.Text.RegularExpressions;
using static AdultEnterprise.Setup.Check;
using static AdultEnterprise.Setup.Files;

namespace AdultEnterprise.Setup
{
    internal sealed partial class Transaction
    {
        const string Preferences = "AdultEnterprise.ini";
        const string PublicClient = "6f0f7aabb7ac7f2c765104a281ffd4593f88e33584456950383ee2abf0382a8d";
        static readonly string[] Components = { Provider, Manifest, Preferences, Package.Library };
        Map prior;
        bool installing;

        string Relative { get { return plugins.Substring(Extended(root).Length + 1); } }

        // Only these three fixed locations can be written. No journal path is used as input.
        Dictionary<string, string> Locations()
        {
            var dirs = new Dictionary<string, string> {
                {"p", plugins}, {"m", Path.Combine(Extended(root), "mods")}
            };
            string outer = Player.Outer(root);
            if (!Names.Equals(outer, root)) dirs["o"] = Path.Combine(Extended(outer), "mods");
            return dirs;
        }

        IEnumerable<string> LoadFolders()
        {
            var places = new HashSet<string>(Locations().Values, Names) {
                Extended(root), Path.Combine(Extended(root), "plugins"), Path.Combine(Extended(root), "compat")
            };
            string local = Environment.GetEnvironmentVariable("LOCALAPPDATA");
            foreach (string path in new[] {
                String.IsNullOrEmpty(local) ? null : Path.Combine(local, "larp", "mods"),
                Environment.GetEnvironmentVariable("LARP_MODS_DIR") })
            {
                if (String.IsNullOrEmpty(path)) continue;
                Require(path.Length > 3 && path[1] == ':' && (path[2] == '\\' || path[2] == '/'), "unsafe_path");
                places.Add(Extended(Path.GetFullPath(path).TrimEnd('\\')));
            }
            foreach (string folder in places)
            {
                if (!Exists(folder)) continue;
                DirectoryChain(folder);
                yield return folder;
            }
        }

        static bool Pending(string folder, string file)
        {
            if (!Exists(folder)) return false;
            Require(IsDirectory(folder), "unsafe_directory");
            return Exists(Path.Combine(folder, file));
        }

        string Dependents()
        {
            bool adding = installing || phase == "ready";
            bool managed = false;
            int clients = 0;
            foreach (string dir in new HashSet<string>(Names) { root, Player.Outer(root) })
            {
                string folder = Extended(dir);
                string pair = Path.Combine(folder, "AE-WorkIssues-0.5.0");
                if (Pending(pair, "pending.json") || Pending(pair, "pair.json")) return "paired_install";
                if (!Names.Equals(dir, root) && Pending(Path.Combine(folder, "AdultEnterprise.backup"), "active.json"))
                    return "different_build";
                if (Pending(Path.Combine(folder, "AdultEnterprise.Library"), "pending.json")) return "library_pending";
                if (Pending(Path.Combine(folder, "TMHT.backup"), "pending.json")) return "managed_by_tmht";
                string wi = Path.Combine(folder, "WorkIssues.backup");
                if (Pending(wi, "pending.json")) return "managed_by_wi";
                if (Pending(wi, "active.json")) managed = true;
            }
            if (managed && !adding) return "managed_by_wi";
            foreach (string folder in LoadFolders())
            {
                if (Pending(Path.Combine(folder, "TMHT"), "install.json")) return "managed_by_tmht";
                if (Exists(Path.Combine(folder, "TMHT.asi"))) return "tmht_installed";
                string client = Path.Combine(folder, "WorkIssues.asi");
                if (!Exists(client)) continue;
                if (!adding || ++clients > 1 || Hash(Read(client, owned: true)) != PublicClient)
                    return "consumer_installed";
            }
            return managed && clients != 1 ? "managed_by_wi" : null;
        }

        void CheckAlternatives()
        {
            var allowed = new HashSet<string>(Locations().Values, Names);
            foreach (string folder in LoadFolders())
            {
                if (!Names.Equals(folder, Extended(root)))
                    Require(!Exists(Path.Combine(folder, "ViceHook.dll")), "duplicate_bridge");
                Require(!Exists(Path.Combine(folder, "OStimGTA.dll")), "duplicate_provider");
                if (Names.Equals(folder, plugins)) continue;
                Require(!Exists(Path.Combine(folder, Original)), "duplicate_provider");
                if (!allowed.Contains(folder))
                    foreach (string name in Components)
                        Require(!Exists(Path.Combine(folder, name)), "alternate_location");
            }
        }

        string InspectItem(string folder, string name)
        {
            string path = Path.Combine(folder, name);
            if (!Exists(path)) return null;
            if (name == Package.Library) Require(IsDirectory(path), "unsafe_directory");
            else
            {
                byte[] bytes = Read(path, name == Preferences ? 1 << 20 : BinaryLimit, true);
                Require(bytes != null, "changed_during_scan");
                if (name != Preferences)
                    Require(Hash(bytes) == (name == Provider ? Build.Module : Build.Manifest), "unknown_owner");
            }
            return Identity(path);
        }

        // Capture ownership before touching a file, including a split install where VISE
        // already moved just the ASI. Never merge two libraries or choose between INIs.
        Map Capture()
        {
            var map = new Map();
            foreach (string name in Components) map[name] = null;
            foreach (var dir in Locations())
            {
                if (!Exists(dir.Value)) continue;
                DirectoryChain(dir.Value);
                foreach (string name in Components)
                {
                    string item = InspectItem(dir.Value, name);
                    if (item == null) continue;
                    Require(map[name] == null, "duplicate_layout");
                    map[name] = dir.Key + Identity(dir.Value) + item;
                }
            }
            if (Moves(map, Preferences) || Moves(map, Package.Library))
                Require(map[Provider] != null || map[Manifest] != null, "alternate_location");
            return map;
        }

        static bool Moves(Map map, string name)
        {
            return map[name] != null && ((string)map[name])[0] != 'p';
        }

        bool Migrating()
        {
            return prior != null && (prior[Provider] != null || prior[Manifest] != null ||
                   Moves(prior, Preferences) || Moves(prior, Package.Library));
        }

        void CheckPrior(Map map)
        {
            Require(map != null && map.Count == Components.Length, "invalid_transaction");
            var dirs = Locations();
            foreach (string name in Components)
            {
                object value;
                Require(map.TryGetValue(name, out value), "invalid_transaction");
                if (value == null) continue;
                string tag = value as string;
                Require(tag != null && Regex.IsMatch(tag, @"\A[pmo][0-9a-f]{48}\z") &&
                        dirs.ContainsKey(tag.Substring(0, 1)), "invalid_transaction");
                string folder = dirs[tag.Substring(0, 1)];
                DirectoryChain(folder);
                Require(Identity(folder) == tag.Substring(1, 24), "confirmation_mismatch");
            }
        }

        void CheckPrevious(bool settled)
        {
            CheckPrior(prior);
            foreach (var dir in Locations())
            {
                if (dir.Key == "p" || !Exists(dir.Value)) continue;
                DirectoryChain(dir.Value);
                foreach (string name in Components)
                {
                    string item = InspectItem(dir.Value, name);
                    if (item == null) continue;
                    Require(!settled && Equals(prior[name], dir.Key + Identity(dir.Value) + item) &&
                            !Exists(Target(name)), "duplicate_layout");
                }
            }
            if (settled) return;
            // Validate the entire return path before moving the first file. An editor
            // may have replaced a migrated INI while the installation was active.
            var original = Locations();
            foreach (string name in Components)
            {
                if (!Moves(prior, name)) continue;
                string tag = (string)prior[name];
                string old = original[tag.Substring(0, 1)];
                string place = Exists(Path.Combine(old, name)) ? old : plugins;
                Require(InspectItem(place, name) == tag.Substring(25), "unexpected_file");
            }
        }

        // Same-volume moves preserve the player's files and support interruption on either
        // side. Restoring a fresh install always leaves the player's own new files untouched.
        void MovePrevious(string name, bool forward)
        {
            if (!Moves(prior, name)) return;
            string tag = (string)prior[name];
            string old = Locations()[tag.Substring(0, 1)];
            string from = forward ? old : plugins, to = forward ? plugins : old;
            string path = Path.Combine(from, name), next = Path.Combine(to, name);
            DirectoryChain(from);
            DirectoryChain(to);
            Require(Identity(old) == tag.Substring(1, 24) && DirectoryKey() == directories, "confirmation_mismatch");
            if (Exists(path))
            {
                Require(!Exists(next) && InspectItem(from, name) == tag.Substring(25), "unexpected_file");
                if (name == Package.Library) Directory.Move(path, next);
                else File.Move(path, next);
            }
            Require(!Exists(path) && InspectItem(to, name) == tag.Substring(25), "unexpected_file");
        }

        void InstallPart(string name, byte[] bytes)
        {
            if (prior[name] == null) Write(Target(name), bytes);
            else MovePrevious(name, true);
            Require(Current(name) == hashes[name], "unexpected_file");
        }

        void RestorePart(string name, string current)
        {
            if (prior[name] == null) Write(Target(name), null, current);
            else
            {
                MovePrevious(name, false);
                if (!Moves(prior, name) && current == null)
                {
                    byte[] bytes = Read(Archive(name), owned: true);
                    Require(Hash(bytes) == hashes[name], "damaged_backup");
                    Write(Target(name), bytes);
                }
            }
        }

        bool Restored(string name)
        {
            return Current(name) == (prior[name] != null && !Moves(prior, name) ? hashes[name] : null);
        }
    }
}
