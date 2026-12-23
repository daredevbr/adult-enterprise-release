// SPDX-License-Identifier: GPL-3.0-only

using System;
using System.Diagnostics;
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

        // Pin the same VISE bundle as the companion release. No code is loaded.
        static readonly string[,] Required = {
            { "xinput1_4.dll", "08359304fa3d924b9d0a73d32f9c16ebe27b3843f3f2a52a190901f6ac3a843e" },
            { "ViceHook.dll", "04768ef5b5bed125a4563e2d524cb4d3ae990cfa8bcb9552fb3d8cfa2518a68f" },
            { "vise_core.dll", "8e641290aebf516e4e10d52fa46ba48d5a5fdf8c528e8936376d9a52ed12a1e4" },
            { "vise-bundle.json", "e3cdf9c43cc3e041c176c94c3df8eff1ed917888427ce9ec2fb2a6254f7b8723" }
        };
        internal static string Host(string root)
        {
            string runner = Path.Combine(Extended(root), "vodka.exe");
            Require(IsFile(runner) && new FileInfo(runner).Length > 0, "runner_required");
            string stamp = Identity(runner);
            var target = Extended(root);
            string profiles = Path.Combine(target,"profiles");
            Require(IsFile(Path.Combine(target,"vise.ini")) && IsDirectory(profiles) &&
                    IsFile(Path.Combine(profiles,"1.0.2.1.json")), "missing_dependency");
            for (int i = 0; i < Required.GetLength(0); ++i)
            {
                string path = Path.Combine(Extended(root), Required[i,0]);
                Require(IsFile(path), "missing_dependency");
                byte[] bytes = Read(path);
                Require(bytes != null && bytes.Length > 0, "missing_dependency");
                string hash = Hash(bytes);
                Require(hash == Required[i,1], "missing_dependency");
                stamp += hash;
            }
            return stamp;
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

        string DirectoryKey() { return Identity(Extended(root)) + Identity(mods); }

        // A confirmation identifies the inspected operation. It is not a credential
        // or proof of the origin of the prior provider. The user checks that hash.
        void InspectPlayer(Map view)
        {
            view["action"] = view["confirmation"] = null;
            if (view["blocked"] != null) return;
            try
            {
                Stopped(root);
                string library = Path.Combine(Extended(root), "AdultEnterprise.Library");
                if (Exists(library) && (!IsDirectory(library) || Exists(Path.Combine(library,"pending.json"))))
                {
                    view["blocked"] = "library_pending";
                    return;
                }
                bool install = phase == "ready";
                string action = install ? "adopt" : "rollback";
                directories = DirectoryKey();
                host = install ? Player.Host(root) : null;
                var prior = (string)view["originalSha256"];
                if (install)
                {
                    hashes[Original] = prior;
                    hashes[Provider] = Build.Module;
                    Unique(prior == null ? -1 : new FileInfo(Target(Original)).Length,
                           Package.Extract(Provider, Build.Module).Length);
                }
                else Unique();
                var current = new Map();
                foreach (var name in Archives.Keys)
                {
                    string actual = Current(name);
                    if (install) Require(actual == (name == Original ? prior : null), "changed_during_scan");
                    else Require(actual == null || actual == hashes[name], "unexpected_file");
                    current[name] = actual;
                }
                var state = new {
                    action, root = root.ToUpperInvariant(), directories, phase, receipt = previous,
                    module = Build.Module, manifest = Build.Manifest, host, prior, current,
                    library = IsDirectory(content) ? Identity(content) : null,
                    import = Equals(view["canCopy"], true) ? Identity(source) : null
                };
                view["confirmation"] = Hash(Utf8.GetBytes(Json.Encode(state)));
                view["action"] = action;
            }
            catch (Failure ex) when (ex.Message == "running_or_unknown_process" ||
                    ex.Message == "missing_dependency" || ex.Message == "duplicate_provider" ||
                    ex.Message == "unexpected_file")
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
