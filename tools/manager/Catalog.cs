// SPDX-License-Identifier: GPL-3.0-only
using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Text;
using static AdultEnterprise.Setup.Files;
using static AdultEnterprise.Setup.Check;

namespace AdultEnterprise.Setup
{
    // Count indexable definitions like tools.ae_catalog. Do not resolve paths
    // supplied by a scene. Only names from the flat inventory can be opened.
    internal sealed class Catalog
    {
        readonly Dictionary<string, string> files = new Dictionary<string, string>(Names);
        readonly HashSet<string> ambiguous = new HashSet<string>(Names);
        readonly Dictionary<string, bool> verified = new Dictionary<string, bool>(Names);
        static readonly char[] Separators = {'/', '\\', ':', '\0'};
        static readonly List<object> Empty = new List<object>();

        internal Catalog(string animations, List<string> clips)
        {
            foreach (string file in clips)
            {
                string name = Path.GetFileNameWithoutExtension(file);
                if (files.ContainsKey(name)) ambiguous.Add(name);
                else files.Add(name, file);
            }
            string manifest = Path.Combine(animations, "manifest.json");
            if (!IsFile(manifest)) return;
            try
            {
                Map data = Json.Object(Read(manifest, 128 << 20));
                var entries = data.Get("animations") as Map ?? data.Get("clips") as Map;
                if (entries == null) return;
                var seen = new HashSet<string>(Names);
                foreach (string name in entries.Keys)
                    if (!seen.Add(name)) ambiguous.Add(name);
            }
            catch (Failure problem) when (problem.Message != "unsafe_path")
            {
                // As in Library.inspect, a missing/invalid manifest is advisory.
                // The clip bytes still have to pass the full binary reader.
            }
        }

        internal HashSet<string> Index(List<string> scenes, Action<string> progress)
        {
            var inventory = new Dictionary<string, string>(Names);
            foreach (string file in scenes)
            {
                string id = Identifier(Path.GetFileNameWithoutExtension(file));
                inventory[id] = inventory.ContainsKey(id) ? null : file;
            }
            var ids = new HashSet<string>(Names);
            int count = 0;
            foreach (var item in inventory)
            {
                if (++count % 100 == 1)
                    progress?.Invoke("Checking scenes and tracks…  " + count + " / " + inventory.Count);
                if (item.Value == null) continue;
                try
                {
                    if (Playable(Json.Object(Read(item.Value, 8 << 20)))) ids.Add(item.Key);
                }
                catch (Failure problem) when (problem.Message != "unsafe_path" &&
                                              problem.Message != "changed_during_scan") { }
            }
            return ids;
        }

        static string Identifier(object value)
        {
            string s = value as string;
            Require(!String.IsNullOrWhiteSpace(s) && s == s.Trim() && !s.EndsWith(".", StringComparison.Ordinal)
                    && s.IndexOfAny(Separators) < 0, "invalid_identifier");
            return s;
        }

        static bool Present(object value)
        {
            return value != null && !Equals(value, "") && !Equals(value, false) &&
                   !Equals(value, 0L) && !Equals(value, 0.0) &&
                   !(value is List<object> list && list.Count == 0) && !(value is Map map && map.Count == 0);
        }

        static void Route(Map row, bool transition)
        {
            if (Present(row.Get("destination"))) Identifier(row["destination"]);
            else if (!transition) return;
            if (transition && Present(row.Get("origin"))) Identifier(row["origin"]);
        }

        static bool Flag(Map row, string key)
        {
            object value = row.Get(key, false);
            Require(value is bool, "invalid_flag");
            return (bool)value;
        }

        static List<object> Array(Map row, string key)
        {
            var items = row.Get(key, Empty) as List<object>;
            Require(items != null, "invalid_array");
            return items;
        }

        static bool Positive(object value)
        {
            return value is long whole ? whole > 0 : value is double fraction && fraction > 0;
        }

        bool Playable(Map scene)
        {
            var actors = Array(scene, "actors");
            var speeds = Array(scene, "speeds");
            if (actors.Count < 1 || actors.Count > 8 || speeds.Count < 1 || speeds.Count > 256) return false;
            Flag(scene, "noRandomSelection");
            Route(scene, Flag(scene, "isTransition") || Present(scene.Get("destination")));
            foreach (object nav in Array(scene, "navigations"))
                if (nav is Map row) Route(row, !Present(row.Get("destination")));
            if (Present(scene.Get("furniture"))) Identifier(scene["furniture"]);
            foreach (object label in Array(scene, "tags"))
                if (!(label is string tag) || String.IsNullOrWhiteSpace(tag) || tag.IndexOf('\0') >= 0) return false;
            foreach (object value in Array(scene, "actions"))
            {
                var action = value as Map;
                if (action == null) return false;
                if (action.Count == 0) continue;
                Identifier(action.Get("type"));
                foreach (string role in new[] { "actor", "target", "performer" })
                    if (action.ContainsKey(role) &&
                        (!(action[role] is long index) || index < 0 || index >= actors.Count)) return false;
            }
            var names = new string[speeds.Count];
            for (int i = 0; i < speeds.Count; ++i)
            {
                if (!(speeds[i] is Map row)) return false;
                names[i] = Identifier(row.Get("animation"));
            }
            bool found = false;
            for (int i = 0; i < speeds.Count; ++i)
            {
                bool complete = Positive(((Map)speeds[i]).Get("playbackSpeed", 1L));
                for (int slot = 0; slot < actors.Count; ++slot)
                {
                    if (!(actors[slot] is Map actor) || !(actor.Get("animationIndex", (long)slot) is long index))
                        return false;
                    string stem = Flag(actor, "singleSpeed") ? names[0] : names[i];
                    complete &= Track(stem, names[0], slot, index < 0 ? slot : index);
                }
                found |= complete;
            }
            return found;
        }

        bool Track(string stem, string first, int slot, long index)
        {
            string suffix = "_" + index.ToString(CultureInfo.InvariantCulture);
            foreach (string key in new[] {stem + suffix, first + suffix, stem + "_" + slot.ToString(CultureInfo.InvariantCulture)})
            {
                if (ambiguous.Contains(key)) return false;
                if (!files.TryGetValue(key, out string file)) continue;
                if (!verified.TryGetValue(key, out bool valid))
                {
                    try { valid = ValidClip(Read(file, 32 << 20)); }
                    catch (Failure e) when (e.Message == "invalid_layout") { valid = false; }
                    catch (DecoderFallbackException) { valid = false; }
                    verified[key] = valid;
                }
                if (valid) return true;
            }
            return false;
        }

        static bool Finite(byte[] data, int offset)
        {
            return (BitConverter.ToUInt32(data, offset) & 0x7f800000) != 0x7f800000;
        }

        // OANM little-endian v1/v2. Check all scalar samples and annotations.
        // Packed bone rotations are opaque, as in tools/ae_catalog/clips.py.
        static bool ValidClip(byte[] b)
        {
            if (b == null || b.Length < 48 || BitConverter.ToUInt32(b, 0) != 0x4d4e414f) return false;
            uint version = BitConverter.ToUInt32(b, 4);
            float duration = BitConverter.ToSingle(b, 12);
            int frames = BitConverter.ToInt32(b, 20);
            int bones = BitConverter.ToUInt16(b, 24), notes = BitConverter.ToUInt16(b, 26);
            if ((version != 1 && version != 2) || !Finite(b, 12) || duration <= 0 ||
                !Finite(b, 16) || BitConverter.ToSingle(b, 16) <= 0 || !Finite(b, 28) ||
                frames < 1 || frames > 36000 || bones > 56 || notes > 8192) return false;
            int scalar = version == 1 ? 28 : 40;
            int row = scalar + 8 * bones;
            int minimum = 48 + 4 * bones + frames * row + 6 * notes;
            if (b.Length < minimum || b.Length > minimum + 1024 * notes) return false;
            ulong slots = 0;
            int offset = 48;
            for (int i = 0; i < bones; ++i, offset += 4)
            {
                int slot = BitConverter.ToInt32(b, offset);
                if (slot < 0 || slot >= 56 || (slots & (1UL << slot)) != 0) return false;
                slots |= 1UL << slot;
            }
            for (int i = 0; i < frames; ++i, offset += row)
                for (int j = offset; j < offset + scalar; j += 4)
                    if (!Finite(b, j)) return false;
            for (int i = 0; i < notes; ++i)
            {
                if (offset + 6 > b.Length) return false;
                float time = BitConverter.ToSingle(b, offset);
                int length = BitConverter.ToUInt16(b, offset + 4);
                offset += 6;
                if (!(time >= 0 && time <= duration) || length > 1024 || offset + length > b.Length) return false;
                Utf8.GetCharCount(b, offset, length);
                offset += length;
            }
            return offset == b.Length;
        }
    }
}
