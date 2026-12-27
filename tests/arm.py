"""Exercise actual ARM calls with emulated libc, RAM and input directory."""
import sys
import struct
from elftools.elf.elffile import ELFFile
from unicorn import Uc, UC_ARCH_ARM, UC_MODE_ARM, UC_HOOK_CODE
from unicorn.arm_const import (
    UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3,
    UC_ARM_REG_SP, UC_ARM_REG_LR, UC_ARM_REG_PC, UC_ARM_REG_FPEXC, UC_ARM_REG_C1_C0_2,
)
cpu=Uc(UC_ARCH_ARM,UC_MODE_ARM)
cpu.reg_write(UC_ARM_REG_C1_C0_2,0x00f00000)
cpu.reg_write(UC_ARM_REG_FPEXC,0x40000000)
base=0x100000
cpu.mem_map(base,0x100000)
def value(ptr):
    return struct.unpack('<I',cpu.mem_read(ptr,4))[0]
def store(ptr,n):
    cpu.mem_write(ptr,struct.pack('<I',n))
calls={}
with open(sys.argv[1],"rb") as f:
    elf=ELFFile(f)
    for seg in elf.iter_segments("PT_LOAD"):
        cpu.mem_write(base+seg['p_vaddr'],seg.data())
    syms=elf.get_section_by_name('.dynsym')
    exports={s.name:base+s['st_value'] for s in syms.iter_symbols() if s['st_value']}
    assert set(exports)=={'ioctl','opendir','eink_init','eink_refresh','eink_wait'}
    for rel in elf.get_section_by_name(".rel.dyn").iter_relocations():
        addr=base+rel['r_offset']
        if rel["r_info_type"]==23:
            store(addr,value(addr)+base)
        elif syms.get_symbol(rel['r_info_sym']).name=='__stack_chk_guard':
            store(addr,base+0x60000)
    for rel in elf.get_section_by_name(".rel.plt").iter_relocations():
        name=syms.get_symbol(rel['r_info_sym']).name
        addr=base+0x50000+len(calls)*4
        calls[addr]=name
        store(base+rel['r_offset'],addr)
        store(addr,0xe12fff1e)
done=base+0x90000
buf=base+0x80000
regs=[UC_ARM_REG_R0,UC_ARM_REG_R1,UC_ARM_REG_R2,UC_ARM_REG_R3]
messages=[]
path=b'/tmp/kobo-ha-test/panel.fb'
def string(ptr):
    return bytes(cpu.mem_read(ptr,96)).split(b'\0')[0]
def fake(cpu,pc,sz,user):
    if pc not in calls:return
    name=calls[pc]
    a,b,c,d=[cpu.reg_read(reg) for reg in regs]
    ret=0
    if name=='getenv':
        ret=buf+1024
        key=string(a)
        cpu.mem_write(ret,(path if key==b'FBDEV_DEVICE' else key)+b'\0')
    elif name=='__snprintf_chk':
        cpu.mem_write(a,b'/proc/self/fd/12\0')
        ret=16
    elif name=='readlink':
        assert string(a)==b'/proc/self/fd/12'
        cpu.mem_write(b,path)
        ret=len(path)
    elif name=='strlen':ret=len(string(a))
    elif name=='bcmp':ret=int(cpu.mem_read(a,c)!=cpu.mem_read(b,c))
    elif name=='strcmp':ret=int(string(a)!=string(b))
    elif name=='memset':cpu.mem_write(a,bytes([b])*c);ret=a
    elif name=='__errno_location':ret=buf+2550
    elif name=='syscall':
        assert a==54 and b==12 and c==0x1234
        ret=42
    elif name=='open':
        messages.append(string(a))
        assert string(a) in (b'KOBO_HA_INPUT_BLOCKED',b'KOBO_HA_FRAME_READY')
        ret=17
    elif name=='write':
        assert a==17 and bytes(cpu.mem_read(b,c))==b'1'
        ret=1
    elif name=='close':assert a==17
    else:raise AssertionError(name)
    cpu.reg_write(UC_ARM_REG_R0,ret)
cpu.hook_add(UC_HOOK_CODE,fake)
def call(name,*args):
    for reg,arg in zip(regs,args):cpu.reg_write(reg,arg)
    cpu.reg_write(UC_ARM_REG_SP,base+0x7f000)
    cpu.reg_write(UC_ARM_REG_LR,done)
    cpu.emu_start(exports[name],done,count=10000)
    assert cpu.reg_read(UC_ARM_REG_PC)==done
    return cpu.reg_read(UC_ARM_REG_R0)
assert call('ioctl',12,0x4602,buf)==0
assert value(buf+20)==1072*1448*2 and value(buf+44)==2144
assert call('ioctl',12,0x4600,buf)==0
assert value(buf)==1072 and value(buf+4)==1448 and value(buf+24)==16
assert call('ioctl',12,0x1234,buf)==42
cpu.mem_write(buf,b'/dev/input\0')
assert call('opendir',buf)==0
assert call('eink_init')==call('eink_refresh',0,0,1072,1448)==call('eink_wait')==0
assert messages==[b'KOBO_HA_INPUT_BLOCKED',b'KOBO_HA_FRAME_READY']
print('ARM passed. Private RGB565 geometry, input isolation, refresh notification and ioctl delegation.')
