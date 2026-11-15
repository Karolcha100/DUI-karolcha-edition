using System;
using System.Collections.Generic;
using System.Linq;

namespace WgTool
{
    internal static class CommandLine
    {
        public static bool Matches(string s, string filter) =>
            filter == null || (s != null && s.Contains(filter, StringComparison.OrdinalIgnoreCase));

        public static void Need<T>(IReadOnlyCollection<T> a, int n, string usage)
        {
            if (a.Count < n) throw new UsageException("usage: wgtool " + usage);
        }

        public static Dictionary<string, string> ParseOpts(string[] a, out List<string> positional, params string[] valued)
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
