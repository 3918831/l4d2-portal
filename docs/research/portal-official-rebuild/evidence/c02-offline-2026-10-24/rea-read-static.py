"""Read-only PE constants/entry identities; does not load the target library."""
from pathlib import Path
import hashlib
import json
import struct

TARGET = Path(r"J:\Games\Left 4 Dead 2 v2.2.4.3\bin\engine.dll")
EXPECTED = "677bbdc3430879a3c2bf25bd3a181791f2286e540260c946425746456cd3ce2f"
data = TARGET.read_bytes()
digest = hashlib.sha256(data).hexdigest()
assert digest == EXPECTED, "target changed"
pe = struct.unpack_from("<I", data, 0x3C)[0]
assert data[pe:pe + 4] == b"PE\0\0"
machine, count = struct.unpack_from("<HH", data, pe + 4)
optional_size = struct.unpack_from("<H", data, pe + 20)[0]
optional = pe + 24
assert struct.unpack_from("<H", data, optional)[0] == 0x10B
base = struct.unpack_from("<I", data, optional + 28)[0]
sections = []
for i in range(count):
    at = optional + optional_size + i * 40
    name = data[at:at + 8].rstrip(b"\0").decode("ascii")
    size, rva, raw_size, raw = struct.unpack_from("<IIII", data, at + 8)
    sections.append(dict(name=name, virtual_size=size, rva=rva, raw_size=raw_size, raw=raw))

def read(va, size=4):
    rva = va - base
    section = next(s for s in sections if s["rva"] <= rva < s["rva"] + s["raw_size"])
    offset = section["raw"] + rva - section["rva"]
    part = data[offset:offset + size]
    return dict(va=hex(va), rva=hex(rva), file_offset=hex(offset), hex=part.hex(),
                uint32=struct.unpack("<I", part)[0] if size == 4 else None,
                float32=struct.unpack("<f", part)[0] if size == 4 else None)

result = dict(target=str(TARGET), sha256=digest, machine=hex(machine), image_base=hex(base),
              sections=sections,
              constants=[read(a) for a in (0x103727D4, 0x1034FF24, 0x1034FFB4, 0x103751D0)],
              vtable_entries=[read(table + slot * 4) for table in (0x103873FC, 0x10387474)
                              for slot in (5, 8)],
              entries=[read(a, 16) for a in (0x10179760, 0x1017A240, 0x1014F9B0,
                                             0x10150410, 0x1014D5F0, 0x1014D8E0)])
Path(__file__).with_name("rea-static-identity.json").write_text(json.dumps(result, indent=2), encoding="utf8")
print(json.dumps({k: result[k] for k in ("sha256", "machine", "image_base", "constants", "vtable_entries")}, indent=2))
