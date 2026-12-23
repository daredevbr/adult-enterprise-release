// SPDX-License-Identifier: GPL-3.0-only
using System;
using System.Collections.Generic;
using System.IO;
using System.Reflection;
using System.Text.RegularExpressions;
using System.Threading;
using static AdultEnterprise.Setup.Check;
using static AdultEnterprise.Setup.Files;

namespace AdultEnterprise.Setup
{
    internal static class Package
    {
        internal const string Provider = "AdultEnterprise.asi", Manifest = "AdultEnterprise.manifest.json";
        internal const string Former = "OStimGTA.asi", Library = "AdultEnterprise";

        internal static byte[] Extract(string name, string expected)
        {
            using (var stream = Assembly.GetExecutingAssembly().GetManifestResourceStream(name))
            {
                Require(stream != null, "package_mismatch");
                byte[] bytes = Bytes(stream, BinaryLimit);
                Require(Hash(bytes) == expected, "package_mismatch");
                return bytes;
            }
        }

        internal static Map Identity()
        {
            Extract(Provider, Build.Module);
            Extract(Manifest, Build.Manifest);
            return new Map { {"provider", "Adult Enterprise"}, {"version", Build.Version}, {"abi", 2},
                {"sha256", Build.Module}, {"manifestSha256", Build.Manifest}, {"sdkSha256", Build.Header},
                {"onlygramAbi", 1}, {"onlygramSdkSha256", Build.Phone},
                {"isolated", Program.Isolated} };
        }
    }

    internal sealed class Gate : IDisposable
    {
        readonly Mutex gate;

        internal Gate(string name, string error)
        {
            gate = new Mutex(false, name);
            try { Require(gate.WaitOne(0), error); }
            catch (AbandonedMutexException) { /* The journal determines how to recover. */ }
            catch { gate.Dispose(); throw; }
        }

        public void Dispose()
        {
            try { gate.ReleaseMutex(); }
            finally { gate.Dispose(); }
        }
    }

    // Receipt and restoration semantics are shared with tools.ae_handoff.
    internal sealed partial class Transaction
    {
        const string Original = Package.Former, Provider = Package.Provider, Manifest = Package.Manifest;
        static readonly Dictionary<string, string> Archives = new Dictionary<string, string>
        {
            {Original, "original.bin"}, {Provider, "provider.bin"}, {Manifest, "manifest.bin"}
        };
        readonly string root, mods, history, journal, content, source;
        string previous, phase, id;
        readonly Dictionary<string, string> hashes = new Dictionary<string, string>();

        Transaction(string path)
        {
            root = Root(path);
            mods = Path.Combine(Extended(root), "mods");
            history = Path.Combine(Extended(root), "AdultEnterprise.backup");
            journal = Path.Combine(history, "active.json");
            content = Path.Combine(mods, Package.Library);
            source = Path.Combine(mods, "OStimGTA");
            if (Exists(history)) Require(IsDirectory(history), "unsafe_directory");
        }

        internal static Map Run(Request request, Action<string> progress = null)
        {
            var tx = new Transaction(request.Root);
            request.CheckedRoot = tx.root;
            string key = Hash(Utf8.GetBytes(tx.root.ToUpperInvariant()));

            string selected = Path.GetFullPath(request.Root).TrimEnd('\\');
            using (Player.Guard(selected))
            using (Names.Equals(selected, tx.root) ? null : Player.Guard(tx.root))
            using (Player.Guard(selected, true))
            using (Names.Equals(selected, tx.root) ? null : Player.Guard(tx.root, true))

            using (new Gate(@"Local\AdultEnterprise.Setup." + key, "busy"))
            {

                if (request.Operation == "adopt" || request.Operation == "rollback") tx.Confirm(request);

                switch (request.Operation)
                {
                    case "inspect": return tx.Inspect();
                    case "adopt": return tx.Adopt(request.Base, request.Copy, progress);
                    case "verify": return tx.Verify(request.Full, progress);
                    case "rollback": return tx.Rollback();
                    default: throw new Failure("invalid_arguments");
                }
            }
        }

        string Target(string name) { return Path.Combine(mods, name); }
        string Archive(string name) { return Path.Combine(history, id, Archives[name]); }
        string Current(string name) { return Hash(Read(Target(name), owned: true)); }

        string Consumer()
        {
            string wi = Path.Combine(Extended(root), "WorkIssues.backup");
            if (Exists(wi))
            {
                Require(IsDirectory(wi), "unsafe_directory");
                if (Exists(Path.Combine(wi, "active.json")) || Exists(Path.Combine(wi, "pending.json")))
                    return "managed_by_wi";
            }
            if (Exists(Target("WorkIssues.asi"))) return "consumer_installed";
            string tmht = Target("TMHT");
            if (Exists(tmht))
            {
                Require(IsDirectory(tmht), "unsafe_directory");
                if (Exists(Path.Combine(tmht, "install.json"))) return "managed_by_tmht";
            }
            return Exists(Target("TMHT.asi")) ? "tmht_installed" : null;
        }

        void Exclusive()
        {
            Require(Names.Equals(Root(root), root), "unsafe_directory");

            Require(DirectoryKey() == directories, "confirmation_mismatch");
            if (host != null) Require(Player.Host(root) == host, "confirmation_mismatch");

            Stopped(root);
            string blocker = Consumer();
            if (blocker != null) throw new Failure(blocker);
        }

        void Unique(long formerSize, long providerSize)
        {
            foreach (string path in Directory.EnumerateFileSystemEntries(mods))
            {
                string name = Path.GetFileName(path);
                if (!Names.Equals(Path.GetExtension(path), ".asi") ||
                    Names.Equals(name, Original) || Names.Equals(name, Provider) || !IsFile(path)) continue;
                long size = new FileInfo(path).Length;
                if (size == formerSize || size == providerSize)
                {
                    string actual = Hash(Read(path));
                    Require(actual != hashes[Original] && actual != hashes[Provider], "duplicate_provider");
                }
            }
        }

        void Unique()
        {
            Unique(hashes[Original] == null ? -1 : new FileInfo(Archive(Original)).Length,
                   new FileInfo(Archive(Provider)).Length);
        }

        void Load()
        {
            byte[] bytes = Read(journal, 65536, true);
            Require(bytes != null, "no_transaction");
            previous = Hash(bytes);
            try
            {
                Map receipt = Json.Object(bytes);
                id = receipt.Get("id") as string;
                phase = receipt.Get("phase") as string;
                var entries = receipt.Get("sha256") as Map;
                Require(Equals(receipt.Get("schema"), 1L) && receipt.Count == 4 &&
                        Regex.IsMatch(id ?? "", @"\A[0-9a-f]{32}\z") &&
                        (phase == "active" || phase == "staging" || phase == "restoring") &&
                        entries != null && entries.Count == Archives.Count, "invalid_transaction");
                foreach (string name in Archives.Keys)
                {
                    object value;
                    Require(entries.TryGetValue(name, out value) &&
                            ((name == Original && value == null) ||
                             (value is string && Regex.IsMatch((string)value, @"\A[0-9a-f]{64}\z"))),
                            "invalid_transaction");
                    hashes[name] = (string)value;
                }
            }
            catch (Failure) { throw new Failure("invalid_transaction"); }
            Require(hashes[Provider] == Build.Module && hashes[Manifest] == Build.Manifest, "different_build");
            DirectoryChain(Path.Combine(history, id));
            foreach (string name in Archives.Keys)
                Require(Hash(Read(Archive(name), owned: true)) == hashes[name], "damaged_backup");
        }

        byte[] Receipt(string label)
        {
            return Utf8.GetBytes(Json.Encode(new { schema = 1, id, phase = label, sha256 = hashes }));
        }

        void Save(string label)
        {
            byte[] bytes = Receipt(label);
            Write(journal, bytes, previous);
            phase = label;
            previous = Hash(bytes);
        }

        bool HasCatalogFolders()
        {
            if (!Exists(content)) return false;
            Require(IsDirectory(content), "unsafe_directory");
            return Exists(Path.Combine(content,"data")) || Exists(Path.Combine(content,"animations"));
        }

        Map Inspect()
        {
            if (Exists(journal)) Load();
            else phase = "ready";
            string blocked = Consumer();
            if (blocked == null && phase == "ready" && (Exists(Target(Provider)) || Exists(Target(Manifest))))
                blocked = "unknown_owner";
            var info = new Map { {"phase", phase}, {"blocked", blocked},
                {"originalSha256", phase == "ready" ? Current(Original) : hashes[Original]},
                {"hasContent", HasCatalogFolders()}, {"canCopy", !Exists(content) && IsDirectory(source)} };

            InspectPlayer(info);

            return info;
        }

        Map Adopt(string authorized, bool copyContent, Action<string> progress)
        {
            Exclusive();
            Require(!Exists(journal), "pending_transaction");
            Require(!Exists(Target(Provider)) && !Exists(Target(Manifest)), "unknown_owner");
            byte[] original = Read(Target(Original), owned: true);
            Require(Hash(original) == authorized, "base_mismatch");
            byte[] provider = Package.Extract(Provider, Build.Module);
            byte[] manifest = Package.Extract(Manifest, Build.Manifest);
            hashes[Original] = authorized;
            hashes[Provider] = Build.Module;
            hashes[Manifest] = Build.Manifest;
            long formerSize = original == null ? -1 : original.Length;
            Unique(formerSize, provider.Length);
            Action recheck = () =>
            {
                Exclusive();
                Require(!Exists(journal) && Current(Original) == authorized &&
                        !Exists(Target(Provider)) && !Exists(Target(Manifest)), "changed_during_staging");
                Unique(formerSize, provider.Length);
            };
            EnsureDirectory(history);
            if (copyContent) Library.Import(source, content, history, progress, recheck);
            if (HasCatalogFolders()) Library.Assess(content, false, progress);
            progress?.Invoke("Checking backups…");
            id = Guid.NewGuid().ToString("N");
            EnsureDirectory(Path.Combine(history, id));
            if (original != null) Write(Archive(Original), original);
            Write(Archive(Provider), provider);
            Write(Archive(Manifest), manifest);
            recheck();
            Save("staging");
            Load();
            try
            {
                Write(Target(Original), null, authorized);
                Write(Target(Manifest), manifest);
                Write(Target(Provider), provider);
                Save("active");
                return Verify(false, progress);
            }
            catch
            {
                try { Rollback(); }
                catch (Exception) { throw new Failure("recovery_required"); }
                throw;
            }
        }

        Map Verify(bool full, Action<string> progress)
        {
            Load();

            Player.Host(root);

            Require(phase == "active", "recovery_required");
            Unique();
            Require(Current(Original) == null && Current(Provider) == hashes[Provider] &&
                    Current(Manifest) == hashes[Manifest], "unexpected_file");
            var library = HasCatalogFolders() ? Library.Assess(content, full, progress)
                                          : new Map { {"validation", "missing"} };
            if (full)
            {
                Require(Names.Equals(Root(root), root) && Hash(Read(journal, 65536, true)) == previous &&
                        Current(Original) == null && Current(Provider) == hashes[Provider] &&
                        Current(Manifest) == hashes[Manifest], "changed_during_verification");
                Unique();
            }
            return new Map { {"phase", phase}, {"sha256", hashes[Provider]}, {"content", library} };
        }

        void CheckRestored(string path)
        {
            // The Python writer sorts keys. Compare the receipt fields instead
            // of requiring the same key order after a late interruption.
            var receipt = Json.Object(Read(path, 65536, true));
            var entries = receipt.Get("sha256") as Map;
            Require(receipt.Count == 4 && Equals(receipt.Get("schema"), 1L) &&
                    Equals(receipt.Get("id"), id) && Equals(receipt.Get("phase"), "restored") &&
                    entries != null && entries.Count == Archives.Count, "unexpected_file");
            foreach (string name in Archives.Keys)
                Require(entries.ContainsKey(name) && Equals(entries[name], hashes[name]), "unexpected_file");
        }

        Map Rollback()
        {

            host = null; // A missing VISE installation must not prevent recovery.
            string confirmed = previous;

            Exclusive();
            Load();

            Require(previous == confirmed, "confirmation_mismatch");

            Unique();
            var current = new Dictionary<string, string>();
            foreach (string name in Archives.Keys)
            {
                current[name] = Current(name);
                Require(current[name] == null || current[name] == hashes[name], "unexpected_file");
            }
            string restored = Path.Combine(history, id, "restored.json");
            byte[] marker = Receipt("restored");
            if (Exists(restored)) CheckRestored(restored);
            Exclusive();
            Save("restoring");
            Write(Target(Provider), null, current[Provider]);
            Write(Target(Manifest), null, current[Manifest]);
            byte[] original = Read(Archive(Original), owned: true);
            Require(Hash(original) == hashes[Original], "damaged_backup");
            if (current[Original] == null && original != null) Write(Target(Original), original);
            Require(Current(Provider) == null && Current(Manifest) == null &&
                    Current(Original) == hashes[Original], "restore_failed");
            if (!Exists(restored)) Write(restored, marker);
            CheckRestored(restored);
            Write(journal, null, previous);
            return new Map { {"phase", "restored"}, {"originalSha256", hashes[Original]} };
        }
    }
}
