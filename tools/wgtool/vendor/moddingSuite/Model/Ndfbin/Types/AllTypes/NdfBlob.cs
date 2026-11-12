using System;
using System.Collections.Generic;

namespace moddingSuite.Model.Ndfbin.Types.AllTypes
{
    // wgtool: GUI export commands (raw/kd-tree dump to SavePath) removed for headless use.
    public class NdfBlob : NdfFlatValueWrapper
    {
        public NdfBlob(byte[] value)
            : base(NdfType.Blob, value)
        {
        }

        public override byte[] GetBytes()
        {
            var val = new List<byte>();
            val.AddRange(BitConverter.GetBytes((uint)((byte[])Value).Length));
            val.AddRange((byte[])Value);

            return val.ToArray();
        }

        public override byte[] GetNdfText()
        {
            throw new NotImplementedException();
        }
    }
}
