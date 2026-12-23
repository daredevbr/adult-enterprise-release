// SPDX-License-Identifier: GPL-3.0-only
using System;
using System.Collections.Generic;
using System.Globalization;
using System.Text;
using System.Web.Script.Serialization;
using static AdultEnterprise.Setup.Check;

namespace AdultEnterprise.Setup
{
    internal sealed class Map : Dictionary<string, object>
    {
        internal object Get(string key, object fallback = null)
        {
            object value;
            return TryGetValue(key, out value) ? value : fallback;
        }
    }

    // The desktop framework's WCF JSON reader accepts malformed numbers,
    // control bytes and trailing commas. Use the same data-only grammar for
    // journals and definitions. Reject duplicates before binding a schema.
    internal sealed class Json
    {
        const int MaxDepth = 64;
        readonly string source;
        int pos;

        Json(byte[] bytes)
        {
            Require(bytes != null && bytes.Length > 0, "invalid_json");
            int bom = bytes.Length >= 3 && bytes[0] == 0xef && bytes[1] == 0xbb && bytes[2] == 0xbf ? 3 : 0;
            try { source = Files.Utf8.GetString(bytes, bom, bytes.Length - bom); }
            catch (DecoderFallbackException) { throw new Failure("invalid_json"); }
        }

        internal static string Encode(object value)
        {
            return new JavaScriptSerializer().Serialize(value);
        }

        internal static Map Object(byte[] bytes)
        {
            var reader = new Json(bytes);
            var map = reader.Value(0) as Map;
            reader.Space();
            Require(map != null && reader.pos == reader.source.Length, "invalid_json");
            return map;
        }

        char Next { get { return pos < source.Length ? source[pos] : '\0'; } }

        void Space()
        {
            while (Next == ' ' || Next == '\t' || Next == '\r' || Next == '\n') ++pos;
        }

        bool Take(char c)
        {
            if (Next != c) return false;
            ++pos;
            return true;
        }

        object Value(int depth)
        {
            Require(depth < MaxDepth, "invalid_json");
            Space();
            switch (Next)
            {
                case '{':
                    ++pos;
                    Space();
                    var map = new Map();
                    if (Take('}')) return map;
                    do
                    {
                        Space();
                        string name = Quoted();
                        Require(!map.ContainsKey(name), "ambiguous_id");
                        Space();
                        Require(Take(':'), "invalid_json");
                        map.Add(name, Value(depth + 1));
                        Space();
                    } while (Take(','));
                    Require(Take('}'), "invalid_json");
                    return map;
                case '[':
                    ++pos;
                    Space();
                    var rows = new List<object>();
                    if (Take(']')) return rows;
                    do
                    {
                        rows.Add(Value(depth + 1));
                        Space();
                    } while (Take(','));
                    Require(Take(']'), "invalid_json");
                    return rows;
                case '"': return Quoted();
                case 'n': Literal("null"); return null;
                case 't': Literal("true"); return true;
                case 'f': Literal("false"); return false;
                default: return Number();
            }
        }

        void Literal(string word)
        {
            foreach (char c in word) Require(Take(c), "invalid_json");
        }

        string Quoted()
        {
            Require(Take('"'), "invalid_json");
            int start = pos;
            StringBuilder text = null;
            while (pos < source.Length)
            {
                char ch = source[pos++];
                Require(ch >= ' ', "invalid_json");
                if (ch == '"')
                {
                    if (text == null) return source.Substring(start, pos - start - 1);
                    return text.Append(source, start, pos - start - 1).ToString();
                }
                if (ch != '\\') continue;
                if (text == null) text = new StringBuilder();
                text.Append(source, start, pos - start - 1);
                if (Take('u'))
                {
                    Require(pos + 4 <= source.Length, "invalid_json");
                    ushort code;
                    Require(UInt16.TryParse(source.Substring(pos, 4), NumberStyles.AllowHexSpecifier,
                                            CultureInfo.InvariantCulture, out code), "invalid_json");
                    text.Append((char)code);
                    pos += 4;
                }
                else
                {
                    int index = "\"\\/bfnrt".IndexOf(Next);
                    Require(index >= 0, "invalid_json");
                    text.Append("\"\\/\b\f\n\r\t"[index]);
                    ++pos;
                }
                start = pos;
            }
            throw new Failure("invalid_json");
        }

        void Digits()
        {
            int start = pos;
            while (Next >= '0' && Next <= '9') ++pos;
            Require(pos > start, "invalid_json");
        }

        object Number()
        {
            int start = pos;
            Take('-');
            if (!Take('0')) Digits();
            bool fraction = Take('.');
            if (fraction) Digits();
            bool exponent = Take('e') || Take('E');
            if (exponent)
            {
                if (!Take('-')) Take('+');
                Digits();
            }
            string value = source.Substring(start, pos - start);
            if (!fraction && !exponent)
            {
                long n;
                Require(Int64.TryParse(value, NumberStyles.AllowLeadingSign, CultureInfo.InvariantCulture, out n),
                        "invalid_json");
                return n;
            }
            double number;
            Require(Double.TryParse(value, NumberStyles.Float, CultureInfo.InvariantCulture, out number) &&
                    !Double.IsInfinity(number) && !Double.IsNaN(number), "invalid_json");
            return number;
        }
    }
}
