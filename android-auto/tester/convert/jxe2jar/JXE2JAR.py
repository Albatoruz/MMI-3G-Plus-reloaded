# Python 3 port of moradek/jxe2jar JXE2JAR.py (MIT).
# Usage: python JXE2JAR.py input.jxe output.jar
# Changes: io.BytesIO, byte strings, and a class that fails to convert is reported and
# skipped instead of stopping the whole run.
import io
import struct
import sys
import zipfile
from Bytecode import transform_bytecode
from ConstPool import *
from JXE import *

ACC_NATIVE = 0x0100
ACC_ABSTRACT = 0x0400


# The two u16 fields JXE.py reads as major/minor are not the class-file version in this
# J9 build (MMI 3G+ K0942: values such as 20, 24, 208). The unit runs Java 1.4 classes,
# so every class is written as version 48.0, which also keeps the modern Code layout.
CLASS_MAJOR = 48
CLASS_MINOR = 0


def dump_romclass(stream, romclass):
    stream.write_raw_bytes(b'\xca\xfe\xba\xbe')
    stream.write_u16(CLASS_MINOR)
    stream.write_u16(CLASS_MAJOR)
    scan = LdcScan()
    for method in romclass.methods:
        try:
            transform_bytecode(bytearray(method.bytecode), scan, method.signature)
        except Exception:
            pass  # the real pass below reports the error
    cp = ConstPool(romclass, scan.ldc)
    class_name_id = cp.add(CONST.Class, romclass.class_name)
    superclass_name_id = cp.add(CONST.Class, romclass.superclass_name)
    interface_id_list = [cp.add(CONST.Class, interface.name) for interface in romclass.interfaces]
    field_info_list = []
    const_attr_name_index = None
    for field in romclass.fields:
        info = {
            'access_flags': field.access_flag,
            'name_index': cp.add(CONST.Utf8, field.name),
            'descriptor_index': cp.add(CONST.Utf8, field.signature),
            'constant': None,
        }
        if field.const_words is not None:
            if const_attr_name_index is None:
                const_attr_name_index = cp.add(CONST.Utf8, 'ConstantValue')
            info['constant'] = constant_value_index(cp, field)
        field_info_list.append(info)
    code_attr_name_index = cp.add(CONST.Utf8, 'Code')
    old_format = (CLASS_MAJOR, CLASS_MINOR) < (45, 3)
    method_info_list = []
    for method in romclass.methods:
        bytecode = transform_bytecode(bytearray(method.bytecode), cp, method.signature)
        method_info_list.append({
            'access_flags': method.modifier,
            'name_index': cp.add(CONST.Utf8, method.name),
            'descriptor_index': cp.add(CONST.Utf8, method.signature),
            'attribute_length': len(bytecode) + len(method.catch_exceptions) * 8 + (0x8 if old_format else 0xc),
            'max_stack': method.max_stack,
            # J9 counts arguments (with "this") and temporaries apart; a class file's
            # max_locals is both. The original wrote temp_count only, which no verifier
            # accepts.
            'max_locals': method.arg_count + method.temp_count,
            'code': bytecode,
            'exception_table': [
                # catch_type is a J9 pool slot: map it like the bytecode's references
                # (the pool is no longer laid out in J9 order, see ConstPool)
                (e.start, e.end, e.handler, cp.get_transform(e.catch_type)['new_index'] + 1 if e.catch_type > 0 else 0)
                for e in method.catch_exceptions
            ],
        })
    cp.write(stream)
    stream.write_u16(romclass.access_flags & 0xffff)
    stream.write_u16(class_name_id)
    stream.write_u16(superclass_name_id)
    stream.write_u16(len(interface_id_list))
    for elem in interface_id_list:
        stream.write_u16(elem)
    stream.write_u16(len(field_info_list))
    for f in field_info_list:
        stream.write_u16(f['access_flags'] & 0xffff)
        stream.write_u16(f['name_index'])
        stream.write_u16(f['descriptor_index'])
        if f['constant'] is None:
            stream.write_u16(0)
        else:
            stream.write_u16(1)
            stream.write_u16(const_attr_name_index)
            stream.write_u32(2)
            stream.write_u16(f['constant'])
    stream.write_u16(len(method_info_list))
    for m in method_info_list:
        stream.write_u16(m['access_flags'] & 0xffff)
        stream.write_u16(m['name_index'])
        stream.write_u16(m['descriptor_index'])
        if m['access_flags'] & (ACC_ABSTRACT | ACC_NATIVE):
            # Abstract and native methods have no Code attribute in a class file.
            stream.write_u16(0)
            continue
        stream.write_u16(1)
        stream.write_u16(code_attr_name_index)
        stream.write_u32(m['attribute_length'])
        if old_format:
            stream.write_u8(m['max_stack'])
            stream.write_u8(m['max_locals'])
            stream.write_u16(len(m['code']))
        else:
            stream.write_u16(m['max_stack'])
            stream.write_u16(m['max_locals'])
            stream.write_u32(len(m['code']))
        stream.write_raw_bytes(m['code'])
        stream.write_u16(len(m['exception_table']))
        for e in m['exception_table']:
            for v in e:
                stream.write_u16(v)
        stream.write_u16(0)
    stream.write_u16(0)


def constant_value_index(cp, field):
    """Pool index for the ConstantValue attribute of a J9 static final field."""
    sig = field.signature.decode('latin-1') if isinstance(field.signature, bytes) else field.signature
    w = field.const_words
    if sig in ('I', 'S', 'B', 'C', 'Z'):
        return cp.add_value(CONST.Integer, struct.pack('>I', w[0] & 0xffffffff))
    if sig == 'F':
        return cp.add_value(CONST.Float, struct.pack('>I', w[0] & 0xffffffff))
    if sig in ('J', 'D'):
        if len(w) != 2:
            raise ValueError('8-byte constant %s without two words' % field.name)
        # word order as in the J9 constant pool: low word first (see ConstPool.wide_constant)
        return cp.add_value(CONST.Long if sig == 'J' else CONST.Double, struct.pack('>II', w[1], w[0]))
    if sig == 'Ljava/lang/String;':
        return cp.string_index(w[0])
    raise ValueError('constant of unexpected type %s in field %s' % (sig, field.name))


def create_class(romclass, jar):
    class_file = '{0}.class'.format(romclass.class_name.decode('utf8', 'replace'))
    f = io.BytesIO()
    stream = WriterStream(f)
    dump_romclass(stream, romclass)
    stream.write()
    jar.writestr(class_file, f.getvalue())


def process(jxe_name, jar_name):
    with open(jxe_name, 'rb') as f:
        jxe = JXE.read(ReaderStream(f))
    image = jxe.image
    failed = []
    with zipfile.ZipFile(jar_name, 'w', zipfile.ZIP_DEFLATED) as jar:
        for romclass in image.classes:
            try:
                create_class(romclass, jar)
            except Exception as err:
                failed.append((romclass.class_name.decode('utf8', 'replace'), repr(err)))
    print('classes read: {0}, written: {1}, unreadable: {2}, not converted: {3}'.format(
        len(image.classes), len(image.classes) - len(failed), len(image.errors), len(failed)))
    for name, err in failed[:20]:
        print('  not converted: {0}: {1}'.format(name, err))
    for idx, err in image.errors[:20]:
        print('  unreadable TOC entry {0}: {1}'.format(idx, err))


def main():
    if len(sys.argv) != 3:
        print('usage: python JXE2JAR.py input.jxe output.jar')
        sys.exit(2)
    process(sys.argv[1], sys.argv[2])


if __name__ == '__main__':
    main()
