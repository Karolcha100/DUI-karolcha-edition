using System;
using System.IO;
using System.Linq;
using moddingSuite.BL;

namespace WgTool
{
    internal static class PackageCommands
    {
        public static int List(string[] a)
        {
            CommandLine.Need(a, 1, "list PACKAGE.dat [SUBSTRING]");
            var pkg = GameFiles.OpenPackage(a[0]);
            string filter = a.Length > 1 ? a[1] : null;

            foreach (var f in pkg.Files.Where(f => CommandLine.Matches(f.Path, filter)))
                Console.WriteLine($"{f.Size,12}  {f.FileType,-10}  {f.Path}" + (Environment.GetEnvironmentVariable("WGTOOL_OFFSETS") == "1" ? $"  @{f.Offset}" : ""));
            return 0;
        }

        public static int Find(string[] a)
        {
            CommandLine.Need(a, 2, "find DATA_DIR SUBSTRING");
            var dats = Directory.EnumerateFiles(a[0], "*.dat", SearchOption.AllDirectories)
                                .OrderBy(p => p, StringComparer.Ordinal);
            foreach (var dat in dats)
            {
                EdataManager pkg;
                try { pkg = GameFiles.OpenPackage(dat); }
                catch (Exception e) { Console.Error.WriteLine($"skip {dat}: {e.Message}"); continue; }

                foreach (var f in pkg.Files.Where(f => CommandLine.Matches(f.Path, a[1])))
                    Console.WriteLine($"{dat}::{f.Path}  ({f.Size} bytes)");
            }
            return 0;
        }

        public static int Extract(string[] a)
        {
            CommandLine.Need(a, 2, "extract SOURCE OUT_FILE");
            var data = GameFiles.ReadSource(a[0]);
            File.WriteAllBytes(a[1], data);
            Console.Error.WriteLine($"wrote {data.Length} bytes to {a[1]}");
            return 0;
        }

        public static int Replace(string[] a)
        {
            CommandLine.ParseOpts(a, out var pos);
            bool force = pos.Remove("--force");
            CommandLine.Need(pos, 4, "replace PACKAGE.dat INNER_PATH NEW_FILE OUT.dat [--force]");
            string src = pos[0], inner = pos[1].Replace('/', '\\'), newFile = pos[2], dst = pos[3];

            if (Path.GetFullPath(src) == Path.GetFullPath(dst))
                throw new UsageException("OUT.dat must differ from PACKAGE.dat; wgtool never edits game files in place.");
            if (File.Exists(dst) && !force)
                throw new UsageException($"{dst} exists; pass --force to overwrite it.");
            var content = File.ReadAllBytes(newFile);

            // Validate before copying anything.
            var srcPkg = GameFiles.OpenPackage(src);
            if (!srcPkg.Files.Any(f => string.Equals(f.Path, inner, StringComparison.OrdinalIgnoreCase)))
                throw new UsageException($"'{inner}' not found in {src}");

            File.Copy(src, dst, overwrite: true);
            var pkg = GameFiles.OpenPackage(dst);
            var target = pkg.Files.First(f => string.Equals(f.Path, inner, StringComparison.OrdinalIgnoreCase));
            pkg.ReplaceFile(target, content);

            // Verify: re-open the result; the replaced file must hold the new bytes and every
            // other file must be byte-identical to the source package.
            var check = GameFiles.OpenPackage(dst);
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
    }
}
