"""Independent compiler, ABI and driver regressions. Run from any directory."""
import os
import pathlib
import re
import subprocess
import sys
import tempfile
from reference import is_gcc

cc = pathlib.Path(sys.argv[1]).resolve()
ref = sys.argv[2]
flags = sys.argv[3:]
darwin = sys.platform == "darwin"
cases = 0

def run(*cmd, status=0, stdout=b'', env=None):
    r = subprocess.run(cmd, cwd=work, timeout=20, capture_output=True, env=env)
    assert (r.returncode == status and (stdout is None or r.stdout == stdout)
            and (status or not r.stderr)), (cmd, r.returncode, r.stdout[:500], r.stderr[:1000])
    return r

def check(code, status=0, stdout=b'', extra=()):
    global cases
    (work/'unit.c').write_text(code)
    exe = work / f'program{cases}'
    run(cc, *flags, 'unit.c', *extra, '-o', exe)
    run(exe, status=status, stdout=stdout)
    cases += 1

def reject(code):
    global cases
    (work/'bad.c').write_text(code)
    dest = work/'preserved'
    dest.write_bytes(b'old')
    p = run(cc,*flags,'bad.c','-o',dest,status=1)
    assert b'bad.c:' in p.stderr and dest.read_bytes() == b'old'
    assert not list(work.glob('preserved.*'))
    cases += 1

with tempfile.TemporaryDirectory() as tmp:
    work = pathlib.Path(tmp)
    check('int main(void){ int x=7; int y=3; do { y--; } while(y); return y?++x:x++; }',7)
    check('int main(void){int a[2][3]; int (*p)[3]=a; p[1][2]=9; return a[1][2]+sizeof a;}',33)
    check('int main(void){unsigned char x=255; signed char s=-5; return (++x==0 && s/2==-2 && s%2==-1)?47:0;}',47)
    check('int plus(int x){return x+1;} int main(void){int (*f)(int)=plus; return (*f)(f(23));}',25)
    for src in ['int main(void){return 1;} !', 'int f(void){continue;}', '/* open',
                'int main(void){ int x; int x; }', 'int f(int n); int main(void){return f();}']:
        reject(src)
    check('''#include <limits.h>
    #include <stdint.h>
    #include <math.h>
    #include <float.h>
    int main(void) {
        enum { N=8 };
        static char a[] = { "abc" "d", };
        char b[N] = "123";
        uintmax_t x = UINT64_MAX;
        return sizeof a!=5 || a[3]!='d' || b[7]!=0 || x!=ULONG_MAX || HUGE_VAL<=DBL_MAX;
    }''')
    check('''#include <stddef.h>
    struct R{char c; struct I { int x; double y; } a[3];};
    _Static_assert(offsetof(struct R, a[2].y)==48,"nested offset");
    int main(void){char buf[offsetof(struct R, a[1].x)];return sizeof buf;}''',24)
    reject('#include <stddef.h>\nstruct T{unsigned x:3;}; int f(void){return offsetof(struct T,x);}')
    stop=pathlib.Path(__file__).resolve().with_name('noreturn.c')
    check(stop.read_text(),42)
    for level in ('-O0','-O1'):
        body=run(cc,level,'--verify-each','--emit-ir',stop,stdout=None).stdout
        assert b'trap.i0' in body and (b'8675309' in body)==(level=='-O0'),body
        cases+=1
    reject('_Noreturn int x;')
    reject('typedef _Noreturn void Quit(int);')
    reject('int f(_Noreturn int v);')
    reject('_Noreturn void (*callback)(void);')
    check(pathlib.Path(__file__).with_name('extended.c').read_text())
    check(pathlib.Path(__file__).with_name('complex.c').read_text())
    for bad in ['int _Complex z;', 'double _Complex _Complex z;', '_Complex z;',
                'double _Complex z; int f(void){return z<0;}',
                'double _Complex z; int f(void){return z&1;}',
                'double _Complex z; int f(void){return z++;}',
                'float _Complex z; int f(void){return --z;}',
                'float _Complex z; void *f(void){return (void*)z;}',
                'double _Complex f(int *p){return (double _Complex)p;}',
                'double _Complex f(void); double _Complex z=f();',
                'const double _Complex z; void f(void){z=2;}']:
        reject(bad)
    check('double y=1.5L; int main(void){return y!=1.5;}')
    reject('long long double x;')
    reject('long float x;')
    reject('double y=1.5LL;')
    reject('long double x=1e5000L;')
    reject('int *f(long double x){return (int*)x;}')
    reject('long double f(void); long double x=f();')
    reject('int *x; int main(void){return +x!=0;}')
    check('long double a=1.125L; int main(void){return a+0.375l!=1.5 || sizeof a!=8;}',extra=['-mlong-double-64'])
    check('''#include <setjmp.h>
    jmp_buf b;
    void escape(void){longjmp(b,37);}
    int main(void){if(setjmp(b)==0)escape();else return 37;return 1;}''',37)
    prefix = '_' if darwin else ''
    (work/'probe.s').write_text(f""".text
.globl {prefix}align_probe
{prefix}align_probe:
 movq %rsp,%rax
 andl $15,%eax
 ret
.globl {prefix}saved
{prefix}saved:
 pushq %rbx
 pushq %r12
 pushq %r13
 pushq %r14
 pushq %r15
 movq $7,%rbx
 movq $11,%r12
 movq $13,%r13
 movq $17,%r14
 movq $19,%r15
 call {prefix}through
 addq %rbx,%rax
 addq %r12,%rax
 addq %r13,%rax
 addq %r14,%rax
 addq %r15,%rax
 popq %r15
 popq %r14
 popq %r13
 popq %r12
 popq %rbx
 ret
""" + ('' if darwin else '.section .note.GNU-stack,"",@progbits\n'))
    run(ref,'-c','probe.s','-o','probe.o')
    check('''long align_probe(int,int,int,int,int,int,int); long saved(void);
    int id(int i){return i;} long through(void){return align_probe(1,2,3,4,5,6,id(7));}
    int main(void){return saved()!=75;}''',extra=['probe.o'])
    # Interpose a recording driver. A user C file must never be a tool argument.
    tool='clang' if darwin else 'cc'
    import shutil
    shim = work/tool
    shim.write_text(f'#!/bin/sh\nprintf "%s\\n" "$@" >>args\nexec "{shutil.which(tool)}" "$@"\n')
    shim.chmod(0o755)
    env=dict(os.environ, PATH=str(work)+os.pathsep+os.environ['PATH'])
    (work/'file ; echo.c').write_text('int main(void){return 12;}')
    run(cc,*flags,'file ; echo.c','-o','app',env=env)
    args=(work/'args').read_text().splitlines()
    assert ('assembler' in args) == ('-fintegrated-as' not in flags)
    assert not any(a.endswith(('.c','.i','.ll')) for a in args)
    run(work/'app',status=12)
    run(cc,*flags,'--target=x86_64-linux-gnu','-c','unit.c','-o','cross.o')
    obj=(work/'cross.o').read_bytes()
    assert obj[:6]==b'\x7fELF\x02\x01' and obj[16:20]==b'\1\0>\0'
    cases += 2
    # GCC emits a historical ABI migration note for unions with long double.
    # Both implementations still have to interoperate in both directions.
    abi_partner = [ref, '-Wno-psabi'] if is_gcc(ref) else [ref]
    for direction in (0,1):
        objs=[]
        for j,part in enumerate(('caller','callee')):
            tool=[cc,*flags] if direction==j else abi_partner
            obj=f'{part}{direction}.o'
            run(*tool,'-c',pathlib.Path(__file__).resolve().with_name(f'abi_{part}.c'),'-o',obj)
            objs.append(obj)
        run(ref,*objs,'-o',f'abi{direction}')
        run(work/f'abi{direction}')
        cases+=1
    check('''#include <stdio.h>
    int main(void){double d=4.25; float f=1.5f; printf("%.2f %ld\\n",d+f,(long)(d*f));return 0;}''',stdout=b'5.75 6\n')
    check('''#define APPLY(F,...) F(__VA_ARGS__)
    #define PASS(x) x
    #define ADD(x,y) ((x)+(y))
    #define SELF SELF
    #if !defined(OFF) && (2*3==6)
    int main(void){int SELF=7;return APPLY(ADD, PASS(SELF),
    3);}
    #else
    #error incorrect branch
    #endif''',10)
    check('''#include <stddef.h>
    typedef union { long x; int y; } U;
    typedef struct {char c; U u; int z;} A;
    int main(void){A a={.z=9,.u={.x=11}}; return a.z+a.u.y+offsetof(A,z)+sizeof(U);}''',44)
    check('''int next(void){static int a[4]={[3]=17,[1]=3};return ++a[1]+a[3];}
    int main(void){int n=next();return n+next();}''',43)
    reject('int main(void){const int a=2;const int *p=&a; *p=4;}')
    fold=pathlib.Path(__file__).resolve().parents[1]/'acceptance/06_optimizer/fold.c'
    before=run(cc,'--emit-ir','-O0',fold,stdout=None).stdout
    after=run(cc,'--emit-ir','-O1','--verify-each',fold,stdout=None).stdout
    assert b'*.i32' in before and b'999' in before
    assert b'*.i32' not in after and b'999' not in after and b'const.i32 200' in after
    cfg=run(cc,'--emit-cfg','-O1',fold,stdout=None).stdout
    assert b'digraph' in cfg and b'->' in cfg
    (work/'read.c').write_text('int f(volatile int *p){*p; return 0;}')
    ir=run(cc,'--emit-ir','-O1','read.c',stdout=None).stdout
    assert b'load.i32' in ir
    cases+=3
    check('''int visited; int mark(int *a){++visited;return *a+=2;}
    int main(void){int n=3; int *alias=&n; mark(alias); 0&&mark(alias);
    return n+visited;}''',6)
    check('''int main(void){int a=1,b=2; for(int i=0;i<9;i++){int old=a;a=b;b=old;}
    return 10*a+b;}''',21)
    check('''int main(void){int n=3;int *p=&n;
    int x=(*p)?(n=7):(n=9); if(x==7) n+=3; else n=1; return n;}''',10)
    check('''int n;
    int f(int i){++n;return i;}
    int main(void){int s=0;
      for(int i=0;i<5;i++){
        switch(f(i)){
          case 0:s+=1;
          case 1:s+=3;break;
          default:s+=8;break;
          case 3:continue;
        }
        ++s;
      }
      return s+n;
    }''',32)
    check('''int main(void){int a=0; goto end; start: a+=4; end: if(a<19) goto start; return a;}''',20)
    check('''#include <stdbool.h>
    typedef struct {int j; long l;} T;
    _Static_assert(_Alignof(T)==8,"alignment");
    int main(void){T *p=&(T){.l=42}; bool x=256;
    return p->l+x+(bool)0.5;}''',44)
    reject('int f(void){goto missing;return 0;}')
    reject('int f(int a){switch(a){case 5:case 2+3:return 0;}return 1;}')
    reject('_Static_assert(0,"failure");')
    loops=fold.parents[1]/'02_control/loops.c'
    ssa=run(cc,'--emit-ssa',loops,stdout=None).stdout
    assert b'phi.i32 [B' in ssa
    cases+=1
    # Only 'live' reaches a read. 'local' is overwritten on every path.
    check('''int join(int a,int b) {
        int local, live;
        if(a){local=3;live=2;} else {local=4;live=7;}
        local=10;
        if(b) return local*live;
        return 0;
    }
    int main(void){return join(0,1)+join(1,1)+join(1,0);}''',90)
    ir=run(cc,'--emit-ssa','unit.c',stdout=None).stdout
    assert ir.count(b'phi.i32 [B')==1,ir
    cases+=1
    # A loop both reads and writes its old version. One path performs a swap.
    check('''int main(void){
        int a=2,b=3;
        for(int i=0;i<6;i++){
            if(i%2){int t=a;a=b;b=t;}else{a+=b;b++;}
        }
        return a*10+b;
    }''',115)

    # The shared header supplies an inline definition to two translation units.
    # Only the later extern declaration makes the second unit emit its body.
    (work/'shared.h').write_text('''inline int shared(int x) {
        static const int n=2;
        return x+n;
    }''')
    (work/'use.c').write_text('''#include "shared.h"
    int (*fp)(int)=shared;
    int user(int x){return shared(x);}''')
    (work/'define.c').write_text('''#include "shared.h"
    int extern shared(int);
    int user(int);
    extern int (*fp)(int);
    int main(void){return fp==shared ? user(18)+shared(20) : 1;}''')
    for part in ('use','define'):
        run(cc,*flags,'-c',part+'.c','-o',part+'.o')
    run(cc,*flags,'use.o','define.o','-o','two-inline')
    run(work/'two-inline',status=42)
    ir=run(cc,'--emit-ir','use.c',stdout=None).stdout
    assert b'func shared' not in ir and b'func user' in ir,ir
    cases+=1
    check('''int f(int);
    int inline f(int register i){return i+1;}
    inline extern int g(int x){return f(x);}
    int static inline local(void){return 41;}
    int main(void){return g(local());}''',42)
    check('''static int k;
    inline int bump(void){static int a=1; k+=a++; return k;}
    extern int bump(void);
    int main(void){bump(); return bump();}''',3)
    for bad in ['inline int x;', 'inline int main(void){return 0;}',
                'inline int f(int);', 'int inline (*ptr)(int);',
                'inline int f(void){static int i; return i;}',
                'static int n; inline int f(void){return n;}',
                'static int g(void); inline int f(void){return g();}',
                'typedef inline int T(void);', 'static extern int n;',
                'int f(int static x){return x;}', 'int register x;']:
        reject(bad)
    check('''static inline int add(register int a){return a+__func__[0]-'a';}
    #line 40 "virtual.c"
    int main(void){return add(__LINE__)+(__FILE__[0]=='v');}''',41)
    check('''typedef struct { int a[3]; } Row;
    static Row r[3]={[2].a[1]=7};int main(void){return r[2].a[1];}''',7)
    check('''#include <stdbool.h>
    bool test(bool x){return x;}
    int main(void){bool a=false; return a || test(false) || !test(true);}''')
    reject('void f(void){} void g(void){return f();}')
    check('void f(void){} void g(void){return f();} int main(void){g();return 0;}',extra=['-fvoid-return'])
    check('''int f(int b){int k;if(b) k=5;else k=5;return k*8+2;}
    int main(void){return f(0)+f(1);}''',84)
    join=run(cc,'--emit-ir','-O1','unit.c',stdout=None).stdout.split(b'func main')[0]
    assert b'const.i32 42' in join and b'*.i32' not in join
    cases+=1
    check('''int bump(int *v){return ++*v;}
    int test(int m){int n=2;int x=3;int y=4;
      for(int i=0;i<m;i++){int t=x;x=y;y=t;if(i%3==1)n=bump(&x);else n+=y;}
      return n+x*3+y*5;}
    int main(void){return test(5);}''',40)
    check('''int f(int x,int y,int z){return x+(y+(z+(x+(y+(z+(y+x))))));}
    int main(void){return f(1,2,3);}''',15)
    check('''int visits;int effect(int x){visits++;return x*3;}
    int main(void){int n=2;int acc=0;for(int i=0;i<6;i++) {
        if(i%2==0) acc+=effect(n)+n*7;
        else acc-=n;
    } return acc+visits;}''',57)
    # Supplying the input through another path must not destroy it.
    src=work/'unit.c'
    old=src.read_bytes()
    r=run(cc,'unit.c','-o','./unit.c',status=1)
    assert src.read_bytes()==old and b'input' in r.stderr
    cases+=1
    check(pathlib.Path(__file__).with_name('conversion.c').read_text(),stdout=b'2.00 7 2.50 2147483647\n')
    check('''static float f=2.5 + 0.25; static int a=(int)3.5;
    static double d=-1.5 * 4;
    int main(void){unsigned char c=255; c+=2; short x=3; x*=1.75;
    return (d==-6.0 && a==3 && f==2.75f && c==1 && x==5)?21:9;}''',21)
    reject('typedef struct {int i;} S;int main(void){S p=1;}')
    check('''struct S{unsigned x:3; int y:5; unsigned :0; unsigned z:10;};
    static struct S v={.y=-5,.x=6,.z=913};
    int main(void){int n=12; int p=v.x++;int q=(v.x=n);
    return sizeof(v)==8 && p==6 && q==4 && v.y==-5 && v.z==913 && v.x==4?42:1;}''',42)
    reject('struct S{int i:2;}; int f(void){struct S s; return sizeof s.i;}')
    reject('struct S{unsigned i:33;};')
    reject('struct S{unsigned i:8;};void f(void){struct S s; &s.i;}')
    check('''#define id(x) _Generic((x), int: 2, char:3, signed char:4, long long:5, long:6, default:7)
    int main(void){int n=1;int v=id(n++)+id(1L)+id(1LL)+id((char)0)+id((signed char)0)+id(0.5);
    return n+v;}''',28)
    check('''int main(void){int a=0; _Generic(a, int:a, default:a)=42; return a;}''',42)
    check('''struct F{ _Bool a:1; _Bool b:1; };
    int main(void){struct F f={0,1};int a=f.a; f.a=2; return a*4+f.a+2*f.b;}''',3)
    reject('int f(int);int f(double);')
    reject('int main(void){const int a=2; int *p=&a; *p=9;}')
    reject('int main(void){int x=1;double *p=&x;}')
    reject('int main(void){return _Generic(1, int:1, signed:2);}')
    reject('int main(void){return _Generic(1, double:1);}')
    reject('int f(int n){typedef int V[n]; return _Generic(1, V*:0,default:1);}')
    reject('int f(int n){typedef int V[n]; return _Generic(1, V**:0,default:1);}')
    reject('struct X { int b:3; }; int x=sizeof (struct X){1}.b;')
    check(pathlib.Path(__file__).with_name('compound.c').read_text())
    qualifiers=pathlib.Path(__file__).resolve().with_name('qualifiers.c')
    check(qualifiers.read_text())
    ast=run(cc,'--emit-ast',qualifiers,stdout=None).stdout
    assert b'var b : i32* const restrict' in ast and b'var out : i32* restrict' in ast
    assert b'volatile _Atomic i32' in ast
    cases+=1
    for bad in ['restrict int n;', 'int restrict *p;', 'int (*restrict callback)(void);',
                'typedef int (*Callback)(int); restrict Callback f;',
                'typedef int *Ptr; _Atomic(Ptr restrict) p;',
                'typedef int *Ptr; extern Ptr restrict p; extern Ptr p;',
                'int *restrict p; int **view=&p;',
                'int i; _Atomic int *a=&i;',
                '_Atomic int a; volatile int *v=&a;',
                'int f(int *p, _Atomic int *q){return p==q;}',
                'int f(int *p, _Atomic int *q){return *(1?p:q);}',
                'extern _Atomic int *p; extern volatile int *p;']:
        reject(bad)
    check('''typedef struct Data Data; int read(const Data *p);
    static const Data *alias;
    struct Data {int key;};
    int read(const Data *p){alias=p;return alias->key;}
    int main(void){Data d={42}; return read(&d);}''',42)
    check('''#include <stdalign.h>
    #include <stddef.h>
    typedef struct {char c; alignas(16) long x;} R;
    alignas(16) static int g;
    int main(void){char c=3;alignas(16) int a=5;R r={0,7};
    if(alignof(R)!=16 || sizeof(R)!=32 || offsetof(R,x)!=16) return 1;
    if(((long)&g%16) || ((long)&a%16) || ((long)&r%16)) return 2;
    return a+r.x+c;}''',15)
    reject('_Alignas(3) int x;')
    reject('_Alignas(1) long x;')
    run(cc,*flags,'-c',pathlib.Path(__file__).resolve().with_name('atomic.c'),'-o','atomic.o')
    run(ref,'-pthread',pathlib.Path(__file__).resolve().with_name('threads.c'),'atomic.o','-o','threads')
    run(work/'threads')
    cases+=1
    check(pathlib.Path(__file__).with_name('atomic_widths.c').read_text())
    check(pathlib.Path(__file__).with_name('atomic_records.c').read_text())
    for bad in ['struct A {long x,y;}; _Atomic(struct A) a;',
                'struct A {char x[3];}; _Atomic(struct A) a;',
                'struct A {int x; char data[];}; _Atomic(struct A) a;',
                'struct A; _Atomic(struct A) a;',
                'struct A {int x;}; _Atomic(struct A) a; void f(void){a.x=3;}',
                'struct A {int x;}; _Atomic(struct A) a; int f(void){return a.x;}']:
        reject(bad)
    # Read each fixture explicitly. check() reuses unit.c for other programs.
    run(cc,'-O1','-S',pathlib.Path(__file__).resolve().with_name('atomic_records.c'),'-o','records.s')
    records=(work/'records.s').read_bytes()
    assert all(b'lock cmpxchg'+s in records for s in (b'b',b'w',b'l',b'q'))
    cases+=1
    run(cc,'-O1','-S',pathlib.Path(__file__).resolve().with_name('atomic_widths.c'),'-o','widths.s')
    asm=(work/'widths.s').read_bytes()
    assert b'lock cmpxchgb' in asm and b'lock xaddw' in asm and asm.count(b'mfence')==2
    cases+=1
    reject('#include <stdatomic.h>\nint i; int f(void){return atomic_load(&i);}')
    reject('#include <stdatomic.h>\nconst atomic_int i; void f(void){atomic_store(&i,2);}')
    reject('#include <stdatomic.h>\natomic_int i; long e; int f(void){return atomic_compare_exchange_strong(&i,&e,1);}')
    reject('#include <stdatomic.h>\n_Atomic(int*) i; void f(void){atomic_fetch_add(&i,1.25);}')
    reject('_Atomic(const int) a;')
    check('_Atomic(double) a; int main(void){a=2.5; return a!=2.5;}')
    check('_Atomic int x;int f(void){return x*=2;} int main(void){x=21;return f();}',42)
    check(pathlib.Path(__file__).with_name('atomic_real.c').read_text())
    reject('_Atomic(long double) a;')
    reject('#include <stdatomic.h>\n_Atomic double a; int f(void){return atomic_fetch_add(&a,1.0);}')
    reject('_Atomic double a; int f(void){return a%=2;}')
    # These names share a bucket in the compiler's polynomial name hash.
    check("""#define Aa 18
    #define BB 13
    int a=Aa;
    #undef Aa
    int Aa=4;
    int main(void){int b=BB;{int Aa=7;b+=Aa;}return b+Aa+a;}""",42)
    (work/'line.c').write_bytes(b'int x = '+b'\\\n'+b'\\\r\n'+b'  xyz;')
    assert b'line.c:3:3:' in run(cc,*flags,'-S','line.c',status=1).stderr
    cases+=1
    check('''#include <stddef.h>
    typedef struct { char k; union { long n; struct { int x; int y; }; }; } R;
    _Static_assert(offsetof(R,y)==12,"anonymous offset");
    static R a={.k=9,.x=7,.y=11};
    int main(void){R b={.n=23};return a.x+a.y+b.n+1;}''',42)
    check('''#include <stdlib.h>
    #include <stddef.h>
    struct Packet { _Static_assert(sizeof(int)==4,"int"); int n; double v[]; };
    int main(void){struct Packet *p=malloc(sizeof *p + 3*sizeof(double));
    p->n=3;p->v[2]=23;int n=p->v[2]+p->n+sizeof *p+offsetof(struct Packet,v);
    free(p);return n;}''',42)
    check('''struct A {int a[2];int b;};
    static int x[][3]={1,2,3,4,5,6,7};
    int main(void){struct A a[2]={1,2,3,4,5,6};struct A b[2]={a[0],a[1]};
    return x[2][1]+x[2][0]+x[1][2]+b[0].b+b[1].a[1];}''',21)
    check('''struct R{int v[3]; int x;};
    int main(void){struct R r={4,7,.x=31};return r.v[0]+r.v[1]+r.v[2]+r.x;}''',42)
    for source in ['struct T {int a[];};', 'struct T {int n; int a[]; int k;};',
                   'union T {int n; int a[];};','struct T{int n;int a[];} data[2];',
                   'struct T {int k; int a[];} t={1,{2}};',
                   'struct T {int k; union {long v; int k;};};',
                   'struct T; union T { double f; };']:
        reject(source)
    # Before the LP64 rank fix this returned 1, Clang x86-64 returned 4.
    check('''#define type(x) _Generic((x),long long:1,unsigned long long:2,default:0)
    int main(void){return type(5000000000LL)+type(1L+2LL)+type(0xffffffffffffffffULL);}''',4)
    check('''#include <stddef.h>
    #if 0xffffffff < -1
    #error preprocessor integers have intmax_t rank
    #endif
    int main(void){int x=42;int *p=0;return *(p?NULL:&x);}''',42)
    check('''int main(void){int x=7;const int y=42;
        return _Generic(x?&x:&y, const int *:42,default:0);}''',42)
    for src in ['int main(void){int x=0;const int y=2;*(x?&x:&y)=3;return x;}',
                'struct T{ const int x; };void f(struct T a,struct T b){a=b;}',
                'struct T{int n;};void f(struct T a){if(a)return;}',
                'int f(int *p,long *q){return p-q;}',
                'int f(int *p){return p==42;}',
                'int f(int *p){return *(p?p:1);}',
                'int a[0.0];', 'int x=42lL;', 'int x=1luL;',
                'unsigned long x=18446744073709551616UL;','long x=9223372036854775808;',
                'float x=0x1.8;', 'float x=1.0e+;', 'double x=1.0e999;']:
        reject(src)
    check('''int main(void){ extern int value; int plus(int); return plus(value); }
    int value=37; int plus(int n){return n+5;}''',42)
    check('''int v=13; int main(void){ int v=5; int n=v;
    {extern int v; n+=v;} return n+v;}''',23)
    check('''typedef int A; typedef int A;
    int a[4]; int a[]={2,3}; int main(void){A x=sizeof a;return x+a[1]+a[3];}''',19)
    check('''int a[]; int main(void){return a[0];}''')
    check('''static int x=42; int main(void){extern int x;return x;}''',42)
    for src in ['void obj;','struct T obj;', 'static extern int x;', 'extern int x; static int x;',
                'const int x; int x;', 'int f(void){extern int x=1;return x;}',
                'int main(void){{extern int x;}return x;} int x=1;',
                'int foo(void){extern int x;return x;} double x;',
                'typedef const int T; typedef int T;']:
        reject(src)
    check(pathlib.Path(__file__).with_name('vla.c').read_text())
    ir=run(cc,'--emit-ir','-O1','--verify-each','unit.c',stdout=None).stdout
    assert b'stack_alloc' in ir and b'stack_restore' in ir
    cases+=1
    check('''int sum(int n){int a[n];a[0]=42;return a[0];}
    int main(void){return sum(3);}''',42)
    check('''int f(int n){int a[n][n+1]; int (*p)[n+1]=a;
    p[n-1][n]=4; int i=0;
    if(sizeof a[i++]!=4UL*(n+1) || i!=1) return 1;
    if(sizeof(int[n++])!=20 || n!=6) return 2;
    typedef int Row[n++]; Row x, y; x[2]=y[2]=7;
    if(sizeof x!=24 || sizeof y!=24 || sizeof(Row)!=24 || n!=7) return 3;
    return x[2]+y[2]+a[4][5];}
    int main(void){return f(5);}''',18)
    check('''int main(void){int n=3;int a[n],b[3][n];int s=0;
    for(int i=0;i<n;i++){a[i]=i; b[i][i]=i+2; s+=a[i]+b[i][i];}
    return s+sizeof b+sizeof a;}''',60)
    for src in ['int n; int a[n];','int f(int n){static int a[n];return 1;}',
                'int f(int n){int a[n]={0};return 1;}',
                'int f(int n){goto L; int a[n]; L: return 2;}',
                'int f(int n){switch(n){int a[n];case 2:return 1;}return 0;}',
                'int f(int n){goto L; {typedef int A[n];L:return sizeof(A);}}',
                'int f(int n){int a[n][];return 0;}',
                'int f(int n){int a[0];return 0;}']:
        reject(src)
    check('''int sum(int,int,int [*][*]);
    int sum(int n,int m,int a[static n][m]){
        int s=0;
        for(int i=0;i<n;i++)for(int j=0;j<m;j++)s+=a[i][j];
        return s+sizeof a[0];
    }
    int check(int n,int data[static restrict ++n]){return n+data[n-1];}
    int main(void){int a[2][3]={{1,2,3},{4,5,6}};return sum(2,3,a)+check(2,a[1]);}''',42)
    check('''int n=99;int f(int n, int x[][n]){n=1;return sizeof x[0]+x[1][2];}
    int main(void){int a[2][3]={{0},{0,0,30}};return f(3,a);}''',42)
    check('''int f(int n, int (*p)[n]){return (*p)[n-1];}
    int main(void){int arr[2]={4,42};return f(2,&arr);}''',42)
    for src in ['int f(int a[*]){return 0;}', 'int f(int a[static]);',
                'int f(int n,int a[const n]){a++;return 0;}',
                'int f(int n,int a[n][static 2]);', 'int f(int n, int n);',
                'int f(int n); int a[n];', 'int f(void x);']:
        reject(src)
    # Repeated calls must reuse homes without clobbering live arguments.
    many = "x=step(x,x+1,x+2,x+3,x+4,x+5,x+6,inc(x+6));\n"*80
    check("""static unsigned inc(unsigned x){return x+1;}
    static unsigned step(unsigned a,unsigned b,unsigned c,unsigned d,
                         unsigned e,unsigned f,unsigned g,unsigned h){
        return a+b+c+d+e+f+g+h;
    }
    static unsigned work(unsigned x){""" + many + """
        return x;
    }
    int main(void){unsigned x=42;for(int i=0;i<80;i++)x=x*8+28;
        return work(42)!=x;}""")
    run(cc,'-O1','--verify-each','-S','unit.c','-o','frames.s')
    assembly=(work/'frames.s').read_bytes()
    frames=re.findall(rb'movq %rsp, %rbp\s+subq \$(\d+), %rsp',assembly)
    assert len(frames)==4 and max(map(int,frames))<=256,frames
    cases+=1
    check("""int visited; volatile int v; _Atomic int a;
    int tick(void){++visited;return 9;}
    int main(void){int n=tick()*0; n+=0&tick(); n+=tick()%1;
        n+=0*v; n+=a&0;return visited+n;}""",3)
    ir=run(cc,'--emit-ir','-O1','--verify-each','unit.c',stdout=None).stdout
    main=ir.split(b'func main')[1]
    assert main.count(b'call.')==3 and main.count(b'load.i32')>=3
    assert b'*.i32' not in main and b'%.i32' not in main
    cases+=1
    # Larger than the SSA limit, with noncontiguous label numbers after pruning.
    big=''.join(f"if(n=={i})x+={i}u;if(0)x++;\n" for i in range(560))
    check("unsigned f(unsigned n){unsigned x=0;"+big+
          "return x;} int main(void){return f(519)!=519||f(640)!=0;}")
    check(pathlib.Path(__file__).with_name('characters.c').read_text())
    check(pathlib.Path(__file__).with_name('identifiers.c').read_text())
    spelling = pathlib.Path(__file__).with_name('spelling.c').read_text()
    check(spelling)
    check(spelling.replace('\n', '\r\n'))
    check(spelling.replace('\n', '\r'))
    (work/'spell.c').write_text('%:define P(a,b) a %:%: b\nP(<,:) ??( :> ??)\n')
    run(cc, *flags, '-E', 'spell.c', stdout=b'<: [ :> ]\n')
    cases += 1
    bad = 'int main(void) ??< return unknown; ??>'
    (work/'bad.c').write_text(bad)
    p = run(cc,*flags,'-S','bad.c','-o','bad.s',status=1)
    assert f'bad.c:1:{bad.index("unknown")+1}:'.encode() in p.stderr, p.stderr
    cases += 1
    for bad in [r'\u0301x', r'\u1dc0', r'\u20d0', r'\ufe20', r'\u0061', r'\ud800',
                r'\U00110000', r'\U0001fffe', r'\U000f0000', r'a\u3000', r'\u12', r'\u00D7']:
        reject('int '+bad+';')
    for src in [r'int a[]=U"x";', 'char x[]=L"y";', 'int x=u8\'x\';',
                r'char x[]="\u123";', r'char x[]="\ud800";', r'char x[]="\U00110000";',
                r'char x[]="\x100";', r'char x[]="\400";', r'char x[]="\u0041";',
                r'unsigned short a[]=u"\x10000";',r'unsigned int a[]=U"\x100000000";',
                r'int x[]=L"x" u"y";',r'char y[]=u8"x" U"z";', "int x=u'🙂';",
                'unsigned short u[1]=u"🙂";', '_Bool a[]="abc";']:
        reject(src)
    print(f'{cases} independent checks passed')
