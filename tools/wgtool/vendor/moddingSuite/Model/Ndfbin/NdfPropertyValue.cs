using System.Collections.Generic;
using System.ComponentModel;
using System.Linq;
using moddingSuite.Model.Ndfbin.ChangeManager;
using moddingSuite.Model.Ndfbin.Types;
using moddingSuite.Model.Ndfbin.Types.AllTypes;
using moddingSuite.Util;
using moddingSuite.ViewModel.Base;
using System.Diagnostics;

namespace moddingSuite.Model.Ndfbin
{
    public class NdfPropertyValue : ViewModelBase, IValueHolder, IEditableObject
    {
        private NdfObject _instance;
        private NdfProperty _property;
        private NdfValueWrapper _value;

        public NdfPropertyValue(NdfObject instance)
        {
            _instance = instance;
        }

        public NdfType Type
        {
            get
            {
                if (Value == null)
                    return NdfType.Unset;

                return Value.Type;
            }
        }

        public NdfProperty Property
        {
            get { return _property; }
            set
            {
                _property = value;
                OnPropertyChanged("Property");
            }
        }

        public NdfObject Instance
        {
            get { return _instance; }
            set
            {
                _instance = value;
                OnPropertyChanged("Instance");
            }
        }

        #region IValueHolder Members

        public NdfValueWrapper Value
        {
            get { return _value; }
            set
            {
                _value = value;
                _value.ParentProperty = this;
                OnPropertyChanged("Value");
            }
        }

        public NdfBinary Manager
        {
            get { return Property.Class.Manager; }
        }

        #endregion

        // wgtool: GUI "follow details" navigation removed for headless use.

        private byte[] _oldVal;
        private bool _dirty;

        public void BeginEdit()
        {
            if (_dirty)
                return;

            _oldVal = Value.GetBytes();

            _dirty = true;
        }

        public void CancelEdit()
        {
            _dirty = false;
        }

        public void EndEdit()
        {
            if (!_dirty)
                return;

            var newVal = Value.GetBytes();

            if (newVal == null) return;

            if (newVal != null && _oldVal != null && Utils.ByteArrayCompare(newVal, _oldVal))
                return;
            
            ChangeEntryBase change = null;

            switch (Value.Type)
            {
                case NdfType.Map:
                    var map = Value as NdfMap;
                    change = new MapChangeEntry(this, map.Key, map.Value as MapValueHolder);

                    break;

                case NdfType.ObjectReference:
                    var refe = Value as NdfObjectReference;
                    change = new ObjectReferenceChangeEntry(this, refe.Class.Id, refe.InstanceId);

                    break;

                default:
                    change = new FlatChangeEntry(this, Value);

                    break;
            }

            Manager.ChangeManager.AddChange(change);

            _dirty = false;
        }
    }
}