using System.Globalization;

namespace System.Windows.Media.Media3D
{
    /// <summary>
    /// Minimal stand-in for WPF's Point3D so moddingSuite's NDF model builds on Linux.
    /// ToString matches WPF's invariant-culture format ("x,y,z").
    /// </summary>
    public struct Point3D
    {
        public double X { get; set; }
        public double Y { get; set; }
        public double Z { get; set; }

        public Point3D(double x, double y, double z)
        {
            X = x; Y = y; Z = z;
        }

        public override string ToString() => ToString(CultureInfo.InvariantCulture);

        public string ToString(IFormatProvider provider)
        {
            var sep = provider is CultureInfo ci && ci.NumberFormat.NumberDecimalSeparator == "," ? ";" : ",";
            return string.Format(provider, "{0}{3}{1}{3}{2}", X, Y, Z, sep);
        }
    }
}
