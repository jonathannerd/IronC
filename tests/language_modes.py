"""C99, C11 and C17 preprocessing, syntax, header visibility and mode selection."""
from pathlib import Path
import subprocess
import sys
import tempfile

cc = Path(sys.argv[1]).resolve()
ref = sys.argv[2]
src = Path(__file__).resolve().with_suffix('.c')

def run(*cmd):
    r = subprocess.run(cmd,cwd=work,timeout=25,capture_output=True)
    assert r.returncode == 0 and not r.stderr,(cmd,r.returncode,r.stderr[:600])
    return r.stdout

def reject(text, mode):
    unit.write_text(text+'\n')
    out.write_bytes(b'preserved')
    r = subprocess.run([cc,mode,'-fintegrated-as','-c',unit,'-o',out],
                       cwd=work,timeout=15,capture_output=True)
    assert r.returncode==1 and not r.stdout and r.stderr,(mode,text,r)
    assert out.read_bytes()==b'preserved'
    if mode in ('-std=c99','-std=c11','-std=c17'):
        assert b': error:' in r.stderr,r.stderr
    else:
        assert b'unsupported C standard' in r.stderr,r.stderr

with tempfile.TemporaryDirectory() as tmp:
    work=Path(tmp)
    out=work/'result'
    unit=work/'mode.c'
    for standard,version in [('c99',199901),('c11',201112),('c17',201710)]:
        mode='-std='+standard
        define='-DEXPECT_VERSION='+str(version)
        assert not run(ref,mode,'-pedantic-errors',define,src,'-o',out)
        assert not run(out)
        for level in ('-O0','-O1'):
            assert not run(cc,mode,level,define,'--verify-each','-fintegrated-as',src,'-o',out)
            assert not run(out)
        print(standard,'header, syntax and macro checks passed at -O0 and -O1 and with the reference')
    unit.write_text('__STDC_VERSION__\n')
    for flags,version in (([],201710),(['-std=c18'],201710),(['-std=iso9899:2018'],201710),
                          (['-std=iso9899:2017'],201710),(['-std=iso9899:2011'],201112),
                          (['-std=iso9899:1999'],199901),(['-std=c17','-std=c99'],199901),
                          (['-std=c99','-std=c11'],201112)):
        assert run(cc,*flags,'-E',unit).strip()==f'{version}L'.encode(),flags
    # These spellings are reserved to the implementation. Probe only IronC's
    # lexer here. Apple Clang accepts C11 keywords as extensions in C99.
    names = '_Alignas _Alignof _Atomic _Generic _Noreturn _Static_assert _Thread_local'.split()
    unit.write_text('int main(void){int '+','.join(f'{name}={i}' for i,name in enumerate(names))+
                    ';return '+'+'.join(names)+'!=21;}\n')
    assert not run(cc,'-std=c99','-O1','--verify-each','-fintegrated-as',unit,'-o',out)
    assert not run(out)
    for name in names:
        for mode in ('-std=c11','-std=c17'):
            reject(f'int {name};',mode)
    for header in ('stdatomic','stdalign','stdnoreturn','uchar'):
        reject(f'#include <{header}.h>','-std=c99')
    newer = ['typedef int I;typedef int I;', 'struct S {struct {int n;};};',
             'struct S {union {int n;};};', '_Alignas(16) int x;', 'int x=_Alignof(int);',
             'int x=_Generic(1,int:1);', '_Static_assert(1,"ok");',
             '_Noreturn void f(void);', '_Thread_local int x;', '_Atomic int x;',
             'int f(int x[_Atomic 2]);', 'int * _Atomic p;', 'int x=sizeof(u8"x");',
             'int x=sizeof(U"x");', "int x=u'x';", "int x=U'x';"]
    for text in newer:
        reject(text,'-std=c99')
        for mode in ('-std=c11','-std=c17'):
            assert not run(cc,mode,'-fintegrated-as','--target=x86_64-linux-gnu','-c',unit,'-o',out)
    for option in ('-std=c90','-std=c23','-std=gnu17','-std=','-std=bogus'):
        reject('int x;',option)
    print(len(newer),'C11 features,',len(names),'keyword transitions, eight version selections and five unsupported modes passed')
