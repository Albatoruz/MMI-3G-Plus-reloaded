# Python 3 port of moradek/jxe2jar ConstPool.py (MIT): byte strings instead of str.
import struct
from Common import *

CONST = enum(
    Class=b'\x07',
    FieldRef=b'\x09',
    MethodRef=b'\x0a',
    InterfaceMethodRef=b'\x0b',
    String=b'\x08',
    Integer=b'\x03',
    Float=b'\x04',
    Long=b'\x05',
    Double=b'\x06',
    NameAndType=b'\x0c',
    Utf8=b'\x01'
)

J9CONST = enum(
    INT=0,
    STRING=1,
    CLASS=2,
    LONG=3,
    REF=4
)


def _b(value):
    return value.encode('utf8') if isinstance(value, str) else bytes(value)


class ConstPool(object):
    def __init__(self, romclass, ldc_first=()):
        self.pool = []
        self.transform = {}
        self.romclass_constants = romclass.constant_pool
        stack = []
        longs = []
        refs = []
        # constants loaded with ldc (1-byte index) go first, so they get Java slots 1..255
        # even in classes with hundreds of constants (CarScreenBag*, CarModelBank)
        n = len(romclass.constant_pool)
        first = sorted(i for i in set(ldc_first) if 0 <= i < n)
        order = first + [i for i in range(n) if i not in set(first)]
        for i in order:
            constant = romclass.constant_pool[i]
            if constant.type == J9CONST.INT:
                index = len(self.pool)
                self.pool.append([CONST.Integer, constant.value])
                self.transform[i] = {'new_index': index, 'type': CONST.Integer}
            elif constant.type == J9CONST.LONG:
                # placed after the single-slot constants (below): a long/double takes two
                # Java pool slots but one J9 slot, so putting it here would push every later
                # constant up one slot, and in big classes (CarScreenBag*) an ldc constant
                # past 255, which a 1-byte ldc index can't reach. Longs and doubles are only
                # loaded with ldc2_w, whose index is 2 bytes.
                longs.append((i, constant))
            elif constant.type == J9CONST.STRING:
                index = len(self.pool)
                self.pool.append([CONST.String, b''])
                stack.append((index, CONST.Utf8, struct.pack('>H', len(constant.value)) + constant.value))
                self.transform[i] = {'new_index': index, 'type': CONST.String}
            elif constant.type == J9CONST.CLASS:
                index = len(self.pool)
                self.pool.append([CONST.Class, b''])
                stack.append((index, CONST.Utf8, struct.pack('>H', len(constant.value)) + constant.value))
                self.transform[i] = {'new_index': index, 'type': CONST.Class}
            elif constant.type == J9CONST.REF:
                # method / field refs are never loaded with ldc: placed after the loadable
                # constants (below), so those keep low slots. Java slots start at 1, so a
                # constant in J9 slot 255 would otherwise land in Java slot 256, which the
                # 1-byte ldc index can't reach (CarScreenBag*, CarModelBank, NaviModelBank).
                refs.append((i, constant))
        for i, constant in refs:
            index = len(self.pool)
            const_type = CONST.MethodRef if constant.descriptor.find(b'(') >= 0 else CONST.FieldRef
            self.pool.append([const_type, b'', b''])
            stack.append((index, CONST.Class, struct.pack('>H', len(constant._class)) + constant._class))
            stack.append((index, CONST.NameAndType, struct.pack('>H', len(constant.name)) + constant.name,
                          struct.pack('>H', len(constant.descriptor)) + constant.descriptor))
            self.transform[i] = {'new_index': index, 'type': const_type}
        for i, constant in longs:
            index = len(self.pool)
            self.pool.append([CONST.Double, constant.value[::-1]])
            self.pool.append([-1, None])
            self.transform[i] = {'new_index': index, 'type': CONST.Double}
        for elem in stack:
            cp_id = len(self.pool)
            if elem[1] == CONST.Utf8:
                self.pool.append([elem[1], elem[2]])
                if self.pool[elem[0]][1]:
                    self.pool[elem[0]][2] = struct.pack('>H', cp_id + 1)
                else:
                    self.pool[elem[0]][1] = struct.pack('>H', cp_id + 1)
            elif elem[1] == CONST.Class:
                self.pool.append([elem[1], b''])
                stack.append((cp_id, CONST.Utf8, elem[2]))
                self.pool[elem[0]][1] = struct.pack('>H', cp_id + 1)
            elif elem[1] == CONST.NameAndType:
                self.pool.append([elem[1], b'', b''])
                stack.append((cp_id, CONST.Utf8, elem[2]))
                stack.append((cp_id, CONST.Utf8, elem[3]))
                self.pool[elem[0]][2] = struct.pack('>H', cp_id + 1)

    def add(self, type, value):
        value = _b(value)
        if type == CONST.Class:
            index = len(self.pool)
            self.pool.append([CONST.Utf8, struct.pack('>H', len(value)) + value])
            self.pool.append([CONST.Class, struct.pack('>H', index + 1)])
            return index + 2
        elif type == CONST.Utf8:
            index = len(self.pool)
            self.pool.append([CONST.Utf8, struct.pack('>H', len(value)) + value])
            return index + 1

    def wide_constant(self, j9_index, tag):
        """Pool index of a Long (tag CONST.Long) or Double (CONST.Double) entry made from
        the raw words of J9 constant j9_index: appended on first use, then reused."""
        if not hasattr(self, '_wide'):
            self._wide = {}
        key = (j9_index, tag)
        if key in self._wide:
            return self._wide[key]
        low, high = self.romclass_constants[j9_index].raw
        index = len(self.pool)
        self.pool.append([tag, struct.pack('>II', high, low)])
        self.pool.append([-1, None])  # a long/double takes two pool slots
        self._wide[key] = index
        return index

    def add_value(self, tag, data):
        """A new Integer / Float (4 bytes) or Long / Double (8 bytes, two slots) entry;
        returns its 1-based index."""
        index = len(self.pool)
        self.pool.append([tag, data])
        if tag in (CONST.Long, CONST.Double):
            self.pool.append([-1, None])
        return index + 1

    def string_index(self, j9_index):
        """1-based index of the String entry made from J9 constant j9_index."""
        t = self.transform[j9_index]
        if t['type'] != CONST.String:
            raise ValueError('J9 constant %d is not a string' % j9_index)
        return t['new_index'] + 1

    def apply_transform(self, index, type):
        # index is a J9 pool slot: change the entry it became (the Java pool is not in J9
        # order, see __init__). Using the J9 slot directly re-typed the wrong entries
        # (car test 2026-12-17: RedrawContext failed to load, black screen).
        self.pool[self.transform[index]['new_index']][0] = type

    def check_transform(self, index, type=None):
        return index in self.transform and (type and self.transform[index]['type'] == b'\x06')

    def get_transform(self, index):
        return self.transform[index]

    def write(self, stream):
        stream.write_u16(len(self.pool) + 1)
        for elem in self.pool:
            if elem[0] == -1:
                continue
            stream.write_raw_bytes(elem[0])
            stream.write_raw_bytes(elem[1])
            if len(elem) > 2:
                stream.write_raw_bytes(elem[2])


class LdcScan(object):
    """Stand-in pool for a first pass over the bytecode: records which J9 constants are
    loaded with ldc, so the real ConstPool can give them low slots."""
    def __init__(self):
        self.ldc = set()

    def get_transform(self, index):
        return {'new_index': 0, 'type': None}

    def get_ldc_transform(self, index):
        self.ldc.add(index)
        return {'new_index': 0, 'type': None}

    def wide_constant(self, j9_index, tag):
        return 0

    def apply_transform(self, index, type):
        pass
