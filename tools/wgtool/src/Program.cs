using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using moddingSuite.BL;
using moddingSuite.BL.Ndf;
using moddingSuite.Model.Edata;
using moddingSuite.Model.Ndfbin;
using moddingSuite.Model.Ndfbin.Types;
using moddingSuite.Model.Ndfbin.Types.AllTypes;

namespace WgTool
{
    internal static class Program
    {
        private const string Usage = @"wgtool - headless Wargame (IrisZoom) data tool built on moddingSuite

A SOURCE is either a loose file path, or PACKAGE.dat::inner\path inside an edat package.

Commands:
  list    PACKAGE.dat [SUBSTRING]           List files in a package (optionally filtered)
  find    DATA_DIR SUBSTRING                Search every .dat under DATA_DIR for matching paths
  extract SOURCE OUT_FILE                   Write a packaged file's raw bytes to disk
  ndf-classes SOURCE [SUBSTRING]            List NDF classes with instance counts
  ndf-dump    SOURCE [OUT_FILE] [--class SUBSTRING]
                                            Dump every NDF instance as readable text
  ndf-show    SOURCE INSTANCE_ID [--depth N]
                                            Show one instance, expanding references N levels (default 2)
  ndf-script  SOURCE OUT_FILE               moddingSuite's NDF script export (may be incomplete)
  ndf-check   SOURCE                        Round-trip test: parse -> write -> parse, compare bytes
  ndf-set     SOURCE OUT.ndfbin ID.Prop=VALUE [ID.Prop=VALUE ...]
                                            Edit values (parsed by the property's current type) and
                                            write a new .ndfbin, compressed like the original
  replace     PACKAGE.dat INNER_PATH NEW_FILE OUT.dat [--force]
                                            Copy PACKAGE to OUT and swap one file inside the copy.
                                            Never modifies PACKAGE itself.
";

        private static int Main(string[] args)
        {
            if (args.Length == 0 || args[0] is "-h" or "--help" or "help")
            {
                Console.Write(Usage);
                return args.Length == 0 ? 1 : 0;
            }

            try
            {
                var rest = args.Skip(1).ToArray();
                switch (args[0])
                {
                    case "list": return List(rest);
                    case "find": return Find(rest);
                    case "extract": return Extract(rest);
                    case "ndf-classes": return NdfClasses(rest);
                    case "ndf-dump": return NdfDump(rest);
                    case "ndf-show": return NdfShow(rest);
                    case "ndf-script": return NdfScript(rest);
                    case "ndf-check": return NdfCheck(rest);
                    case "ndf-set": return NdfSet(rest);
                    case "replace": return Replace(rest);
                    default:
                        Console.Error.WriteLine($"Unknown command '{args[0]}'.\n");
                        Console.Error.Write(Usage);
                        return 1;
                }
            }
            catch (UsageException e)
            {
                Console.Error.WriteLine(e.Message);
                return 1;
            }
        }

        // ---------------------------------------------------------------- package commands

        private static int List(string[] a)
        {
            Need(a, 1, "list PACKAGE.dat [SUBSTRING]");
            var pkg = OpenPackage(a[0]);
            string filter = a.Length > 1 ? a[1] : null;

            foreach (var f in pkg.Files.Where(f => Matches(f.Path, filter)))
                Console.WriteLine($"{f.Size,12}  {f.FileType,-10}  {f.Path}" + (Environment.GetEnvironmentVariable("WGTOOL_OFFSETS") == "1" ? $"  @{f.Offset}" : ""));
            return 0;
        }

        private static int Find(string[] a)
        {
            Need(a, 2, "find DATA_DIR SUBSTRING");
            var dats = Directory.EnumerateFiles(a[0], "*.dat", SearchOption.AllDirectories)
                                .OrderBy(p => p, StringComparer.Ordinal);
            foreach (var dat in dats)
            {
                EdataManager pkg;
                try { pkg = OpenPackage(dat); }
                catch (Exception e) { Console.Error.WriteLine($"skip {dat}: {e.Message}"); continue; }

                foreach (var f in pkg.Files.Where(f => Matches(f.Path, a[1])))
                    Console.WriteLine($"{dat}::{f.Path}  ({f.Size} bytes)");
            }
            return 0;
        }

        private static int Extract(string[] a)
        {
            Need(a, 2, "extract SOURCE OUT_FILE");
            var data = ReadSource(a[0]);
            File.WriteAllBytes(a[1], data);
            Console.Error.WriteLine($"wrote {data.Length} bytes to {a[1]}");
            return 0;
        }

        // ---------------------------------------------------------------- NDF commands

        private static int NdfClasses(string[] a)
        {
            Need(a, 1, "ndf-classes SOURCE [SUBSTRING]");
            var ndf = ReadNdf(a[0]);
            string filter = a.Length > 1 ? a[1] : null;

            foreach (var c in ndf.Classes.Where(c => Matches(c.Name, filter)).OrderBy(c => c.Name, StringComparer.Ordinal))
                Console.WriteLine($"{c.Instances.Count,6}  {c.Name}");
            return 0;
        }

        private static int NdfDump(string[] a)
        {
            var opts = ParseOpts(a, out var pos, "--class");
            Need(pos, 1, "ndf-dump SOURCE [OUT_FILE] [--class SUBSTRING]");
            var ndf = ReadNdf(pos[0]);
            opts.TryGetValue("--class", out var classFilter);

            using var w = pos.Count > 1 ? new StreamWriter(pos[1], false, new UTF8Encoding(false)) : new StreamWriter(Console.OpenStandardOutput());
            var fmt = new NdfFormatter(w);
            int n = 0;
            foreach (var inst in ndf.Instances.Where(i => Matches(i.Class.Name, classFilter)))
            {
                fmt.WriteInstance(inst, depth: 0);
                w.WriteLine();
                n++;
            }
            w.Flush();
            if (pos.Count > 1) Console.Error.WriteLine($"dumped {n} instances to {pos[1]}");
            return 0;
        }

        private static int NdfShow(string[] a)
        {
            var opts = ParseOpts(a, out var pos, "--depth");
            Need(pos, 2, "ndf-show SOURCE INSTANCE_ID [--depth N]");
            var ndf = ReadNdf(pos[0]);
            uint id = uint.Parse(pos[1]);
            int depth = opts.TryGetValue("--depth", out var d) ? int.Parse(d) : 2;

            var inst = ndf.Instances.FirstOrDefault(i => i.Id == id)
                       ?? throw new UsageException($"No instance with id {id}.");
            using var w = new StreamWriter(Console.OpenStandardOutput());
            new NdfFormatter(w).WriteInstance(inst, depth);
            return 0;
        }

        private static int NdfScript(string[] a)
        {
            Need(a, 2, "ndf-script SOURCE OUT_FILE");
            var ndf = ReadNdf(a[0]);
            var bytes = new NdfTextWriter().CreateNdfScript(ndf);
            var text = NdfTextWriter.NdfTextEncoding.GetString(bytes);
            File.WriteAllText(a[1], text, new UTF8Encoding(false));
            Console.Error.WriteLine($"wrote {a[1]}");
            return 0;
        }

        private static int NdfCheck(string[] a)
        {
            Need(a, 1, "ndf-check SOURCE");
            var raw = ReadSource(a[0]);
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

        private static int NdfSet(string[] a)
        {
            Need(a, 3, "ndf-set SOURCE OUT.ndfbin ID.Prop=VALUE [ID.Prop=VALUE ...]");
            var raw = ReadSource(a[0]);
            var ndf = new NdfbinReader().Read(raw);

            foreach (var edit in a.Skip(2))
                Console.WriteLine(NdfEditor.Apply(ndf, edit));

            var output = new NdfbinWriter().Write(ndf, ndf.Header.IsCompressedBody);
            new NdfbinReader().Read(output); // sanity: must parse back
            File.WriteAllBytes(a[1], output);
            Console.Error.WriteLine($"wrote {output.Length} bytes to {a[1]}");
            return 0;
        }

        private static int Replace(string[] a)
        {
            var opts = ParseOpts(a, out var pos);
            bool force = pos.Remove("--force");
            Need(pos, 4, "replace PACKAGE.dat INNER_PATH NEW_FILE OUT.dat [--force]");
            string src = pos[0], inner = pos[1].Replace('/', '\\'), newFile = pos[2], dst = pos[3];

            if (Path.GetFullPath(src) == Path.GetFullPath(dst))
                throw new UsageException("OUT.dat must differ from PACKAGE.dat; wgtool never edits game files in place.");
            if (File.Exists(dst) && !force)
                throw new UsageException($"{dst} exists; pass --force to overwrite it.");
            var content = File.ReadAllBytes(newFile);

            // Validate before copying anything.
            var srcPkg = OpenPackage(src);
            if (!srcPkg.Files.Any(f => string.Equals(f.Path, inner, StringComparison.OrdinalIgnoreCase)))
                throw new UsageException($"'{inner}' not found in {src}");

            File.Copy(src, dst, overwrite: true);
            var pkg = OpenPackage(dst);
            var target = pkg.Files.First(f => string.Equals(f.Path, inner, StringComparison.OrdinalIgnoreCase));
            pkg.ReplaceFile(target, content);

            // Verify: re-open the result; the replaced file must hold the new bytes and every
            // other file must be byte-identical to the source package.
            var check = OpenPackage(dst);
            if (check.Files.Count != srcPkg.Files.Count)
                throw new UsageException($"Verification failed: file count {check.Files.Count} != {srcPkg.Files.Count}.");
            for (int i = 0; i < check.Files.Count; i++)
            {
                var f = check.Files[i];
                var expected = string.Equals(f.Path, inner, StringComparison.OrdinalIgnoreCase)
                    ? content
                    : srcPkg.GetRawData(srcPkg.Files[i]);
                if (f.Path != srcPkg.Files[i].Path || !check.GetRawData(f).AsSpan().SequenceEqual(expected))
                    throw new UsageException($"Verification failed at {f.Path}.");
            }

            Console.Error.WriteLine($"wrote {dst} ({new FileInfo(dst).Length} bytes); {inner} replaced, all {check.Files.Count} files verified");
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

        // ---------------------------------------------------------------- helpers

        private static EdataManager OpenPackage(string path)
        {
            if (!File.Exists(path)) throw new UsageException($"Package not found: {path}");
            var pkg = new EdataManager(path);
            pkg.ParseEdataFile();
            return pkg;
        }

        private static byte[] ReadSource(string spec)
        {
            int sep = spec.IndexOf("::", StringComparison.Ordinal);
            if (sep < 0)
            {
                if (!File.Exists(spec)) throw new UsageException($"File not found: {spec}");
                return File.ReadAllBytes(spec);
            }

            var pkg = OpenPackage(spec[..sep]);
            var inner = spec[(sep + 2)..].Replace('/', '\\');
            var file = pkg.Files.FirstOrDefault(f => string.Equals(f.Path, inner, StringComparison.OrdinalIgnoreCase))
                       ?? throw new UsageException($"'{inner}' not found in {spec[..sep]}");
            return pkg.GetRawData(file);
        }

        private static NdfBinary ReadNdf(string spec) => new NdfbinReader().Read(ReadSource(spec));

        private static bool Matches(string s, string filter) =>
            filter == null || (s != null && s.Contains(filter, StringComparison.OrdinalIgnoreCase));

        private static void Need<T>(IReadOnlyCollection<T> a, int n, string usage)
        {
            if (a.Count < n) throw new UsageException("usage: wgtool " + usage);
        }

        private static Dictionary<string, string> ParseOpts(string[] a, out List<string> positional, params string[] valued)
        {
            var opts = new Dictionary<string, string>();
            positional = new List<string>();
            for (int i = 0; i < a.Length; i++)
            {
                if (valued.Contains(a[i]))
                {
                    if (i + 1 >= a.Length) throw new UsageException($"{a[i]} needs a value");
                    opts[a[i]] = a[++i];
                }
                else positional.Add(a[i]);
            }
            return opts;
        }
    }

    internal sealed class UsageException : Exception
    {
        public UsageException(string message) : base(message) { }
    }
}
