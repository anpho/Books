# 简易 PE 导入表 DLL 枚举（确认单 exe 仅依赖系统 DLL）
import struct, sys

data = open(sys.argv[1], 'rb').read()
e_lfanew = struct.unpack_from('<I', data, 0x3c)[0]
assert data[e_lfanew:e_lfanew+4] == b'PE\0\0'
coff = e_lfanew + 4
machine, nsec, _, _, _, optsz, chars = struct.unpack_from('<HHIIIHH', data, coff)
opt = coff + 20
magic = struct.unpack_from('<H', data, opt)[0]
pe32plus = magic == 0x20b
dir_off = opt + (112 if pe32plus else 96)
import_rva, import_sz = struct.unpack_from('<II', data, dir_off)

# 解析节表，建立 RVA->文件偏移
secs = []
so = opt + optsz
for i in range(nsec):
    name = data[so:so+8].rstrip(b'\0').decode('ascii', 'replace')
    vsize, vaddr, rawsize, rawptr = struct.unpack_from('<IIII', data, so+8)
    secs.append((vaddr, vaddr+vsize, rawptr, rawsize))
    so += 40

def rva2off(rva):
    for va, ve, rp, rs in secs:
        if va <= rva < ve:
            return rp + (rva - va)
    return None

off = rva2off(import_rva)
dlls = []
while off and off + 20 <= len(data):
    oft, ts, fc, name_rva, ft = struct.unpack_from('<IIIII', data, off)
    if name_rva == 0:
        break
    no = rva2off(name_rva)
    if no is None:
        break
    end = data.index(b'\0', no)
    dlls.append(data[no:end].decode('ascii', 'replace'))
    off += 20

print('EXE:', sys.argv[1])
print('Machine:', hex(machine), '(0x8664=x64)')
print('PE32+:', pe32plus)
print('Import DLLs (%d):' % len(dlls))
for d in sorted(set(dlls)):
    print('  ', d)
extra = [d for d in dlls if d.lower() not in
         ('kernel32.dll','user32.dll','gdi32.dll','shell32.dll','advapi32.dll',
          'comctl32.dll','ole32.dll','oleaut32.dll','msimg32.dll','imm32.dll',
          'winmm.dll','version.dll','uxtheme.dll','ntdll.dll','shlwapi.dll',
          'userenv.dll','setupapi.dll','dwmapi.dll','gdiplus.dll')]
print('Non-system dependencies:', extra if extra else 'NONE (single exe OK)')
