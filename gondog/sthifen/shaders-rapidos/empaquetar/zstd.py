"""El zstd que pide o2n_shextract.py, con la biblioteca del paquete (O2N_ZSTD): Python lo trae desde la 3.14."""
import collections, ctypes as C, os
_l = C.CDLL(os.environ["O2N_ZSTD"]); _z, _p = C.c_size_t, C.c_char_p
for n, r, a in (("ZSTD_createDCtx", C.c_void_p, []), ("ZSTD_freeDCtx", _z, [C.c_void_p]), ("ZSTD_isError", C.c_uint, [_z]), ("ZSTD_getErrorName", _p, [_z]),
                ("ZSTD_getFrameContentSize", C.c_ulonglong, [_p, _z]), ("ZSTD_getDictID_fromFrame", C.c_uint, [_p, _z]), ("ZSTD_getDictID_fromDict", C.c_uint, [_p, _z]),
                ("ZSTD_findFrameCompressedSize", _z, [_p, _z]), ("ZSTD_decompress_usingDict", _z, [C.c_void_p, C.c_void_p, _z, _p, _z, _p, _z])):
    f = getattr(_l, n); f.restype = r; f.argtypes = a
class ZstdError(Exception): pass
class ZstdDict:
    def __init__(s, raw): s.dict_content = bytes(raw); s.dict_id = _l.ZSTD_getDictID_fromDict(s.dict_content, len(s.dict_content))
FrameInfo = collections.namedtuple("FrameInfo", "decompressed_size dictionary_id")
def _bien(n):
    if _l.ZSTD_isError(n): raise ZstdError(_l.ZSTD_getErrorName(n).decode())
    return n
def get_frame_info(d):
    d = bytes(d); n = _l.ZSTD_getFrameContentSize(d, len(d))
    if n == 2**64 - 2: raise ZstdError("no es zstd")
    return FrameInfo(None if n == 2**64 - 1 else n, _l.ZSTD_getDictID_fromFrame(d, len(d)))
def decompress(d, zstd_dict=None):
    d = bytes(d); k = zstd_dict.dict_content if zstd_dict else b""; r = []; x = _l.ZSTD_createDCtx()
    try:
        while d:
            m = _bien(_l.ZSTD_findFrameCompressedSize(d, len(d))); n = get_frame_info(d).decompressed_size
            if n is None: raise ZstdError("bloque sin tamaño")
            o = C.create_string_buffer(max(n, 1)); t = _bien(_l.ZSTD_decompress_usingDict(x, o, n, d, m, k, len(k))); r.append(o.raw[:t]); d = d[m:]
    finally: _l.ZSTD_freeDCtx(x)
    return b"".join(r)
