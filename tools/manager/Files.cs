// SPDX-License-Identifier: GPL-3.0-only
using Microsoft.Win32.SafeHandles;
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Text;
using System.Threading;
using static AdultEnterprise.Setup.Check;

namespace AdultEnterprise.Setup
{
    internal sealed class Failure : Exception
    {
        internal Failure(string code) : base(code) { }
    }

    internal static class Check
    {
        internal static void Require(bool condition, string code)
        {
            if (!condition) throw new Failure(code);
        }
    }

    // The chosen copy is the only writable root. All names are constants or
    // single, validated directory entries. No user-supplied relative paths.
    internal static class Files
    {
        internal const int BinaryLimit = 128 << 20;
        internal static readonly StringComparer Names = StringComparer.OrdinalIgnoreCase;
        internal static readonly UTF8Encoding Utf8 = new UTF8Encoding(false, true);
        const uint OpenExisting = 3, BackupSemantics = 0x02000000, OpenReparse = 0x00200000;

        [StructLayout(LayoutKind.Sequential)]
        struct AttributeTag { internal uint Attributes, Tag; }


        [StructLayout(LayoutKind.Sequential)]
        struct FileInfoByHandle
        {
            internal uint Attributes;
            internal System.Runtime.InteropServices.ComTypes.FILETIME Created, Accessed, Modified;
            internal uint Serial, SizeHigh, SizeLow, Links, IndexHigh, IndexLow;
        }

        [DllImport("kernel32.dll", SetLastError = true)]
        static extern bool GetFileInformationByHandle(SafeFileHandle file, out FileInfoByHandle data);

        internal static string Identity(string path)
        {
            using (var handle = AttributesHandle(path))
            {
                FileInfoByHandle info;
                Require(GetFileInformationByHandle(handle, out info), "unsafe_path");
                return String.Format("{0:x8}{1:x8}{2:x8}", info.Serial, info.IndexHigh, info.IndexLow);
            }
        }

        [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
        static extern SafeFileHandle CreateFile(string name, uint access, uint share, IntPtr security,
                                               uint mode, uint flags, IntPtr template);

        [DllImport("kernel32.dll", SetLastError = true)]
        static extern bool GetFileInformationByHandleEx(SafeFileHandle file, int kind,
                                                        out AttributeTag data, int size);

        [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
        static extern uint GetFinalPathNameByHandle(SafeFileHandle file, StringBuilder path, uint size, uint flags);

        static SafeFileHandle AttributesHandle(string path)
        {
            var handle = CreateFile(path, 0, 7, IntPtr.Zero, OpenExisting,
                                    BackupSemantics | OpenReparse, IntPtr.Zero);
            if (handle.IsInvalid)
            {
                handle.Dispose();
                throw new Failure("unsafe_path");
            }
            return handle;
        }

        // Called only on a normalized local drive path. Users cannot supply
        // device names, alternate streams or an extended namespace as input.
        internal static string Extended(string path)
        {
            Require(path.Length >= 3 && path[1] == ':' && path[2] == '\\' && path.IndexOf(':', 2) < 0,
                    "unsafe_directory");
            return @"\\?\" + path;
        }

        static void RequireCloudTag(string path)
        {
            using (var handle = AttributesHandle(path))
            {
                // A cloud placeholder (CLOUD to CLOUD_F) has no target path.
                // Reject every other reparse tag, including junctions and symlinks.
                AttributeTag tag;
                Require(GetFileInformationByHandleEx(handle, 9, out tag, 8) &&
                        (tag.Tag & 0xffff0fffu) == 0x9000001au, "unsafe_path");
            }
        }

        internal static FileAttributes? Attributes(string path)
        {
            try
            {
                FileAttributes flags = File.GetAttributes(path);
                if ((flags & FileAttributes.ReparsePoint) != 0) RequireCloudTag(path);
                Require((flags & FileAttributes.Device) == 0, "unsafe_path");
                return flags;
            }
            catch (FileNotFoundException) { return null; }
            catch (DirectoryNotFoundException) { return null; }
        }

        internal static bool Exists(string path) { return Attributes(path).HasValue; }

        internal static bool IsDirectory(string path)
        {
            return (Attributes(path) & FileAttributes.Directory) == FileAttributes.Directory;
        }

        internal static bool IsFile(string path)
        {
            return (Attributes(path) & FileAttributes.Directory) == 0;
        }

        internal static void DirectoryChain(string path)
        {
            var chain = new Stack<string>();
            for (var dir = new DirectoryInfo(path); dir != null; dir = dir.Parent) chain.Push(dir.FullName);
            foreach (string part in chain) Require(IsDirectory(part), "unsafe_directory");
        }

        internal static string Canonical(string path)
        {
            using (var handle = AttributesHandle(path))
            {
                var buffer = new StringBuilder(32768);
                uint length = GetFinalPathNameByHandle(handle, buffer, (uint)buffer.Capacity, 0);
                Require(length > 0 && length < buffer.Capacity, "unsafe_path");
                string name = buffer.ToString();
                Require(name.StartsWith(@"\\?\", StringComparison.Ordinal) && name.Length > 6 && name[5] == ':',
                        "unsafe_path");
                return name.Substring(4);
            }
        }



















        internal static string Root(string input)
        {
            Require(!String.IsNullOrWhiteSpace(input) && input.Length > 3 &&
                    input[1] == ':' && (input[2] == '\\' || input[2] == '/') &&
                    input.IndexOf(':', 2) == -1, "unsafe_directory");
            string root = Path.GetFullPath(input).TrimEnd('\\');
            Require(root.Length > 3, "unsafe_directory");



            DirectoryChain(Extended(root));
            root = Canonical(Extended(root)); // includes 8.3 aliases and substituted drives



            string folder = Extended(root);
            DirectoryChain(folder);




            return Player.Runtime(root);




        }

        internal static void Stopped(string root)
        {

            Player.EnsureStopped(Process.GetProcessesByName);
            Player.CheckRunners();


















        }

        internal static byte[] Bytes(Stream stream, int limit)
        {
            Require(stream.Length <= limit, "invalid_layout");
            byte[] data = new byte[(int)stream.Length];
            int done = 0;
            while (done < data.Length)
            {
                int n = stream.Read(data, done, data.Length - done);
                Require(n > 0, "short_read");
                done += n;
            }
            Require(stream.ReadByte() == -1, "changed_during_scan");
            return data;
        }

        internal static byte[] Read(string path, int limit = BinaryLimit, bool owned = false)
        {
            if (!Exists(path)) return null;
            Require(IsFile(path), "unsafe_path");
            using (var stream = File.OpenRead(path))
            {

                if (owned)
                {
                    FileInfoByHandle info;
                    Require(GetFileInformationByHandle(stream.SafeFileHandle, out info) && info.Links == 1,
                            "unsafe_path");
                }

                return Bytes(stream, limit);
            }
        }


        // Inspect only the PE header. Loading the image would run untrusted code.
        internal static void RequireX64(string path)
        {
            Require(IsFile(path), "runner_required");
            using (var stream = File.OpenRead(path))
            using (var reader = new BinaryReader(stream))
            {
                FileInfoByHandle info;
                Require(GetFileInformationByHandle(stream.SafeFileHandle, out info) && info.Links == 1,
                        "unsafe_path");
                Require(stream.Length >= 64 && reader.ReadUInt16() == 0x5a4d, "runner_required");
                stream.Position = 60;
                long offset = reader.ReadUInt32();
                Require(offset >= 64 && offset <= stream.Length - 24, "runner_required");
                stream.Position = offset;
                Require(reader.ReadUInt32() == 0x4550 && reader.ReadUInt16() == 0x8664, "runner_required");
            }
        }


        internal static string Hash(byte[] bytes)
        {
            if (bytes == null) return null;
            using (var sha = SHA256.Create())
                return BitConverter.ToString(sha.ComputeHash(bytes)).Replace("-", "").ToLowerInvariant();
        }

        internal static void EnsureDirectory(string path)
        {
            DirectoryChain(Path.GetDirectoryName(path));
            if (!Exists(path)) Directory.CreateDirectory(path);
            Require(IsDirectory(path), "unsafe_directory");
        }

        // A synchronizer may briefly hold a newly closed file. Never retry
        // a receipt or ownership mismatch. Recheck the destination each time.
        internal static void FinalizeWrite(Action write)
        {
            for (int attempt = 0; ; ++attempt)
            {
                try { write(); return; }
                catch (Exception e) when ((e is IOException || e is UnauthorizedAccessException) &&
                                          (e.HResult == unchecked((int)0x80070020) ||
                                           e.HResult == unchecked((int)0x80070005)) && attempt < 4)
                {
                    Thread.Sleep(40 << attempt);
                }
            }
        }

        // Move never overwrites an unexpected destination. Replace is reserved
        // for a journal whose exact previous bytes are known to this transaction.
        internal static void Write(string target, byte[] bytes, string previous = null)
        {
            string parent = Path.GetDirectoryName(target);
            DirectoryChain(parent);
            string temporary = Path.Combine(parent, Guid.NewGuid().ToString("N") + ".tmp");
            bool created = false;
            try
            {
                if (bytes != null)
                {
                    using (var file = new FileStream(temporary, FileMode.CreateNew, FileAccess.Write, FileShare.None))
                    {
                        created = true;
                        file.Write(bytes, 0, bytes.Length);
                        file.Flush(true);
                    }
                }
                FinalizeWrite(() =>
                {
                    DirectoryChain(parent);
                    Require(Hash(Read(target, owned: true)) == previous, "unexpected_file");
                    if (bytes == null)
                    {
                        if (previous != null) File.Delete(target);
                    }
                    else if (previous == null) File.Move(temporary, target);
                    else File.Replace(temporary, target, null);
                });
                created = false;
            }
            finally
            {
                if (created && IsFile(temporary)) File.Delete(temporary);
            }
        }
    }
}
