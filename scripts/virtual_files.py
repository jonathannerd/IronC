"""Tiny in-memory regular-file model used only by Linux compiler tests.

No guest request can open a host file. The caller supplies all initial bytes.
"""
import posixpath
import random

class VirtualFiles:
    def __init__(self, sources, *, large_build=False):
        self.max_bytes = (96 if large_build else 32)*1024*1024
        self.files = {self.path(k):bytearray(v) for k,v in sources.items()}
        self.fd = {}
        self.dirs = set()
        self.rng = random.Random(7291)  # deterministic temporary names in this test only
        self.stderr = bytearray()
        self.stdout = bytearray()

    @staticmethod
    def path(name):
        return posixpath.normpath(posixpath.join('/work',name))

    def string(self,cpu,p):
        buf=bytearray()
        for i in range(4096):
            byte=cpu.mem_read(p+i,1)
            if byte==b'\0':
                return self.path(buf.decode())
            buf.extend(byte)
        raise ValueError('unterminated path')

    def syscall(self,cpu,n,a,b,c):
        if n==318: # getrandom
            if b!=6 or c:
                raise ValueError("unexpected request")
            cpu.mem_write(a,bytes(self.rng.randrange(256) for _ in range(b)))
            return b
        if n==2: # open
            name=self.string(cpu,a)
            if name not in self.files:
                if not (b&64):
                    return -2
                self.files[name]=bytearray()
            elif b&128:
                return -17
            if b&512:
                self.files[name].clear()
            fd=3
            while fd in self.fd:
                fd+=1
            # An open descriptor refers to the original file even after
            # unlink, replacement or rename. Only the directory loses the name.
            self.fd[fd]=[name,0,b,self.files[name]]
            return fd
        if n==89: # readlink for realpath
            name=self.string(cpu,a)
            if not name.startswith('/proc/self/fd/'):
                return -22
            target=self.fd[int(name.split('/')[-1])][0].encode()[:c]
            cpu.mem_write(b,target)
            return len(target)
        if n in (82,83,84,87,90): # rename, mkdir, rmdir, unlink, chmod
            name=self.string(cpu,a)
            if n==83:
                if name in self.dirs: return -17
                self.dirs.add(name)
            elif n==84:
                if name not in self.dirs: return -2
                self.dirs.remove(name)
            elif n==87 and name in self.dirs:
                return -21
            elif name not in self.files:
                return -2
            elif n==82:
                self.files[self.string(cpu,b)]=self.files.pop(name)
            elif n==87:
                del self.files[name]
            return 0
        if n==3:
            return 0 if self.fd.pop(a,None) else -9
        if n==1 and a in (1,2):
            stream=self.stdout if a==1 else self.stderr
            if len(stream)+c>4*1024*1024:
                raise ValueError('oversized output')
            stream.extend(cpu.mem_read(b,c))
            return c
        if n not in (0,1,8):
            raise RuntimeError(f"unmodeled syscall {n}")
        if a not in self.fd: return -9
        name,pos,flags,file=self.fd[a]
        if n==8:
            offset=b if b<2**63 else b-2**64
            if c>2: return -22
            new=(0,pos,len(file))[c]+offset
            if new<0 or new>self.max_bytes: return -22
            self.fd[a][1]=new
            return new
        if n==0:
            if flags&3==1: return -9
            data=bytes(file[pos:pos+c])
            if data: cpu.mem_write(b,data)
            self.fd[a][1]+=len(data)
            return len(data)
        if flags&1024:
            pos=len(file)
        if not flags&3 or pos+c>self.max_bytes: return -9
        if pos>len(file): file.extend(bytes(pos-len(file)))
        file[pos:pos+c]=cpu.mem_read(b,c)
        self.fd[a][1]=pos+c
        return c

def guest(binary,args,files,out,*,large_build=False,stats=None):
    from elf_runner import emulate
    fs=VirtualFiles(files,large_build=large_build)
    # The watchdog bounds each execution. Disabling per-instruction tracing
    # makes the large translation units substantially faster in Unicorn.
    rc=emulate(binary,[binary.name,*args],budget=0,fs=fs,large_build=large_build,stats=stats)
    if rc or fs.stdout or fs.stderr or fs.fd or fs.dirs:
        raise RuntimeError((binary,args,rc,fs.stdout[:400],fs.stderr[:800],list(fs.fd),fs.dirs))
    key=fs.path(out)
    if set(fs.files)!={fs.path(p) for p in files}|{key}:
        raise RuntimeError(('guest temporary files survived',set(fs.files)-{fs.path(p) for p in files}))
    return bytes(fs.files[key])
