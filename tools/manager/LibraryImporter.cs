// SPDX-License-Identifier: GPL-3.0-only
#if AE_BASE
using System;
using System.Diagnostics;
using System.IO;
using System.Text.RegularExpressions;
using static AdultEnterprise.Setup.Check;
using static AdultEnterprise.Setup.Files;

namespace AdultEnterprise.Setup
{
    // The same signed-off converter used by the standalone Animation Manager,
    // including its original source cache, history, ownership and recovery rules.
    internal sealed class LibraryImporter : IDisposable
    {
        readonly string work, tool, directoryId;
        readonly FileStream executable;
        internal readonly string Zip;

        internal LibraryImporter()
        {
            work = Path.Combine(Path.GetFullPath(Path.GetTempPath()), "AE-Base-" + Guid.NewGuid().ToString("N"));
            Require(!Exists(Extended(work)), "unsafe_directory");
            Directory.CreateDirectory(work);
            DirectoryChain(Extended(work));
            directoryId = Identity(Extended(work));
            tool = Path.Combine(work, "AE-Animation-Manager.exe");
            Zip = Path.Combine(work, "OStimNG.zip");
            try
            {
                var bytes = Package.Extract("AE.Converter", Build.Converter);
                using (var file = new FileStream(tool, FileMode.CreateNew, FileAccess.Write, FileShare.None))
                    file.Write(bytes, 0, bytes.Length);
                executable = File.Open(tool, FileMode.Open, FileAccess.Read, FileShare.Read);
                FirstLibrary.VerifyFile(executable, Build.Converter);
            }
            catch { Dispose(); throw; }
        }

        void CheckDirectory()
        {
            DirectoryChain(Extended(work));
            Require(Identity(Extended(work)) == directoryId, "unsafe_directory");
        }

        public void Dispose()
        {
            executable?.Dispose();
            try
            {
                CheckDirectory();
                // Never recursively remove an unexpected file or a different directory.
                foreach (string file in new[] { Zip, tool })
                    if (IsFile(Extended(file))) FinalizeWrite(() => File.Delete(file));
                Directory.Delete(work, false);
            }
            catch (Exception e) when (e is IOException || e is UnauthorizedAccessException || e is Failure)
            {
                // A temporary sharing violation must not report a failed library transaction.
            }
        }

        static string Quote(string path)
        {
            Require(Path.IsPathRooted(path) && !path.EndsWith("\\", StringComparison.Ordinal) &&
                    path.IndexOfAny(new[] { '"', '\r', '\n' }) == -1, "unsafe_path");
            return "\"" + path + "\"";
        }

        // This pinned version of the standalone tool emits a sanitized JSON
        // error, localized by the OS. Only known sharing/access failures can
        // trigger the one retry. Never display free-form text from the child.
        internal static string ImportError(string message)
        {
            if (message == null) return "base_convert";
            if (message.StartsWith("Libere pelo menos 2 GB", StringComparison.Ordinal) ||
                message.StartsWith("Free at least 2 GB", StringComparison.Ordinal)) return "base_space";
            if (message.StartsWith("O Windows negou acesso.", StringComparison.Ordinal) ||
                message.StartsWith("Windows denied access.", StringComparison.Ordinal)) return "base_busy";
            if (message.StartsWith("Falha ao acessar arquivos.", StringComparison.Ordinal) ||
                message.StartsWith("File access failed.", StringComparison.Ordinal))
                return Regex.IsMatch(message, @" \((5|32|33)\)\z") ? "base_busy" : "base_io";
            return "base_convert";
        }

        Map Call(string args, string problem)
        {
            CheckDirectory();
            var start = new ProcessStartInfo(tool, args) {
                UseShellExecute = false, WorkingDirectory = work, CreateNoWindow = true,
                RedirectStandardOutput = true, RedirectStandardError = true,
                StandardOutputEncoding = Utf8, StandardErrorEncoding = Utf8
            };
            string windows = Environment.GetFolderPath(Environment.SpecialFolder.Windows);
            start.EnvironmentVariables["PATH"] = Path.Combine(windows, "System32") + ";" + windows;
            start.EnvironmentVariables["PYINSTALLER_RESET_ENVIRONMENT"] = "1";
            start.EnvironmentVariables["OPENBLAS_NUM_THREADS"] = "1";
            using (var process = Process.Start(start))
            {
                Require(process != null, problem);
                var output = process.StandardOutput.ReadToEndAsync();
                var errors = process.StandardError.ReadToEndAsync();
                // Never terminate a child during its journaled commit or rollback.
                process.WaitForExit();
                string json = output.GetAwaiter().GetResult();
                errors.GetAwaiter().GetResult();
                Require(json.Length <= (1 << 20), problem);
                Map reply;
                try { reply = Json.Object(Utf8.GetBytes(json)); }
                catch (Failure) { throw new Failure(problem); }
                if (process.ExitCode == 1 && problem == "base_convert")
                    throw new Failure(ImportError(reply.Get("error") as string));
                Require(process.ExitCode == 0, problem);
                return reply;
            }
        }

        internal string Inspect(Request request)
        {
            var info = Call("--inspect " + Quote(request.Runtime), "base_inspect");
            var dest = info.Get("destination") as Map;
            var pair = dest?.Get("pair") as Map;
            var token = info.Get("confirmation") as string;
            var location = dest?.Get("library") as string;
            Require(Equals(info.Get("status"), "empty") && pair != null && location != null &&
                    Names.Equals(Path.Combine(request.Runtime, location),
                                 Path.Combine(request.CheckedRoot, Package.Library)) &&
                    Equals(pair.Get(Package.Provider), Build.Module) && Equals(pair.Get(Package.Manifest), Build.Manifest) &&
                    Regex.IsMatch(token ?? "", @"\A[0-9a-f]{64}\z"), "base_changed");
            return token;
        }

        internal Map Apply(Request request, string token)
        {
            var info = Call("--apply " + Quote(request.Runtime) + " --confirm-destination " + token +
                            " --base " + Quote(Zip) + " --yes", "base_convert");
            Require(Equals(info.Get("status"), "installed") && info.Get("summary") is Map, "base_verify");
            return (Map)info["summary"];
        }
    }
}
#endif
