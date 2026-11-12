using System;
using System.Globalization;
using System.Linq;
using System.Windows.Media.Media3D;
using moddingSuite.Model.Ndfbin;
using moddingSuite.Model.Ndfbin.Types;
using moddingSuite.Model.Ndfbin.Types.AllTypes;

namespace WgTool
{
    /// <summary>
    /// Applies "ID.Property=VALUE" edits to an NdfBinary. The new value is parsed according to the
    /// property's current type, so only properties that already hold a value can be edited.
    /// </summary>
    internal static class NdfEditor
    {
        public static string Apply(NdfBinary ndf, string edit)
        {
            int eq = edit.IndexOf('=');
            int dot = edit.IndexOf('.');
            if (eq < 0 || dot < 0 || dot > eq)
                throw new UsageException($"Bad edit '{edit}'. Expected INSTANCE_ID.Property=VALUE");

            if (!uint.TryParse(edit[..dot], out uint id))
                throw new UsageException($"Bad instance id in '{edit}'.");
            string propName = edit[(dot + 1)..eq];
            string text = edit[(eq + 1)..];

            var inst = ndf.Instances.FirstOrDefault(i => i.Id == id)
                       ?? throw new UsageException($"No instance with id {id}.");
            var pv = inst.PropertyValues.FirstOrDefault(p => p.Property.Name == propName)
                     ?? throw new UsageException($"#{id} {inst.Class.Name} has no property '{propName}'. " +
                                                 $"Properties: {string.Join(", ", inst.Class.Properties.Select(p => p.Name))}");

            var old = pv.Value;
            if (old == null || old.Type == NdfType.Unset || old is NdfNull)
                throw new UsageException($"#{id}.{propName} is unset; editing unset properties isn't supported yet.");

            string before = Describe(old);
            pv.Value = Parse(ndf, old, text, $"#{id}.{propName}");
            return $"#{id} {inst.Class.Name}.{propName}: {before} -> {Describe(pv.Value)}";
        }

        private static NdfValueWrapper Parse(NdfBinary ndf, NdfValueWrapper old, string s, string where)
        {
            var inv = CultureInfo.InvariantCulture;
            try
            {
                switch (old.Type)
                {
                    case NdfType.Boolean: return new NdfBoolean(ParseBool(s));
                    case NdfType.Int8: return new NdfInt8(byte.Parse(s, inv));
                    case NdfType.Int16: return new NdfInt16(short.Parse(s, inv));
                    case NdfType.UInt16: return new NdfUInt16(ushort.Parse(s, inv));
                    case NdfType.Int32: return new NdfInt32(int.Parse(s, inv));
                    case NdfType.UInt32: return new NdfUInt32(uint.Parse(s, inv));
                    case NdfType.Long: return new NdfLong(long.Parse(s, inv));
                    case NdfType.Float32: return new NdfSingle(float.Parse(s, inv));
                    case NdfType.Float64: return new NdfDouble(double.Parse(s, inv));
                    case NdfType.WideString: return new NdfWideString(s);
                    case NdfType.TableString: return new NdfString(InternString(ndf, s));
                    case NdfType.TableStringFile: return new NdfFileNameString(InternString(ndf, s));
                    case NdfType.Vector:
                    {
                        var p = s.Split(',').Select(x => double.Parse(x.Trim(), inv)).ToArray();
                        if (p.Length != 3) throw new FormatException("expected x,y,z");
                        return new NdfVector(new Point3D(p[0], p[1], p[2]));
                    }
                    case NdfType.EugFloat2:
                    {
                        var p = s.Split(',').Select(x => float.Parse(x.Trim(), inv)).ToArray();
                        if (p.Length != 2) throw new FormatException("expected a,b");
                        return new NdfEugFloat2(p[0], p[1]);
                    }
                    case NdfType.EugInt2:
                    {
                        var p = s.Split(',').Select(x => int.Parse(x.Trim(), inv)).ToArray();
                        if (p.Length != 2) throw new FormatException("expected a,b");
                        return new NdfEugInt2(p[0], p[1]);
                    }
                    case NdfType.Color32:
                    {
                        // #AARRGGBB or #RRGGBB
                        var hex = s.TrimStart('#');
                        if (hex.Length == 6) hex = "FF" + hex;
                        if (hex.Length != 8) throw new FormatException("expected #AARRGGBB");
                        uint argb = uint.Parse(hex, NumberStyles.HexNumber, inv);
                        return new NdfColor32(System.Drawing.Color.FromArgb(unchecked((int)argb)));
                    }
                    default:
                        throw new UsageException($"{where}: editing {old.Type} values isn't supported yet.");
                }
            }
            catch (Exception e) when (e is FormatException or OverflowException)
            {
                throw new UsageException($"{where}: can't parse '{s}' as {old.Type} ({e.Message}).");
            }
        }

        private static bool ParseBool(string s) => s.ToLowerInvariant() switch
        {
            "true" or "1" or "yes" => true,
            "false" or "0" or "no" => false,
            _ => throw new FormatException("expected true/false"),
        };

        /// <summary>Reuse an existing string-table entry, or append a new one.</summary>
        private static NdfStringReference InternString(NdfBinary ndf, string s)
        {
            var existing = ndf.Strings.FirstOrDefault(x => x.Value == s);
            if (existing != null) return existing;

            var added = new NdfStringReference { Id = ndf.Strings.Count, Value = s };
            ndf.Strings.Add(added);
            return added;
        }

        private static string Describe(NdfValueWrapper v) => v switch
        {
            NdfFlatValueWrapper f when f.Value is float fl => fl.ToString("R", CultureInfo.InvariantCulture),
            NdfFlatValueWrapper f when f.Value is double d => d.ToString("R", CultureInfo.InvariantCulture),
            _ => v.ToString(),
        };
    }
}
