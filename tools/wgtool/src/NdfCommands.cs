using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using moddingSuite.BL.Ndf;
using moddingSuite.Model.Ndfbin;
using moddingSuite.Model.Ndfbin.Types;

namespace WgTool
{
    internal static class NdfCommands
    {
        public static int NdfClasses(string[] a)
        {
            CommandLine.Need(a, 1, "ndf-classes SOURCE [SUBSTRING]");
            var ndf = GameFiles.ReadNdf(a[0]);
            string filter = a.Length > 1 ? a[1] : null;

            foreach (var c in ndf.Classes.Where(c => CommandLine.Matches(c.Name, filter)).OrderBy(c => c.Name, StringComparer.Ordinal))
                Console.WriteLine($"{c.Instances.Count,6}  {c.Name}");
            return 0;
        }

        public static int NdfDump(string[] a)
        {
            var opts = CommandLine.ParseOpts(a, out var pos, "--class");
            CommandLine.Need(pos, 1, "ndf-dump SOURCE [OUT_FILE] [--class SUBSTRING]");
            var ndf = GameFiles.ReadNdf(pos[0]);
            opts.TryGetValue("--class", out var classFilter);

            using var w = pos.Count > 1 ? new StreamWriter(pos[1], false, new UTF8Encoding(false)) : new StreamWriter(Console.OpenStandardOutput());
            var fmt = new NdfFormatter(w);
            int n = 0;
            foreach (var inst in ndf.Instances.Where(i => CommandLine.Matches(i.Class.Name, classFilter)))
            {
                fmt.WriteInstance(inst, depth: 0);
                w.WriteLine();
                n++;
            }
            w.Flush();
            if (pos.Count > 1) Console.Error.WriteLine($"dumped {n} instances to {pos[1]}");
            return 0;
        }

        public static int NdfShow(string[] a)
        {
            var opts = CommandLine.ParseOpts(a, out var pos, "--depth");
            CommandLine.Need(pos, 2, "ndf-show SOURCE INSTANCE_ID [--depth N]");
            var ndf = GameFiles.ReadNdf(pos[0]);
            uint id = uint.Parse(pos[1]);
            int depth = opts.TryGetValue("--depth", out var d) ? int.Parse(d) : 2;

            var inst = ndf.Instances.FirstOrDefault(i => i.Id == id)
                       ?? throw new UsageException($"No instance with id {id}.");
            using var w = new StreamWriter(Console.OpenStandardOutput());
            new NdfFormatter(w).WriteInstance(inst, depth);
            return 0;
        }

        public static int NdfScript(string[] a)
        {
            CommandLine.Need(a, 2, "ndf-script SOURCE OUT_FILE");
            var ndf = GameFiles.ReadNdf(a[0]);
            var bytes = new NdfTextWriter().CreateNdfScript(ndf);
            var text = NdfTextWriter.NdfTextEncoding.GetString(bytes);
            File.WriteAllText(a[1], text, new UTF8Encoding(false));
            Console.Error.WriteLine($"wrote {a[1]}");
            return 0;
        }

        public static int NdfCheck(string[] a)
        {
            CommandLine.Need(a, 1, "ndf-check SOURCE");
            var raw = GameFiles.ReadSource(a[0]);
            var reader = new NdfbinReader();
            var ndf = reader.Read(raw);
            bool compressed = ndf.Header.IsCompressedBody;

            var original = reader.GetUncompressedNdfbinary(raw);
            var rewritten = new NdfbinWriter().Write(ndf, false);
            var reparsed = reader.Read(rewritten);

            Console.WriteLine($"compressed body : {compressed}");
            Console.WriteLine($"classes         : {ndf.Classes.Count}");
            Console.WriteLine($"instances       : {ndf.Instances.Count}  (reparsed {reparsed.Instances.Count})");
            Console.WriteLine($"strings         : {ndf.Strings.Count}  (reparsed {reparsed.Strings.Count})");

            // The decompressed copy keeps the "compressed" flag (header offset 0xC); an uncompressed write clears it.
            const int CompressionFlagOffset = 0xC;
            var origCmp = (byte[])original.Clone();
            if (origCmp.Length > CompressionFlagOffset + 4)
                Array.Clear(origCmp, CompressionFlagOffset, 4);

            bool identical = origCmp.AsSpan().SequenceEqual(rewritten);
            Console.WriteLine($"byte-identical  : {identical}  (original {original.Length} bytes, rewritten {rewritten.Length} bytes; compression flag ignored)");

            bool ok = identical;
            if (!identical)
            {
                int i = 0, n = Math.Min(origCmp.Length, rewritten.Length);
                while (i < n && origCmp[i] == rewritten[i]) i++;
                Console.WriteLine($"first difference at offset 0x{i:X}");

                // Byte layout can legitimately differ (e.g. table ordering); compare content instead.
                ok = InstanceSignature(ndf).SequenceEqual(InstanceSignature(reparsed));
                Console.WriteLine($"same content    : {ok}");
            }

            if (compressed)
            {
                var recompressed = new NdfbinWriter().Write(ndf, true);
                var roundTrip = reader.GetUncompressedNdfbinary(recompressed);
                if (roundTrip.Length > CompressionFlagOffset + 4)
                    Array.Clear(roundTrip, CompressionFlagOffset, 4);
                bool compOk = roundTrip.AsSpan().SequenceEqual(rewritten);
                Console.WriteLine($"compressed write: {(compOk ? "decompresses to the uncompressed write" : "MISMATCH")}  ({raw.Length} -> {recompressed.Length} bytes on disk)");
                ok &= compOk;
            }

            Console.WriteLine(ok ? "RESULT: OK" : "RESULT: FAILED");
            return ok ? 0 : 2;
        }

        public static int NdfSet(string[] a)
        {
            CommandLine.Need(a, 3, "ndf-set SOURCE OUT.ndfbin ID.Prop=VALUE [ID.Prop=VALUE ...]");
            var raw = GameFiles.ReadSource(a[0]);
            var ndf = new NdfbinReader().Read(raw);

            foreach (var edit in a.Skip(2))
                Console.WriteLine(NdfEditor.Apply(ndf, edit));

            var output = new NdfbinWriter().Write(ndf, ndf.Header.IsCompressedBody);
            new NdfbinReader().Read(output); // sanity: must parse back
            File.WriteAllBytes(a[1], output);
            Console.Error.WriteLine($"wrote {output.Length} bytes to {a[1]}");
            return 0;
        }

        private static IEnumerable<string> InstanceSignature(NdfBinary ndf)
        {
            foreach (var inst in ndf.Instances.OrderBy(i => i.Id))
            {
                var sb = new StringBuilder();
                sb.Append(inst.Id).Append(' ').Append(inst.Class.Name);
                foreach (var pv in inst.PropertyValues.OrderBy(p => p.Property.Id))
                {
                    if (pv.Value == null || pv.Value.Type == NdfType.Unset) continue;
                    sb.Append('|').Append(pv.Property.Name).Append('=');
                    try { sb.Append(Convert.ToHexString(pv.Value.GetBytes() ?? Array.Empty<byte>())); }
                    catch (Exception e) { sb.Append("<" + e.GetType().Name + ">"); }
                }
                yield return sb.ToString();
            }
        }
    }
}
