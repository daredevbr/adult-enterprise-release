// SPDX-License-Identifier: GPL-3.0-only

using System;
using System.Diagnostics;
using System.Collections.Generic;
using System.Text;
using System.Text.RegularExpressions;
using System.IO;
using static AdultEnterprise.Setup.Check;
using static AdultEnterprise.Setup.Files;

namespace AdultEnterprise.Setup
{
    internal static class Player
    {
        // Match the WI manager. Never start, suspend or kill a process.
        internal static void EnsureStopped(Func<string, Process[]> inventory)
        {
            try
            {
                foreach (string name in new[] { "vodka", "game_scarlett_master", "larp" })
                {
                    Process[] found = inventory(name);
                    foreach (var process in found) process.Dispose();
                    Require(found.Length == 0, "running_or_unknown_process");
                }
            }
            catch (Exception) { throw new Failure("running_or_unknown_process"); }
        }

        static readonly Regex RuntimeName = new Regex(@"\A(?:cnf-)?larp[a-z0-9_.-]*\.exe\z",
            RegexOptions.IgnoreCase | RegexOptions.CultureInvariant);
        static readonly Regex NotRuntime = new Regex(@"setup|launcher|install|crash|updat|helper|gpufixer",
            RegexOptions.IgnoreCase | RegexOptions.CultureInvariant);
        static readonly Regex Device = new Regex(@"\A(con|prn|aux|nul|com[0-9]|lpt[0-9])(\..*)?\z",
            RegexOptions.IgnoreCase | RegexOptions.CultureInvariant);

        internal static void CheckRunners()
        {
            var processes = Process.GetProcesses();
            try
            {
                foreach (var proc in processes)
                {
                    string name;
                    try { name = proc.ProcessName; }
                    catch (InvalidOperationException) when (proc.HasExited) { continue; }
                    Require(!RuntimeName.IsMatch(name + ".exe"), "running_or_unknown_process");
                }
            }
            catch (Exception) { throw new Failure("running_or_unknown_process"); }
            finally { foreach (var proc in processes) proc.Dispose(); }
        }

        static List<string> Runners(string folder)
        {
            var result = new List<string>();
            string path = Extended(folder);
            if (!Exists(path)) return result;
            DirectoryChain(path);
            foreach (string file in Directory.EnumerateFileSystemEntries(path, "*.exe"))
            {
                string name = Path.GetFileName(file);
                if (RuntimeName.IsMatch(name) && !NotRuntime.IsMatch(name)) result.Add(file);
            }
            result.Sort(Names);
            return result;
        }

        internal static string Outer(string root)
        {
            return Names.Equals(Path.GetFileName(root), "bin") ? Path.GetDirectoryName(root) : root;
        }

        static bool Candidate(string folder)
        {
            if (Runners(folder).Count != 0) return true;
            // A lost runtime must not lock the player out of an existing Restore.
            string history = Path.Combine(Extended(folder), "AdultEnterprise.backup");
            return IsDirectory(history) && Exists(Path.Combine(history, "active.json"));
        }

        internal static string Runtime(string selected)
        {
            string outer = Outer(selected);
            Require(outer != null && outer.Length > 3 &&
                    new DriveInfo(Path.GetPathRoot(outer)).DriveType == DriveType.Fixed, "unsafe_directory");
            string bin = Path.Combine(outer, "bin");
            bool direct = Candidate(outer), nested = Candidate(bin);
            Require(!direct || !nested, "ambiguous_runner");
            Require(nested || (direct && Names.Equals(selected, outer)), "runner_required");
            return Canonical(Extended(nested ? bin : outer));
        }

        static string IniText(string path)
        {
            byte[] bytes = Read(path, 256 << 10, true);
            Require(bytes != null, "missing_dependency");
            Require(Array.IndexOf(bytes, (byte)0) < 0, "invalid_config");
            try { return Utf8.GetString(bytes).TrimStart('\ufeff'); }
            catch (DecoderFallbackException) { throw new Failure("invalid_config"); }
        }

        static Dictionary<string, string> Config(string root)
        {
            var config = new Dictionary<string, string>(Names);
            bool active = false, found = false;
            foreach (string raw in IniText(Path.Combine(Extended(root), "vise.ini")).Split('\n'))
            {
                string line = raw.Split(';', '#')[0].Trim(' ', '\r', '\t');
                if (line.Length == 0) continue;
                if (line[0] == '[')
                {
                    Require(line.EndsWith("]"), "invalid_config");
                    string section = line.Substring(1, line.Length - 2).Trim(' ', '\r', '\t');
                    active = Names.Equals(section, "vise");
                    Require(active || Names.Equals(section, "luau") || Names.Equals(section, "dev_bridge") ||
                            line == "[tracer]", "invalid_config");
                    if (active) Require(!found, "invalid_config");
                    found |= active;
                    continue;
                }
                if (!active) continue;
                int cut = line.IndexOf('=');
                Require(cut > 0, "invalid_config");
                string key = line.Substring(0, cut).Trim(' ', '\r', '\t');
                Require(key != "" && !config.ContainsKey(key), "invalid_config");
                config.Add(key, line.Substring(cut + 1).Trim());
            }
            Require(found, "invalid_config");
            return config;
        }

        internal static string Plugins(string root)
        {
            var config = Config(root);
            string name;
            if (!config.TryGetValue("plugins_dir", out name)) name = "plugins";
            string[] parts = name.Replace('/', '\\').Split('\\');
            foreach (string part in parts)
                Require(Regex.IsMatch(part, @"\A[A-Za-z0-9_-][A-Za-z0-9_. -]*\z") &&
                        !part.EndsWith(".") && !part.EndsWith(" ") && !Device.IsMatch(part), "invalid_plugins");
            foreach (string reserved in new[] { "mods", "profiles", "scripts", "AdultEnterprise.backup",
                    "AdultEnterprise.Library", "WorkIssues.backup", "TMHT.backup", "AE-WorkIssues-0.5.0" })
                Require(!Names.Equals(parts[0], reserved), "invalid_plugins");
            string folder = Path.Combine(root, String.Join("\\", parts));
            Require(folder.Length < 150 && Encoding.Default.GetString(Encoding.Default.GetBytes(folder)) == folder,
                    "path_too_long");
            string target = Extended(folder);
            DirectoryChain(target);
            Require(Names.Equals(Canonical(target), folder), "unsafe_directory");
            return target;
        }

        static void CheckConfig(string root)
        {
            var config = Config(root);
            string value;
            foreach (string flag in new[] { "enable_save_blob", "game_ui_phone", "game_ui_text" })
                Require(!config.TryGetValue(flag, out value) || value == "1" || Names.Equals(value, "true"),
                        "invalid_config");
            Require(!config.TryGetValue("game_tick", out value) || Names.Equals(value, "frame"), "invalid_config");
            Require(!config.TryGetValue("profiles_dir", out value) || Names.Equals(value, "profiles"),
                    "invalid_config");
            string lmb = Path.Combine(Extended(Outer(root)), "lmb.toml");
            if (Exists(lmb))
                Require(!Regex.IsMatch(IniText(lmb), @"(?im)^\s*clean_launch\s*=\s*true\b"), "clean_launch");
            Require(!Exists(Path.Combine(Extended(root), "xinput1_4_orig.dll")), "duplicate_bridge");
        }

        // No binary is executed or modified. Check all five entries including the game profile.
        static readonly Dictionary<string, string> Required = new Dictionary<string, string> {
            { "xinput1_4.dll", "3839e56216721ff74a2bb3bf916cc10f41640c7556aa20e382651d76c5fcfc0d" },
            { "ViceHook.dll", "56adbc3049cd710e0d89271b681ff76ac324ab35db83f56a9ba964a218690f17" },
            { "vise_core.dll", "1f0f980ab49d5ff4bcabae4640a5522fea93af3e78b51cf9c56e7c9fad50cbee" },
            { "vise-bundle.json", "d102354842d1d2fe2fad90c002d84e1c9c5a41d40461d48d825fc6c80671a775" },
            { @"profiles\1.0.2.1.json", "4716aff968e8541f5920d983673c901961a6a1db96353110e928ff70d6bdfa22" }
        };

        internal static string Host(string root)
        {
            var runners = Runners(root);
            Require(runners.Count > 0, "runner_required");
            string stamp = "";
            foreach (string exe in runners)
            {
                RequireX64(exe);
                stamp += Identity(exe);
            }
            CheckConfig(root);
            Require(IsDirectory(Path.Combine(Extended(root), "profiles")), "missing_dependency");
            foreach (var pin in Required)
            {
                string path = Path.Combine(Extended(root), pin.Key);
                string hash = Hash(Read(path, 16 << 20, true));
                Require(hash != null, "missing_dependency");
                Require(hash == pin.Value, "wrong_bundle");
                stamp += hash;
            }
            return stamp + Hash(Read(Path.Combine(Extended(root), "vise.ini"), 256 << 10, true));
        }

        internal static Gate Guard(string path, bool tmht = false)
        {
            string key = Hash(Utf8.GetBytes(path.ToUpperInvariant())).ToUpperInvariant();
            return tmht ? new Gate(@"Local\TMHT-" + key, "tmht_busy") :
                          new Gate(@"Local\WorkIssues-" + key, "wi_busy");
        }
    }

    internal sealed partial class Transaction
    {
        string directories, host;

        string DirectoryKey() { return Identity(Extended(root)) + Identity(plugins); }

        // A confirmation identifies the inspected operation. It is not a credential
        // or proof of the origin of the prior provider. The user checks that hash.
        void InspectPlayer(Map view)
        {
            view["action"] = view["confirmation"] = null;
            if (view["blocked"] != null) return;
            try
            {
                Stopped(root);
                bool install = phase == "ready";
                string action = install ? "adopt" : "rollback";
                directories = DirectoryKey();
                host = install ? Player.Host(root) : null;
                var former = (string)view["originalSha256"];
                if (install)
                {
                    prior = Capture();
                    if (Moves(prior, Package.Library)) view["canCopy"] = false;
                    hashes[Original] = former;
                    hashes[Provider] = Build.Module;
                    hashes[Manifest] = Build.Manifest;
                    Unique(former == null ? -1 : new FileInfo(Target(Original)).Length,
                           Package.Extract(Provider, Build.Module).Length);
                }
                else
                {
                    CheckPrevious(false);
                    Unique();
                }
                var current = new Map();
                foreach (var name in Archives.Keys)
                {
                    string actual = Current(name);
                    if (install)
                        Require(actual == (name == Original ? former :
                            prior[name] == null || Moves(prior, name) ? null : hashes[name]), "changed_during_scan");
                    else Require(actual == null || actual == hashes[name], "unexpected_file");
                    current[name] = actual;
                }
                var state = new {
                    action, root = root.ToUpperInvariant(), directories, phase, receipt = previous,
                    module = Build.Module, manifest = Build.Manifest, version = Build.Version, plugins = Relative, host, former, prior, current,
                    library = IsDirectory(content) ? Identity(content) : null,
                    import = Equals(view["canCopy"], true) ? Identity(source) : null
                };
                view["confirmation"] = Hash(Utf8.GetBytes(Json.Encode(state)));
                view["action"] = action;
            }
            catch (Failure ex) when (ex.Message == "running_or_unknown_process" ||
                    ex.Message == "missing_dependency" || ex.Message == "duplicate_provider" ||
                    ex.Message == "unexpected_file" || ex.Message == "wrong_bundle" ||
                    ex.Message == "duplicate_bridge" || ex.Message == "unknown_owner" ||
                    ex.Message == "duplicate_layout" || ex.Message == "alternate_location" ||
                    ex.Message == "clean_launch" || ex.Message == "invalid_config")
            {
                view["blocked"] = ex.Message;
            }
        }

        void Confirm(Request request)
        {
            var view = Inspect();
            if (view["blocked"] != null) throw new Failure((string)view["blocked"]);
            Require(Equals(view["action"], request.Operation),
                    request.Operation == "adopt" ? "pending_transaction" : "no_transaction");
            Require(request.Confirmation != null && Equals(view["confirmation"], request.Confirmation),
                    "confirmation_mismatch");
        }
    }
}
