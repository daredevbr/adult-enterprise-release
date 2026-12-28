// SPDX-License-Identifier: GPL-3.0-only
using System;
using System.Collections.Generic;
using System.IO;
using System.Reflection;
using System.Text.RegularExpressions;
using static AdultEnterprise.Setup.Check;

[assembly: AssemblyTitle("Adult Enterprise")]
[assembly: AssemblyProduct("Adult Enterprise")]

[assembly: AssemblyDescription("Gerenciador portátil • Edição do jogador")]



[assembly: AssemblyVersion(AdultEnterprise.Setup.Build.Version)]
[assembly: System.Runtime.Versioning.TargetFramework(".NETFramework,Version=v4.8")]

namespace AdultEnterprise.Setup
{
    internal sealed class Request
    {
        internal string Operation, Root, Base, Confirmation, CheckedRoot;
        internal bool Full, Copy;
#if AE_BASE
        internal string EmptyConfirmation, Runtime;
#endif

        internal static Request Parse(string[] args)
        {
            var seen = new HashSet<string>();
            var request = new Request { Operation = args[0] };
            bool adoption = request.Operation == "adopt";
#if AE_BASE
            adoption |= request.Operation == "install";
#endif
            Require(adoption || request.Operation == "verify" || request.Operation == "rollback" ||
                    request.Operation == "inspect", "invalid_arguments");
            for (int i = 1; i < args.Length; ++i)
            {
                string key = args[i];
                Require(seen.Add(key), "invalid_arguments");
                switch (key)
                {

                    case "--confirm":
                        Require((adoption || request.Operation == "rollback") && ++i < args.Length &&
                                Regex.IsMatch(args[i], @"\A[0-9a-f]{64}\z"), "invalid_arguments");
                        request.Confirmation = args[i];
                        break;



                    case "--root":
                        Require(++i < args.Length && !args[i].StartsWith("--", StringComparison.Ordinal),
                                "invalid_arguments");
                        request.Root = args[i];
                        break;
                    case "--base-sha256":
                        Require(adoption && ++i < args.Length && Regex.IsMatch(args[i], @"\A[0-9a-fA-F]{64}\z"),
                                "invalid_arguments");
                        request.Base = args[i].ToLowerInvariant();
                        break;
                    case "--copy-content":
                        Require(adoption, "invalid_arguments");
                        request.Copy = true;
                        break;
                    case "--full":
                        Require(request.Operation == "verify", "invalid_arguments");
                        request.Full = true;
                        break;
                    default: throw new Failure("invalid_arguments");
                }
            }
            Require(request.Root != null, "invalid_arguments");

            Require((!adoption && request.Operation != "rollback") || request.Confirmation != null,
                    "confirmation_required");



            return request;
        }
    }

    internal static class Program
    {

        internal const bool Isolated = false;




        internal static string Error(Exception ex)
        {
            if (ex is Failure) return ex.Message;
            if (ex is UnauthorizedAccessException) return "access_denied";
            if (ex is PathTooLongException) return "path_too_long";
            if (ex is IOException) return "io_error";
            return "operation_failed";
        }

        internal static Map Execute(Request request, Action<string> progress = null,
                                    System.Threading.CancellationToken cancel = default)
        {
            var result = Transaction.Run(request, progress);
#if AE_BASE
            // The Library obtains its own AE/WI/TMHT locks. Release the Player's
            // locks first and bind both steps to the destination we just checked.
            if (request.EmptyConfirmation != null)
                return FirstLibrary.Complete(request, result, progress, cancel);
#endif
            return result;
        }

        [STAThread]
        static int Main(string[] args)
        {
            // opt into modern Framework path handling before the first file operation
            AppContext.SetSwitch("Switch.System.IO.UseLegacyPathHandling", false);
            AppContext.SetSwitch("Switch.System.IO.BlockLongPaths", false);
            try
            {
                if (args.Length == 0)
                {
                    Window.Start();
                    return 0;
                }
                if (args.Length == 1 && args[0] == "--help")
                {

                    Console.WriteLine("Adult Enterprise " + Build.Version + "  |  Windows x64  |  LARP / VODKA  |  Jogador / Player");
                    Console.WriteLine("Recomendamos VISE 1.1.0 ou mais recente. Outras versões podem não funcionar.");
                    Console.WriteLine("We recommend VISE 1.1.0 or later. Other versions may not work.");
                    Console.WriteLine("AdultEnterprise-0.6.0-Setup.exe --version");
                    Console.WriteLine("  inspect  --root <pasta/folder>");
#if AE_BASE
                    Console.WriteLine("  install  --root <pasta/folder> --confirm <installConfirmation> [--base-sha256 <hash>] [--copy-content]");
                    Console.WriteLine("    Instalar e baixar a base OStim do GitHub se faltar. Repita com nova leitura para tentar de novo.");
                    Console.WriteLine("    Install and download the OStim base from GitHub if missing. Rescan to retry. 'adopt' stays offline.");
#endif
                    Console.WriteLine("  adopt    --root <pasta/folder> --confirm <confirmation> [--base-sha256 <hash>] [--copy-content]");
                    Console.WriteLine("  verify   --root <pasta/folder> [--full]");
                    Console.WriteLine("  rollback --root <pasta/folder> --confirm <confirmation>");
                    Console.WriteLine("Confira a pasta, a base e a ação em inspect antes de usar confirmation.");
                    Console.WriteLine("Review the folder, previous module and action in inspect before using confirmation.");








                    return 0;
                }
                Map result = args.Length == 1 && args[0] == "--version"
                    ? Package.Identity() : Execute(Request.Parse(args));
                Console.WriteLine(Json.Encode(result));
                return result.Get("baseError") == null ? 0 : 2;
            }
            catch (Exception ex)
            {
                Console.WriteLine(Json.Encode(new { error = Error(ex) }));
                return 1;
            }
        }
    }
}
