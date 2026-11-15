using System;
using System.IO;
using System.Linq;
using moddingSuite.BL;
using moddingSuite.BL.Ndf;
using moddingSuite.Model.Ndfbin;

namespace WgTool
{
    internal static class GameFiles
    {
        public static EdataManager OpenPackage(string path)
        {
            if (!File.Exists(path)) throw new UsageException($"Package not found: {path}");
            var pkg = new EdataManager(path);
            pkg.ParseEdataFile();
            return pkg;
        }

        public static byte[] ReadSource(string spec)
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

        public static NdfBinary ReadNdf(string spec) => new NdfbinReader().Read(ReadSource(spec));
    }
}
