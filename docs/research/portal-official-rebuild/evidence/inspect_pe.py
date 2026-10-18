"""Read-only PE32 evidence inventory. Candidates are not runtime ABI proof."""
from pathlib import Path
import struct, re, json, hashlib

class PE:
    def __init__(self,path):
        self.path=Path(path); self.data=self.path.read_bytes()
        self.pe=self.u32(0x3c); assert self.data[self.pe:self.pe+4]==b'PE\0\0'
        self.machine,self.nsec=struct.unpack_from('<HH',self.data,self.pe+4)
        self.timestamp=self.u32(self.pe+8)
        self.opt=self.pe+24; assert self.u16(self.opt)==0x10b
        self.base=self.u32(self.opt+28); self.size=self.u32(self.opt+56)
        start=self.opt+self.u16(self.pe+20); self.sections=[]
        for i in range(self.nsec):
            p=start+i*40
            self.sections.append(dict(name=self.data[p:p+8].split(b'\0')[0].decode(),
                virtualSize=self.u32(p+8),rva=self.u32(p+12),size=self.u32(p+16),raw=self.u32(p+20),flags=self.u32(p+36)))
    def u32(self,o):return struct.unpack_from('<I',self.data,o)[0]
    def u16(self,o):return struct.unpack_from('<H',self.data,o)[0]
    def off(self,va):
        rva=va-self.base
        for s in self.sections:
            if s['rva']<=rva<s['rva']+s['size']:return s['raw']+rva-s['rva']
        raise ValueError(hex(va))
    def va(self,o):
        for s in self.sections:
            if s['raw']<=o<s['raw']+s['size']:return self.base+s['rva']+o-s['raw']
        raise ValueError(o)
    def code(self,va):
        return any(s['flags']&0x20000000 and self.base+s['rva']<=va<self.base+s['rva']+s['size'] for s in self.sections)
    def hits(self,needle):
        p=self.data.find(needle)
        while p>=0:
            yield p; p=self.data.find(needle,p+1)
    def rtti(self):
        result=[]
        for match in re.finditer(rb'\.\?AV[^\x00]{1,100}@@\x00',self.data):
            name=match.group()[:-1].decode('ascii',errors='replace')
            if not any(s in name for s in ['PhysicsCollision','PhysicsEnvironment','CollisionEvent','TerrorGameMovement','CSGameMovement','EngineTraceServer','PhysicsPlayerController']):continue
            td=self.va(match.start()-8)
            tables=[]
            for ref in self.hits(struct.pack('<I',td)):
                if ref<12:continue
                col=ref-12
                if self.u32(col)!=0 or self.u32(col+4)>0x1000 or self.u32(col+8)>0x1000:continue
                colva=self.va(col)
                for vref in self.hits(struct.pack('<I',colva)):
                    if vref%4:continue
                    slots=[]
                    for j in range(150):
                        at=vref+4+j*4
                        if at+4>len(self.data):break
                        fn=self.u32(at)
                        if not self.code(fn):break
                        slots.append(hex(fn-self.base))
                    if slots:tables.append({'vtableRva':hex(self.va(vref+4)-self.base),'objectOffset':self.u32(col+4),'slots':slots})
            result.append({'name':name,'typeDescriptorRva':hex(td-self.base),'candidates':tables})
        return result
    def interfaces(self):
        out=[]
        for m in re.finditer(rb'(?:VPhysicsCollision|VPhysics|EngineTraceServer|EngineTraceClient|GameMovement)\d{3}\x00',self.data):
            va=self.va(m.start());refs=[]
            for at in self.hits(struct.pack('<I',va)):
                if at>=4 and self.code(self.u32(at-4)):
                    fn=self.u32(at-4);o=self.off(fn)
                    refs.append({'factoryRva':hex(fn-self.base),'first16':self.data[o:o+16].hex()})
                # MSVC dynamic registration: push name; push factory; mov ecx,reg.
                if at>0 and self.code(self.va(at)) and self.data[at-1]==0x68 and self.data[at+4]==0x68:
                    fn=self.u32(at+5)
                    if self.code(fn):
                        o=self.off(fn);info={'registrationRva':hex(self.va(at-1)-self.base),'factoryRva':hex(fn-self.base),'first16':self.data[o:o+16].hex()}
                        if self.data[o]==0xb8 and self.data[o+5]==0xc3:
                            obj=self.u32(o+1);info['objectRva']=hex(obj-self.base)
                            try:
                                vtable=self.u32(self.off(obj));slots=[]
                                for j in range(90):
                                    target=self.u32(self.off(vtable)+4*j)
                                    if not self.code(target):break
                                    slots.append(hex(target-self.base))
                                info.update(vtableRva=hex(vtable-self.base),contiguousCodePointersNotConfirmedSize=slots)
                            except ValueError:
                                info['tableStatus']='object/table requires runtime initialization; no file-backed pointer'
                        refs.append(info)
            out.append({'name':m.group()[:-1].decode(),'rva':hex(va-self.base),'registrationCandidates':refs})
        return out

def inventory(root):
    result=[]
    for rel in ['left4dead2/bin/client.dll','left4dead2/bin/server.dll','bin/engine.dll','bin/vphysics.dll','L4D2_Portal.dll']:
        p=PE(root/rel)
        result.append({'path':str(p.path),'sha256':hashlib.sha256(p.data).hexdigest(),'bytes':len(p.data),
                       'machine':hex(p.machine),'imageBase':hex(p.base),'sizeOfImage':hex(p.size),'timestamp':hex(p.timestamp),
                       'interfaces':p.interfaces(),'rtti':p.rtti()})
    return result

if __name__=='__main__':
    import sys
    root=Path(sys.argv[1]);out=Path(sys.argv[2])
    result=inventory(root);out.write_text(json.dumps(result,indent=2),encoding='utf-8')
    for item in result:
        print(Path(item['path']).name,item['sha256'],item['machine'])
        for interface in item['interfaces']:print('  interface',interface)
        for rtti in item['rtti']:
            print('  RTTI',rtti['name'],[(t['vtableRva'],t['objectOffset'],len(t['slots'])) for t in rtti['candidates']])
