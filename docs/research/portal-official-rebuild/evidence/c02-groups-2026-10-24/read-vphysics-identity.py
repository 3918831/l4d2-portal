"""Read-only frozen PE proof; never loads or executes the target."""
import hashlib
import json
import pathlib
import struct

target = pathlib.Path(r'J:\Games\Left 4 Dead 2 v2.2.4.3\bin\vphysics.dll')
data = target.read_bytes()
assert hashlib.sha256(data).hexdigest() == 'fb67731de574e015cfcbd5c2544098f4a2305695bbcd3c529356bc22890323bf'
pe = struct.unpack_from('<I', data, 60)[0]
count = struct.unpack_from('<H', data, pe+6)[0]
optional = struct.unpack_from('<H', data, pe+20)[0]
base = struct.unpack_from('<I', data, pe+24+28)[0]
sections = [struct.unpack_from('<IIII', data, pe+24+optional+i*40+8) for i in range(count)]


def read(va, size):
    rva = va-base
    for _, start, raw_size, raw_offset in sections:
        if start <= rva and rva+size <= start+raw_size:
            offset = raw_offset+rva-start
            return dict(va=hex(va), offset=offset, bytes=data[offset:offset+size].hex())
    raise ValueError('unmapped source bytes')


slots = {}
for slot, expected in [(2,0x10081af0),(8,0x10081be0),(14,0x10082780),(16,0x10083df0),(37,0x10081400)]:
    cell = read(0x1015f0b8+4*slot,4)
    address = struct.unpack('<I',bytes.fromhex(cell['bytes']))[0]
    assert address == expected
    slots[str(slot)] = dict(**cell,target=hex(address))
constant = read(0x1017d190,4)
constant['float32'] = struct.unpack('<f',bytes.fromhex(constant['bytes']))[0]
result = dict(path=str(target),sha256=hashlib.sha256(data).hexdigest(),imageBase=hex(base),
              slots=slots,inchToMeter=constant,polyhedronReturn=read(0x10081ddc,3),executed=False)
pathlib.Path(__file__).with_name('vphysics-identity.json').write_text(json.dumps(result,indent=2)+'\n')
print(json.dumps(result))
