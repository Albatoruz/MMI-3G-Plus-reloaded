# Python 3 port of moradek/jxe2jar JXE.py (MIT).
# Changes: range instead of xrange, print(), and int constants are written big-endian
# (the original wrote the little-endian J9 bytes straight into the class file).
import struct
from zipfile import ZipFile
from Common import *


class J9ROMField(object):
    # J9 field flags: the field has a constant value (static final with an initializer),
    # and the value is 8 bytes (long / double).
    CONSTANT = 0x400000
    WIDE = 0x40000

    def __init__(self, name, signature, access_flag, const_words=None):
        super(J9ROMField, self).__init__()
        self.name = name
        self.signature = signature
        self.access_flag = access_flag
        # Raw words of the constant value: (word,) or (word0, word1) for long / double.
        # The original port read and dropped them, so every such constant was 0 in the
        # converted class (found on the car, 2026-12-17: the HMI drew no screen).
        self.const_words = const_words

    @staticmethod
    def read(stream):
        name = stream.read_string_ref()
        signature = stream.read_string_ref()
        access_flags = stream.read_u32()
        const_words = None
        if access_flags & J9ROMField.CONSTANT:
            w0 = stream.read_u32()
            const_words = (w0,)
            if access_flags & J9ROMField.WIDE:
                const_words = (w0, stream.read_u32())
        if access_flags & 0x40000000:
            stream.read_u32()
        return J9ROMField(name, signature, access_flags, const_words)


class J9ROMCatchException(object):
    def __init__(self, start, end, handler, catch_type):
        super(J9ROMCatchException, self).__init__()
        self.start = start
        self.end = end
        self.handler = handler
        self.catch_type = catch_type

    @staticmethod
    def read(stream):
        start = stream.read_u32()
        end = stream.read_u32()
        handler = stream.read_u32()
        catch_type = stream.read_u32()
        return J9ROMCatchException(start, end, handler, catch_type)


class J9ROMThrowException(object):
    def __init__(self, throw_type):
        super(J9ROMThrowException, self).__init__()
        self.throw_type = throw_type

    @staticmethod
    def read(stream):
        return J9ROMThrowException(stream.read_string_ref())


class J9ROMMethod(object):
    def __init__(self, name, signature, modifier, max_stack, arg_count, temp_count, bytecode, catch_exceptions, throw_exceptions):
        super(J9ROMMethod, self).__init__()
        self.name = name
        self.signature = signature
        self.modifier = modifier
        self.max_stack = max_stack
        self.arg_count = arg_count
        self.temp_count = temp_count
        self.bytecode = bytecode
        self.catch_exceptions = catch_exceptions
        self.throw_exceptions = throw_exceptions

    @staticmethod
    def read(stream):
        name = stream.read_string_ref()
        signature = stream.read_string_ref()
        modifier = stream.read_u32()
        use_bytecodesize_high = modifier & 0x00008000
        add_four1 = modifier & 0x02000000
        has_bytecode_extra = modifier & 0x00020000
        add_four2 = modifier & 0x00400000
        max_stack = stream.read_u16()
        bytecode = b''
        if modifier & 0x100:
            arg_count = stream.read_u8()
            temp_count = stream.read_u8()
            stream.read_u8()
            stream.read_u8()  # native_arg_count
            caught_exceptions = []
            thrown_exceptions = []
        else:
            bytecode_size_low = stream.read_u16()
            bytecode_size_high = stream.read_u8()
            arg_count = stream.read_u8()
            temp_count = stream.read_u16()
            bytecode_size = bytecode_size_low
            if use_bytecodesize_high:
                bytecode_size += bytecode_size_high << 16
            bytecode_size *= 4
            if add_four1:
                bytecode_size += 4
            bytecode = stream.read_bytes(bytecode_size)
            if has_bytecode_extra:
                caught_exception_count = stream.read_u16()
                thrown_exception_count = stream.read_u16()
                caught_exceptions = [J9ROMCatchException.read(stream) for i in range(caught_exception_count)]
                thrown_exceptions = [J9ROMThrowException.read(stream) for i in range(thrown_exception_count)]
            else:
                caught_exceptions = []
                thrown_exceptions = []
            if add_four2:
                stream.read_u32()  # aot_addr
        return J9ROMMethod(name, signature, modifier, max_stack, arg_count, temp_count, bytecode, caught_exceptions, thrown_exceptions)


class J9ROMInterface(object):
    def __init__(self, name):
        super(J9ROMInterface, self).__init__()
        self.name = name

    @staticmethod
    def read(stream):
        return J9ROMInterface(stream.read_string_ref())


ConstType = enum(
    INT=0,
    STRING=1,
    CLASS=2,
    LONG=3,
    REF=4
)


class J9ROMConstant(object):
    def __init__(self, type, value=None, _class=None, name=None, descriptor=None):
        super(J9ROMConstant, self).__init__()
        self.type = type
        if type in (ConstType.INT, ConstType.STRING, ConstType.LONG, ConstType.CLASS):
            self.value = value
        elif type == ConstType.REF:
            self._class = _class
            self.name = name
            self.descriptor = descriptor

    @staticmethod
    def read(stream, base):
        """Reads one 8-byte constant pool slot. The raw words are kept in .raw: J9 stores a
        long or double as (low word, high word) in the slot, and a high word of 0 looks
        exactly like an int, so only the instruction that loads it knows its type."""
        pos = stream.get()
        value = stream.read_u32()
        type = stream.read_u32()
        c = J9ROMConstant._read(stream, base, pos, value, type)
        c.raw = (value, type)
        return c

    @staticmethod
    def _read(stream, base, pos, value, type):
        if type in (1, 2):
            value = struct.unpack('<i', struct.pack('<I', value))[0]
            ptr = pos + value
            with StreamCursor(stream, ptr):
                value = stream.read_string()
        elif type == 0:
            value = struct.pack('>I', value)
        else:
            class_ptr = base + 8 * value
            try:
                with StreamCursor(stream, class_ptr):
                    _class = stream.read_string_ref()
                ptr = type + pos + 4
                with StreamCursor(stream, ptr):
                    name = stream.read_string_ref()
                    descriptor = stream.read_string_ref()
                return J9ROMConstant(ConstType.REF, _class=_class, name=name, descriptor=descriptor)
            except Exception:
                value = struct.pack('<II', value, type)
                type = 3
        return J9ROMConstant(type, value=value)


class J9ROMClass(object):
    def __init__(self, minor, major, class_name, superclass_name, access_flags,
                 interfaces, methods, fields, constant_pool):
        super(J9ROMClass, self).__init__()
        self.minor = minor
        self.major = major
        self.class_name = class_name
        self.superclass_name = superclass_name
        self.access_flags = access_flags
        self.interfaces = interfaces
        self.methods = methods
        self.fields = fields
        self.constant_pool = constant_pool

    @staticmethod
    def read(stream):
        class_name = stream.read_string_ref()
        class_pointer = stream.read_relative()
        with StreamCursor(stream, class_pointer):
            stream.read_u32()  # rom_size
            stream.read_u32()  # single_scalar_static_count
            class_name = stream.read_string_ref()
            superclass_name = stream.read_string_ref()
            access_flags = stream.read_u32()
            interface_count = stream.read_u32()
            interfaces_pointer = stream.read_relative()
            with StreamCursor(stream, interfaces_pointer):
                interfaces = [J9ROMInterface.read(stream) for i in range(interface_count)]
            rom_method_count = stream.read_u32()
            rom_methods_pointer = stream.read_relative()
            with StreamCursor(stream, rom_methods_pointer):
                methods = [J9ROMMethod.read(stream) for i in range(rom_method_count)]
            rom_field_count = stream.read_u32()
            rom_fields_pointer = stream.read_relative()
            with StreamCursor(stream, rom_fields_pointer):
                fields = [J9ROMField.read(stream) for i in range(rom_field_count)]
            stream.read_u32()  # object_static_count
            stream.read_u32()  # double_scalar_static_count
            stream.read_u32()  # ram_constant_pool_count
            rom_constant_pool_count = stream.read_u32()
            stream.read_u32()  # crc
            stream.read_u32()  # instance_size
            stream.read_u32()  # instance_shape
            stream.read_relative()  # cp_shape_description_pointer
            stream.read_relative()  # outer_class_name
            stream.read_u32()  # member_access_flags
            stream.read_u32()  # inner_class_count
            stream.read_relative()  # inner_classes_pointer
            major = stream.read_u16()
            minor = stream.read_u16()
            stream.read_u32()  # optional_flags
            stream.read_relative()  # optional_info_pointer
            base = stream.get()
            constant_pool = []
            for i in range(rom_constant_pool_count):
                try:
                    constant_pool.append(J9ROMConstant.read(stream, base))
                except EOFError:
                    # Usual between ram_constant_pool_count and rom_constant_pool_count (double const);
                    # in some cases the last element is not a valid string const, so it is skipped.
                    pass
        return J9ROMClass(minor, major, class_name, superclass_name, access_flags,
                          interfaces, methods, fields, constant_pool)


class J9ROMImage(object):
    def __init__(self, signature, flags_and_version, rom_size, symbol_file_id, classes, errors):
        super(J9ROMImage, self).__init__()
        self.signature = signature
        self.flags_and_version = flags_and_version
        self.rom_size = rom_size
        self.symbol_file_id = symbol_file_id
        self.classes = classes
        self.errors = errors

    @staticmethod
    def read(stream):
        signature = stream.read_u32()
        flags_and_version = stream.read_u32()
        rom_size = stream.read_u32()
        class_count = stream.read_u32()
        stream.read_relative()  # jxe_pointer
        toc_pointer = stream.read_relative()
        stream.read_relative()  # first_class_pointer
        stream.read_relative()  # aot_pointer
        symbol_file_id = stream.read_bytes(0x10)
        pos = stream.get()
        stream.set(toc_pointer)
        classes = []
        errors = []
        for i in range(class_count):
            entry = stream.get()
            try:
                classes.append(J9ROMClass.read(stream))
            except Exception as err:
                stream.set(entry)
                try:
                    name = stream.read_string_ref().decode('utf8', 'replace')
                except Exception:
                    name = '?'
                errors.append((i, '{0}: {1}'.format(name, repr(err))))
                stream.set(entry + 8)  # each TOC entry: name ref + class ref
        stream.set(pos)
        return J9ROMImage(signature, flags_and_version, rom_size, symbol_file_id, classes, errors)


class JXE(object):
    def __init__(self, image):
        super(JXE, self).__init__()
        self.image = image

    @staticmethod
    def read(stream):
        zf = ZipFile(stream.file_object)
        with zf.open('rom.classes') as rom:
            rom_stream = ReaderStream.bytes_to_stream(rom.read())
        image = J9ROMImage.read(rom_stream)
        return JXE(image)
