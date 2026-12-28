// SPDX-License-Identifier: GPL-3.0-only
#if AE_BASE
using System;
using System.Diagnostics;
using System.IO;
using System.Net;
using System.Security.Cryptography;
using System.Threading;
using static AdultEnterprise.Setup.Check;
using static AdultEnterprise.Setup.Files;

namespace AdultEnterprise.Setup
{
    internal sealed partial class Transaction
    {
        // Same ownership boundary as storage.Store.status(). Preferences or
        // favourites alone are not a library. Any partial pack is off limits.
        bool LibraryPresent()
        {
            string path = content;
            if (phase == "ready" && Moves(prior, Package.Library))
                path = Path.Combine(Locations()[((string)prior[Package.Library]).Substring(0, 1)], Package.Library);
            if (!Exists(path)) return false;
            Require(IsDirectory(path), "unsafe_directory");
            foreach (string part in new[] { "animations", "data", "icons", "sounds", "translations",
                                           "pack-credits", "ae-library.json" })
                if (Exists(Path.Combine(path, part))) return true;
            return false;
        }

        void OfferLibrary(Map view)
        {
            if (view.Get("confirmation") == null || (phase != "ready" && phase != "active")) return;
            bool empty = !LibraryPresent();
            if (!empty && !Equals(view.Get("hasContent"), true) &&
                !(phase == "ready" && Moves(prior, Package.Library))) view["partialLibrary"] = true;
            if (!empty && (phase == "active" || Equals(view.Get("manual"), true))) return;
            string stamp;
            try { stamp = host ?? Player.Host(root); }
            // A missing host must never disable the original rollback action.
            catch (Exception e) when (e is Failure || e is IOException || e is UnauthorizedAccessException) { return; }
            view["needsBase"] = empty;
            view["installConfirmation"] = Hash(Utf8.GetBytes(Json.Encode(new {
                action = "install", change = view["confirmation"], stamp, empty,
                archive = FirstLibrary.ArchiveHash, converter = Build.Converter
            })));
        }

        Map Install(Request request, Action<string> progress)
        {
            request.EmptyConfirmation = null;
            var view = Inspect();
            if (view["blocked"] != null) throw new Failure((string)view["blocked"]);
            Require(request.Confirmation != null && Equals(view.Get("installConfirmation"), request.Confirmation),
                    "confirmation_mismatch");
            bool already = phase == "active" || Equals(view.Get("manual"), true);
            Require(!already || (!request.Copy && request.Base == null), "invalid_arguments");
            Map result = already ? Verify(false, progress) : Adopt(request.Base, request.Copy, progress);
            if (request.Copy || !Equals(view.Get("needsBase"), true) ||
                !Equals(((Map)result["content"]).Get("validation"), "missing")) return result;

            // The install receipt changed. Capture the new, empty destination
            // under the same gates before handing over to the Library process.
            try
            {
                Map next = new Transaction(request.Root).Inspect();
                string key = next.Get("installConfirmation") as string;
                Require(key != null && Equals(next.Get("needsBase"), true) &&
                        (Equals(next["phase"], "active") || Equals(next.Get("manual"), true)) &&
                        (already ? key == request.Confirmation :
                            DirectoryKey() == directories && Player.Host(root) == host &&
                            Hash(Read(journal, 65536, true)) == previous), "confirmation_mismatch");
                request.EmptyConfirmation = key;
                request.Runtime = root;
            }
            catch (Exception e) when (e is Failure || e is IOException || e is UnauthorizedAccessException)
            {
                result["baseError"] = "base_changed";
            }
            return result;
        }
    }

    // Only a pinned, unmodified upstream archive goes into the existing importer.
    // No URLs, commands or executable paths come from a pack or from the target.
    internal static class FirstLibrary
    {
        internal const string Revision = "6d9cf3b0befdf085740cc41373d646406cbf5107";
        const string Url = "https://codeload.github.com/VersuchDrei/OStimNG/zip/" + Revision;
        internal const string ArchiveHash = "b4ee8eecf03edb1f6d8ed189acffda845321257575da87223508c85501cb13e6";
        internal const int ArchiveSize = 110376617;

        internal static void CopyArchive(Stream from, Stream to, Action<string> progress, CancellationToken cancel)
        {
            var clock = Stopwatch.StartNew();
            var block = new byte[128 * 1024];
            int total = 0, last = -1;
            while (true)
            {
                cancel.ThrowIfCancellationRequested();
                Require(clock.Elapsed.TotalMinutes < 15, "base_network");
                int n = from.Read(block, 0, block.Length);
                if (n == 0) break;
                total += n;
                Require(total <= ArchiveSize, "base_integrity");
                to.Write(block, 0, n);
                int percent = (int)(total * 100L / ArchiveSize);
                if (last == percent) continue;
                last = percent;
                progress?.Invoke("base_download/" + percent);
            }
            Require(total == ArchiveSize, "base_incomplete");
        }

        static void Download(string zip, Action<string> progress, CancellationToken cancel)
        {
            progress?.Invoke("base_download/0");
            var get = WebRequest.CreateHttp(Url);
            get.UserAgent = "AdultEnterprisePlayer/" + Build.Version;
            get.AllowAutoRedirect = false;
            get.Timeout = 45000;
            get.ReadWriteTimeout = 30000;
            get.CachePolicy = new System.Net.Cache.RequestCachePolicy(System.Net.Cache.RequestCacheLevel.NoCacheNoStore);
            using (cancel.Register(get.Abort))
            {
                try
                {
                    using (var response = (HttpWebResponse)get.GetResponse())
                    {
                        Require(response.StatusCode == HttpStatusCode.OK, "base_network");
                        Require(response.ContentLength == -1 || response.ContentLength == ArchiveSize, "base_integrity");
                        using (var input = response.GetResponseStream())
                        using (var output = new FileStream(zip, FileMode.CreateNew, FileAccess.Write, FileShare.None))
                            CopyArchive(input, output, progress, cancel);
                    }
                }
                catch (WebException e)
                {
                    e.Response?.Dispose();
                    cancel.ThrowIfCancellationRequested();
                    throw new Failure("base_network");
                }
            }
        }

        internal static void VerifyFile(Stream source, string pin)
        {
            using (var sha = SHA256.Create())
                Require(BitConverter.ToString(sha.ComputeHash(source)).Replace("-", "").ToLowerInvariant() == pin,
                        "base_integrity");
        }

        internal static void Recheck(Request request)
        {
            var check = Transaction.Run(new Request { Operation = "inspect", Root = request.Root });
            if (check["blocked"] != null) throw new Failure((string)check["blocked"]);
            Require(request.EmptyConfirmation != null &&
                    Equals(check.Get("installConfirmation"), request.EmptyConfirmation) &&
                    Equals(check.Get("needsBase"), true), "base_changed");
        }

        internal static Map Complete(Request request, Map result, Action<string> progress, CancellationToken cancel)
        {
            try
            {
                return Convert(request, progress, cancel);
            }
            catch (Exception e)
            {
                // The ASI already has its own valid receipt. A second run can
                // retry the base without removing or installing the ASI again.
                result["baseError"] = cancel.IsCancellationRequested ? "base_cancelled" :
                    e is IOException || e is UnauthorizedAccessException ? "base_io" :
                    e is Failure ? e.Message : "base_convert";
                return result;
            }
        }

        internal static Map ApplyBase(Func<Map> apply, Action recheck)
        {
            try { return apply(); }
            catch (Failure e) when (e.Message == "base_busy")
            {
                recheck();
                return apply();
            }
        }

        static Map Convert(Request request, Action<string> progress, CancellationToken cancel)
        {
            using (var import = new LibraryImporter())
            {
                progress?.Invoke("base_inspect");
                string token = import.Inspect(request);
                Recheck(request);
                Download(import.Zip, progress, cancel);
                progress?.Invoke("base_hash");
                Map summary;
                using (var file = File.Open(import.Zip, FileMode.Open, FileAccess.Read, FileShare.Read))
                {
                    VerifyFile(file, ArchiveHash);
                    Recheck(request);
                    cancel.ThrowIfCancellationRequested();
                    progress?.Invoke("base_convert");
                    summary = ApplyBase(() => import.Apply(request, token), () => {
                        progress?.Invoke("base_retry");
                        // The failed process has exited. Keep the verified ZIP
                        // locked and revalidate both transactions from scratch.
                        Thread.Sleep(1000);
                        cancel.ThrowIfCancellationRequested();
                        Recheck(request);
                        Require(import.Inspect(request) == token, "base_changed");
                        progress?.Invoke("base_convert");
                    });
                }
                progress?.Invoke("base_verify");
                var checkedResult = Transaction.Run(new Request { Operation = "verify", Root = request.Root, Full = true });
                var catalog = checkedResult.Get("content") as Map;
                Require(catalog != null && Equals(catalog.Get("validation"), "catalog") &&
                        Equals(catalog.Get("gestures"), true) &&
                        summary.Get("floor") is long floor && floor > 0 &&
                        summary.Get("clips") is long clips && clips == System.Convert.ToInt64(catalog["clips"]) &&
                        summary.Get("scenes") is long scenes && scenes == System.Convert.ToInt64(catalog["definitions"]),
                        "base_verify");
                checkedResult["baseRevision"] = Revision;
                return checkedResult;
            }
        }
    }
}
#endif
