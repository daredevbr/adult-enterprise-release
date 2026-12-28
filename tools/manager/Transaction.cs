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

    // Both player layouts use schema 2.
    internal sealed partial class Transaction
    {
        const string Original = Package.Former, Provider = Package.Provider, Manifest = Package.Manifest;
        static readonly Dictionary<string, string> Archives = new Dictionary<string, string>
        {
            {Original, "original.bin"}, {Provider, "provider.bin"}, {Manifest, "manifest.bin"}
        };
        readonly string root, plugins, history, journal, content, source;
        string previous, phase, id;
        readonly Dictionary<string, string> hashes = new Dictionary<string, string>();

        Transaction(string path)
        {
            root = Root(path);

            plugins = Player.Plugins(root);



            history = Path.Combine(Extended(root), "AdultEnterprise.backup");
            journal = Path.Combine(history, "active.json");
            content = Path.Combine(plugins, Package.Library);
            source = Path.Combine(plugins, "OStimGTA");
            if (Exists(history)) Require(IsDirectory(history), "unsafe_directory");
        }

        internal static Map Run(Request request, Action<string> progress = null)
        {
            var tx = new Transaction(request.Root);

            request.CheckedRoot = Canonical(tx.plugins);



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
#if AE_BASE
                    case "install": return tx.Install(request, progress);
#endif
                    case "adopt": return tx.Adopt(request.Base, request.Copy, progress);
                    case "verify": return tx.Verify(request.Full, progress);
                    case "rollback": return tx.Rollback();
                    default: throw new Failure("invalid_arguments");
                }
            }
        }

        string Target(string name) { return Path.Combine(plugins, name); }
        string Archive(string name) { return Path.Combine(history, id, Archives[name]); }
        string Current(string name) { return Hash(Read(Target(name), owned: true)); }




























        void Exclusive()
        {
            Require(Names.Equals(Root(root), root), "unsafe_directory");

            Require(Names.Equals(Player.Plugins(root), plugins), "unsafe_directory");
            Require(DirectoryKey() == directories, "confirmation_mismatch");
            if (host != null) Require(Player.Host(root) == host, "confirmation_mismatch");

            Stopped(root);
            string blocker = Dependents();
            if (blocker != null) throw new Failure(blocker);
        }

        void Unique(long formerSize, long providerSize)
        {

            CheckAlternatives();
            foreach (string folder in LoadFolders())
            foreach (string path in Directory.EnumerateFileSystemEntries(folder))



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
                   id == null ? Package.Extract(Provider, Build.Module).Length : new FileInfo(Archive(Provider)).Length);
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

                Require(Equals(receipt.Get("schema"), 2L) && receipt.Count == 8 &&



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

            var layout = Json.Object(bytes);
            Require(Equals(layout.Get("version"), Build.Version), "different_build");
            Require(Equals(layout.Get("plugins"), Relative) && Equals(layout.Get("directories"), DirectoryKey()),
                    "confirmation_mismatch");
            prior = layout.Get("prior") as Map;
            CheckPrior(prior);

            DirectoryChain(Path.Combine(history, id));
            foreach (string name in Archives.Keys)
                Require(Hash(Read(Archive(name), owned: true)) == hashes[name], "damaged_backup");
        }

        byte[] Receipt(string label)
        {

            return Utf8.GetBytes(Json.Encode(new { schema = 2, id, phase = label, sha256 = hashes,
                version = Build.Version, plugins = Relative, directories, prior }));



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
            string blocked = Dependents();




            var info = new Map { {"phase", phase}, {"blocked", blocked},
                {"originalSha256", phase == "ready" ? Current(Original) : hashes[Original]},
                {"hasContent", HasCatalogFolders()}, {"canCopy", !Exists(content) && IsDirectory(source)} };


            info["plugins"] = Relative;
            InspectPlayer(info);
            info["migration"] = Migrating();
            info["manual"] = phase == "ready" && info["blocked"] == null && info["originalSha256"] == null &&
                prior[Provider] != null && prior[Manifest] != null && !Moves(prior, Provider) &&
                !Moves(prior, Manifest) && !Moves(prior, Preferences) && !Moves(prior, Package.Library);
#if AE_BASE
            OfferLibrary(info);
#endif


            return info;
        }

        Map Adopt(string authorized, bool copyContent, Action<string> progress)
        {
            Exclusive();
            Require(!Exists(journal), "pending_transaction");

            Require(Json.Encode(Capture()) == Json.Encode(prior), "changed_during_scan");
            Require(!copyContent || !Moves(prior, Package.Library), "content_conflict");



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
                        Json.Encode(Capture()) == Json.Encode(prior), "changed_during_staging");




                Unique(formerSize, provider.Length);
            };
            EnsureDirectory(history);
            if (copyContent)
            {
                Library.Import(source, content, history, progress, recheck);

                prior[Package.Library] = "p" + Identity(plugins) + Identity(content);

            }
            if (HasCatalogFolders()) Library.Assess(content, false, progress);
            progress?.Invoke("Conferindo as cópias de segurança…");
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

                MovePrevious(Preferences, true);
                MovePrevious(Package.Library, true);
                InstallPart(Manifest, manifest);
                InstallPart(Provider, provider);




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

            bool manual = !Exists(journal);
            if (manual)
            {
                Map view = Inspect();
                if (view["blocked"] != null) throw new Failure((string)view["blocked"]);
                Require(Equals(view["manual"], true), "no_transaction");
            }
            else Load();

            Player.Host(root);
            CheckPrevious(true);

            Require(manual || phase == "active", "recovery_required");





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
            return new Map { {"phase", manual ? "manual" : phase}, {"sha256", hashes[Provider]}, {"content", library} };
        }

        void CheckRestored(string path)
        {

            Require(Hash(Read(path, 65536, true)) == Hash(Receipt("restored")), "unexpected_file");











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

            CheckPrevious(false);

            Save("restoring");

            RestorePart(Provider, current[Provider]);
            RestorePart(Manifest, current[Manifest]);
            MovePrevious(Package.Library, false);
            MovePrevious(Preferences, false);




            byte[] original = Read(Archive(Original), owned: true);
            Require(Hash(original) == hashes[Original], "damaged_backup");
            if (current[Original] == null && original != null) Write(Target(Original), original);

            Require(Restored(Provider) && Restored(Manifest) &&



                    Current(Original) == hashes[Original], "restore_failed");
            if (!Exists(restored)) Write(restored, marker);
            CheckRestored(restored);
            Write(journal, null, previous);
            return new Map { {"phase", "restored"}, {"originalSha256", hashes[Original]} };
        }
    }
}
