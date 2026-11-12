using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using moddingSuite.Model.Ndfbin;
using moddingSuite.Model.Ndfbin.Types;
using moddingSuite.Model.Ndfbin.Types.AllTypes;

namespace WgTool
{
    /// <summary>
    /// Human-readable, grep-friendly rendering of NDF instances.
    ///
    ///   #1234 TUISomething [top]
    ///     PropName (Type) = value
    ///     ListProp (List[3]) =
    ///       [0] (ObjectReference) = -> #55 TUIOther
    ///
    /// References are printed as "-> #id Class" and expanded inline up to the requested depth.
    /// </summary>
    internal sealed class NdfFormatter
    {
        private readonly TextWriter _w;
        private readonly HashSet<uint> _expanding = new();

        public NdfFormatter(TextWriter w) => _w = w;

        public void WriteInstance(NdfObject inst, int depth, int indent = 0)
        {
            string pad = new(' ', indent * 2);
            _w.WriteLine($"{pad}#{inst.Id} {inst.Class.Name}{(inst.IsTopObject ? " [top]" : "")}");

            if (!_expanding.Add(inst.Id))
            {
                _w.WriteLine($"{pad}  (cycle)");
                return;
            }

            foreach (var pv in inst.PropertyValues.OrderBy(p => p.Property.Id))
            {
                if (pv.Value == null || pv.Value.Type == NdfType.Unset || pv.Value is NdfNull)
                    continue;
                WriteValue(pv.Property.Name, pv.Value, depth, indent + 1);
            }

            _expanding.Remove(inst.Id);
        }

        private void WriteValue(string label, NdfValueWrapper v, int depth, int indent)
        {
            string pad = new(' ', indent * 2);

            switch (v)
            {
                case NdfCollection col:
                    _w.WriteLine($"{pad}{label} ({v.Type}[{col.Count}]) =");
                    for (int i = 0; i < col.Count; i++)
                        WriteValue($"[{i}]", col[i].Value, depth, indent + 1);
                    break;

                case NdfMap map:
                    _w.WriteLine($"{pad}{label} (Map) =");
                    WriteValue("key", map.Key.Value, depth, indent + 1);
                    WriteValue("value", ((MapValueHolder)map.Value).Value, depth, indent + 1);
                    break;

                case NdfObjectReference r:
                    var target = r.Instance;
                    string cls = r.Class?.Name ?? "<missing class>";
                    if (target != null && depth > 0 && !target.IsTopObject)
                    {
                        _w.WriteLine($"{pad}{label} (Ref) =");
                        WriteInstance(target, depth - 1, indent + 1);
                    }
                    else
                    {
                        _w.WriteLine($"{pad}{label} (Ref) = -> #{r.InstanceId} {cls}{(target == null ? " <dangling>" : "")}");
                    }
                    break;

                default:
                    _w.WriteLine($"{pad}{label} ({v.Type}) = {Scalar(v)}");
                    break;
            }
        }

        private static string Scalar(NdfValueWrapper v)
        {
            try
            {
                switch (v)
                {
                    case NdfBlob b:
                        return $"<blob {((byte[])b.Value).Length} bytes>";
                    case NdfFlatValueWrapper f when f.Value is float fl:
                        return fl.ToString("R", CultureInfo.InvariantCulture);
                    case NdfFlatValueWrapper f when f.Value is double db:
                        return db.ToString("R", CultureInfo.InvariantCulture);
                    case NdfFlatValueWrapper f when f.Value is string s:
                        return "\"" + s.Replace("\\", "\\\\").Replace("\"", "\\\"") + "\"";
                    case NdfFlatValueWrapper f when f.Value is byte[] bytes:
                        return "0x" + Convert.ToHexString(bytes);
                    default:
                        return v.ToString();
                }
            }
            catch (Exception e)
            {
                return $"<unprintable: {e.GetType().Name}>";
            }
        }
    }
}
