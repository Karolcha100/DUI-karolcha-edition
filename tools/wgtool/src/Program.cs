using System;
using System.Linq;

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
                    case "list": return PackageCommands.List(rest);
                    case "find": return PackageCommands.Find(rest);
                    case "extract": return PackageCommands.Extract(rest);
                    case "ndf-classes": return NdfCommands.NdfClasses(rest);
                    case "ndf-dump": return NdfCommands.NdfDump(rest);
                    case "ndf-show": return NdfCommands.NdfShow(rest);
                    case "ndf-script": return NdfCommands.NdfScript(rest);
                    case "ndf-check": return NdfCommands.NdfCheck(rest);
                    case "ndf-set": return NdfCommands.NdfSet(rest);
                    case "replace": return PackageCommands.Replace(rest);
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
    }
}
