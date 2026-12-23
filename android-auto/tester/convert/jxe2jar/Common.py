# Python 3 port of moradek/jxe2jar Common.py (MIT). The bitstring-based streams are
# replaced by plain bytes + struct, which keeps the same interface and is much faster.
import os
import os.path
import errno
import io
import struct


class StreamCursor(object):
    def __init__(self, stream, pos):
        self._stream_ = stream
        self._new_pos_ = pos
        self._old_pos_ = None

    def __enter__(self):
        self._old_pos_ = self._stream_.get()
        if self._new_pos_ < 0 or self._new_pos_ > self._stream_.len:
            raise EOFError
        self._stream_.set(self._new_pos_)

    def __exit__(self, exc_type, exc_val, exc_tb):
        self._stream_.set(self._old_pos_)


class ReaderStream(object):
    def __init__(self, obj):
        self._file_object_ = None
        if isinstance(obj, io.IOBase):
            self._file_object_ = obj
            self._data_ = b''
        else:
            self._data_ = bytes(obj)
        self._pos_ = 0

    def get(self):
        return self._pos_

    def set(self, pos):
        self._pos_ = pos

    def _take(self, n):
        if n < 0 or self._pos_ + n > len(self._data_):
            raise EOFError
        b = self._data_[self._pos_:self._pos_ + n]
        self._pos_ += n
        return b

    def read_bytes(self, length):
        return self._take(length)

    def read_u8(self):
        return self._take(1)[0]

    def read_u16(self):
        return struct.unpack('<H', self._take(2))[0]

    def read_u32(self):
        return struct.unpack('<I', self._take(4))[0]

    def read_i8(self):
        return struct.unpack('<b', self._take(1))[0]

    def read_i16(self):
        return struct.unpack('<h', self._take(2))[0]

    def read_i32(self):
        return struct.unpack('<i', self._take(4))[0]

    def read_string(self):
        length = self.read_u16()
        return self.read_bytes(length)

    def read_relative(self):
        base = self.get()
        ptr = self.read_i32()
        return base + ptr

    def read_string_ref(self):
        ptr = self.read_relative()
        pos = self.get()
        self.set(ptr)
        value = self.read_string()
        self.set(pos)
        return value

    @property
    def bytes(self):
        return self._data_

    @property
    def len(self):
        return len(self._data_)

    @property
    def file_object(self):
        return self._file_object_

    @staticmethod
    def bytes_to_stream(data):
        return ReaderStream(data)


class WriterStream(object):
    def __init__(self, file_object):
        self._file_object_ = file_object
        self._buf_ = bytearray()

    def write(self):
        self._file_object_.write(bytes(self._buf_))

    def write_raw_bytes(self, data):
        if isinstance(data, str):
            data = data.encode('latin-1')
        self._buf_ += data

    def write_u8(self, value):
        self._buf_ += struct.pack('>B', value)

    def write_u16(self, value):
        self._buf_ += struct.pack('>H', value)

    def write_u32(self, value):
        self._buf_ += struct.pack('>I', value)

    def write_i8(self, value):
        self._buf_ += struct.pack('>b', value)

    def write_i16(self, value):
        self._buf_ += struct.pack('>h', value)

    def write_i32(self, value):
        self._buf_ += struct.pack('>i', value)


def enum(**enums):
    return type('Enum', (), enums)


def create_file_path(filepath):
    if not os.path.exists(os.path.dirname(filepath)):
        try:
            os.makedirs(os.path.dirname(filepath))
        except OSError as exc:  # Guard against race condition
            if exc.errno != errno.EEXIST:
                raise
