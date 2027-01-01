"""C17 type specifier permutations, typedef constraints and reserved names."""
from itertools import permutations
from pathlib import Path
import re
import subprocess
import sys
import tempfile
from reference import clang_reference

cc = Path(sys.argv[1]).resolve()
ref = sys.argv[2]
types = [
    "signed char", "unsigned char", "signed short int", "unsigned short int",
    "signed int", "unsigned int", "signed long int", "unsigned long int",
    "signed long long int", "unsigned long long int", "long double",
    "float _Complex", "double _Complex", "long double _Complex",
]
spellings = [(canonical, ' '.join(ordered)) for canonical in types
             for ordered in sorted(set(permutations(canonical.split())))]
source = []
for j,(canonical,spelling) in enumerate(spellings):
    source.append(f'typedef {spelling} T{j};')
    source.append(f'_Static_assert(_Generic((T{j} *)0, {canonical} *: 1, default: 0), "T{j}");')
source.append('''
#include <stddef.h>
enum Bounds { Low = -2147483648L, Next, High = 2147483647U, Reset = (int)3.75, Last, };
_Static_assert(Low == -2147483647-1 && Next == -2147483647, "lower limit");
_Static_assert(High == 2147483647 && Last == 4, "reset after maximum");
_Static_assert((int)1.75, "integer cast");
int enum_case(int n) {switch(n){case (int)3.75: return Last;default: return High;}}
extern int first_global;
_Alignas(16) int first_global;
extern int another[4];
_Alignas(16) int another[];
extern int another[];
static int access(register int *p) {
    register struct {int x; int *ptr;} r = {40,p};
    int *q = &*r.ptr;
    return r.x + *q;
}
struct Later;
static struct Later (*forward);
struct Later {int value;};
_Static_assert(sizeof(*forward)==4, "forward tag");
typedef int Sequence[];
typedef signed int Sequence[];
typedef int Numbers[2];
typedef int Numbers[2];
typedef int Function(int *, const int);
typedef signed Function(int data[static 2], int);
typedef int (*Callback)(int (*)[4]);
typedef int (*Callback)(int (*)[4]);
typedef enum Code { SUCCESS, FAILURE } Code;
typedef enum Code Code;
static Sequence one = {3}, two = {4,5};
static int (grid[3])[2] = {{0,1},{2,3},{4,5}};
static int ((nested[2])[3])[4];
_Static_assert(sizeof(one)==4 && sizeof(two)==8, "independent bounds");
_Static_assert(sizeof(grid)==24 && sizeof(nested)==96, "array parentheses");
static int invoke(int (int), int);
static int invoke(int operation(int), int input) {return operation(input);}
static int twice(int x) {return x*2;}
// A later compatible prototype must leave the definition's IR signature intact.
int *identity(int *x) {return x;}
extern int *identity(int *);
struct Layout {
    char head;
    int _Alignas(8) first;
    _Alignas(8) const _Alignas(16) int second;
    _Alignas(0) union { long number; int bits; };
};
_Static_assert(offsetof(struct Layout,first)==8 && offsetof(struct Layout,second)==16, "offsets");
_Static_assert(offsetof(struct Layout,number)==24 && sizeof(struct Layout)==32, "size");
_Static_assert(_Alignof(struct Layout)==16, "alignment");
struct Chain {int key; const struct Chain *next; int tail;};
static int inspect(int n) {
    _Alignas(int (*)(int)) char c;
    _Alignas(int[n++]) int x;
    _Static_assert(_Alignof(int[n++][2])==4, "unevaluated");
    struct Chain child = {1,0,42}, top = {2,&child,0};
    Sequence a={42}, b={6,7,8};
    int (v[2])[n++];
    v[1][2]=40;
    another[3]=2;
    return access(identity(&another[3]))!=42 || (unsigned long)&first_global%16 ||
        (unsigned long)another%16 || sizeof(another)!=16 || n!=4 || sizeof(v)!=24 || v[1][2]!=40 || sizeof(a)!=4 || sizeof(b)!=12 ||
        b[1]!=7 || invoke(twice,grid[2][1])!=10 || two[1]!=5 || (unsigned long)&c%8 || (unsigned long)&x%4 ||
        sizeof(*top.next)!=sizeof(top) || top.next->tail!=42;
}
typedef void Nothing;
typedef int Fun(Nothing);
typedef int Line[2];
static Line data = {40, 2};
static Line *row(Nothing) {return &data;}
static int answer(Nothing) {return (*row())[0]+(*row())[1];}
static Fun *select_fun(Nothing) {return answer;}
static Fun *callback = (void *)(2-2);
static int null_callbacks(int on) {
    Fun *choice = on ? select_fun() : (void *)(6-6);
    if (callback != (void *)(4-4) || choice == (void *)(3-3)) return 1;
    return choice()!=42;
}
#define SPELL(x) #x
static char const unsigned maxbyte = 255;
int main(void) {
    char volatile signed negative = -1;
    return inspect(3) || null_callbacks(1) || select_fun()()!=42 || SPELL(while)[1]!='h' || maxbyte!=255 || negative>=0;
}
''')
keywords = """_Alignas _Alignof _Atomic _Bool _Complex _Generic _Imaginary _Noreturn
_Static_assert _Thread_local auto break case char const continue default do double else enum
extern float for goto if inline int long register restrict return short signed sizeof static
struct switch typedef union unsigned void volatile while""".split()
cases = [f'enum E {{ {word} = 1 }};' for word in keywords]
cases += [f'typedef {bad} Wrong;' for bad in
          ['long char','unsigned void','int _Bool','short struct S {int x;}',
           'unsigned _Bool','signed _Bool','int char','unsigned enum E {abc}',
           'char unsigned signed','double unsigned','long float','unsigned double',
           'long long double','float int','_Bool short','int _Complex','long long long']]
cases += ['typedef int A[2]; A f(void);', 'typedef int Fn(void); Fn f(void);',
          'typedef void V; int f(V v);', 'typedef void V; int f(V,int);',
          'typedef void V; int f(V); int g(void){return f(1);}',
          'typedef double D; D long x;', 'typedef double D; D _Complex x;',
          'int goto;', 'int main(void){int break;return 0;}', 'struct S {int for;};']

cases += ['_Alignas(void) int x;', '_Alignas(int[]) int x;', '_Alignas(int(void)) int x;',
          'int f(void){return _Alignof(int[]);}', 'struct A; _Alignas(struct A) char x;',
          '_Alignas(0) typedef int I;', '_Alignas(0) int f(void);', 'int f(_Alignas(0) int x);',
          'int f(void){_Alignas(0) register int p;return 0;}', 'struct A {_Alignas(0) int b:2;};',
          '_Alignas(0.0) int x;', 'struct A {int a; _Alignas(struct A) int b;};',
          'struct A {int a; const struct A b;};', 'struct A {int static member;};',
          'struct A {int inline member;};', 'struct A {int _Thread_local member;};']

cases += ['typedef int A[]; A x={1}; _Static_assert(sizeof(A)==4,"complete");',
          'int (bad[3])(void);', 'struct F; struct F (invalid[2]);', 'void (invalid[2]);']

cases += ['int;', 'typedef struct S;', 'int f(void){typedef struct T;return 0;}',
          'int f(register int x){return *&x;}', 'int f(void){register int x=1;return *&x;}',
          'int f(void){register struct {int a;} x={1};return *&x.a;}',
          'int f(void){register int a[1]={1};return a[0];}', 'int f(int x){return *&(int)x;}',
          'int f(int x){(int)x=2;return x;}', 'struct T{int a;}; struct T g(void); int *f(void){return &g().a;}',
          'struct T{int a;}; struct T g(void); void f(void){g().a=2;}',
          '_Alignas(8) extern int x; int x;', '_Alignas(8) int a; _Alignas(16) extern int a;',
          '_Alignas(0) extern int a; int a;', 'int x=0; _Alignas(16) extern int x;']

cases += ['int f(); int f(float);', 'int f(unsigned char); int f();', 'int f(int,...); int f();',
          'int f(); int f(short);', 'int f(int); int f(){return 1;}',
          'int f(){return 1;} int f(int);', 'int f(void);int f(){return 1;}int g(void){return f(2);}',
          'int g(float); int (*p)()=g;', 'int f(void); void *p=f;',
          'int f(void);int g(void *p){return p==f;}', 'int f(void *p){int (*g)(int)=p;return 0;}',
          'int f(void); void g(int x,void *p){(void)(x?f:p);}',
          'int f(void); int (*p)(void)=(void *)(2-1);',
          'int f(); int g(int); int h(void){return (1?f:g)();}']

cases += ['enum Empty {};', 'enum X{N=1.0};', 'enum X{N=2147483648L};',
          'enum X{N=2147483648U};', 'enum X{N=-2147483649L};',
          'enum X{N=18446744073709551615UL};', 'enum X{A=2147483647,B};',
          'int f(int n){switch(n){case 2.5f:return 1;}return 0;}',
          'int f(int n){switch(n){case (void*)0:return 1;}return 0;}',
          '_Static_assert(1.0,"real");', '_Static_assert((void*)1,"pointer");',
          '#if 0 && 1.0\n#endif', '#if 0x1p3==8\n#endif']

cases += ['void f(int n){typedef int Row[n]; struct S{Row *p;};}',
          'void f(int n){typedef int Row[n]; struct S{int x; Row a;};}',
          'void f(int n){typedef int Row[n]; union U{Row **p;};}',
          'void f(int n){typedef int Row[n]; static Row data;}',
          'void f(int n){typedef int Row[n]; extern Row *p;}',
          'void f(int n){goto done; static int (*p)[n]; done: return;}']

cases += ['int f(a);', 'int f(a,a) int a; {return a;}', 'int f(a,b) int a; {return a;}',
          'int f(a) int b; {return b;}', 'int f(a) int a; float a; {return a;}',
          'int f(a) int a=42; {return a;}', 'int f(a) static int a; {return a;}',
          'int f(a) void a; {return 0;}', 'int f(a) int a; int g(void);',
          'typedef int F(a);', 'int (*f)(a);', 'int f(int); int f(x) double x; {return 0;}',
          'int f(a) float a; {return 0;} int f(int);',
          'int f(int,int); int f(a) int a; {return a;}', 'int f(a) int a; {return a;} int f(void);']

cases += ['enum Missing *p;', 'enum Incomplete;', 'int f(enum Missing x);',
          'int f(enum E { Hidden } x); int y=Hidden;',
          'int f(enum E { Hidden } x){return x;} int y=Hidden;',
          'int f(int (*p)(enum E { Hidden })){return Hidden;}',
          'int f(enum E { Value } x){int Value;return x;}',
          'int f(struct A {int n;} x){struct A {int m;};return 1;}',
          'int f(enum E { Value } x){enum E { Again };return Again;}',
          'int f(struct A {int n;} x); struct A value;',
          'struct S {int n;}; int f(void){struct S; return sizeof(struct S);}',
          'int f(int x){int x;return x;}',
          'typedef int F(int x); F f {return x;}', 'int x,f(void){return 1;}']

cases += ['extern const int a[3]; int a[3];',
          'extern int a[3]; volatile int a[3];',
          'extern _Atomic int a[3]; int a[3];',
          'typedef const int Row[3]; extern Row a[2]; int a[2][3];',
          'extern int (*p)[3]; const int (*p)[3];',
          'void f(int (*)[3]); void g(void){const int a[3]={0}; f(&a);}',
          'void f(volatile int (*p)[3]){int (*a)[3]=p;}',
          'extern int a[]; void f(void){extern int a[3];} int x=sizeof a;',
          'void f(void){extern int a[2];} extern int a[]; int x=sizeof a;',
          'extern int (*p)[]; void f(void){extern int (*p)[4];} int n=sizeof *p;',
          'int f(void){extern int a[2]; return 1;} void g(void){extern int a[3];}',
          'extern int (*p)[]; extern int (*p)[3]; extern int (*p)[4];',
          'extern int (*p)(int); extern int (*p)(); int f(void){return p();}',
          'int f(int (*)(int)); int f(int (*)()); int g(void){return f((double (*)(int))0);}',
          'int f(int (*)[3]); int f(int (*p)[]){return sizeof *p;}']

cases += ['void f(void){if(1) int x=1;}', 'void f(void){if(0);else int x=2;}',
          'void f(void){while(0) typedef int T;}', 'void f(void){do int i; while(0);}',
          'void f(void){if(1) _Static_assert(1,"x");}',
          'int f(int n){switch(n) {case 1: int x=2;return x;} return 0;}',
          'void f(void){goto done; done: int r=1;}',
          'void f(void){for(static int i=0;i<2;i++);}',
          'void f(void){for(extern int i;;);}', 'void f(void){for(typedef int T;;);}',
          'void f(void){for(int g(void);;);}', 'void f(void){for(struct T;;);}',
          'int f(void){if(sizeof(enum{A}))return 1; return A;}',
          'int f(void){switch(sizeof(enum{A})){case 4: break;} return A;}',
          'int f(int n){if(n)n=sizeof(enum{A});else n=A;return n;}',
          'int f(void){do (void)sizeof(enum{A});while(A);return 1;}',
          'int f(void){for(register int i=0;i<3;i++){}return i;}']

cases += ['int f(int a[static _Atomic]);', 'int f(int a[_Atomic static *]);',
          'int f(int a[const static volatile 2]);', 'int f(int a[_Atomic static restrict 2]);',
          'int f(int a[3][_Atomic 2]);', 'int f(int (*a)[_Atomic 3]);',
          'int f(int a[_Atomic const 2]){a++;return 0;}',
          'int a[_Atomic 3];', 'typedef _Atomic int A; _Atomic(A) value;',
          'int f(_Atomic int a[2]); int f(int a[_Atomic 2]);']

cases += ['typedef int Row[]; typedef int Row[4];',
          'typedef int Row[4]; typedef int Row[];',
          'typedef int (*Row)[]; typedef int (*Row)[3];',
          'typedef int F(); typedef int F(void);',
          'typedef int F(int); typedef int F();',
          'typedef int F(int (*)[]); typedef int F(int (*)[4]);',
          'typedef int F(int (*)[*]); typedef int F(int (*)[]);',
          'typedef int (*F)(int); typedef int (*F)();',
          'typedef enum E{X} T; typedef unsigned T;',
          'typedef enum E{X=-1} T; typedef int T;',
          'typedef enum E{X} *T; typedef unsigned *T;',
          'typedef int F(void); typedef const int F(void);',
          'int f(void); const int f(void);',
          'int *const f(void); int *f(void);',
          'void f(int n){typedef int V[n];typedef int V[n];}',
          'void f(int n){typedef int (*V)[n];typedef int (*V)[4];}']

def run(*cmd):
    p = subprocess.run(cmd,cwd=work,capture_output=True,timeout=35)
    assert (p.returncode,p.stdout,p.stderr)==(0,b'',b''),(cmd,p.returncode,p.stderr[:800])

with tempfile.TemporaryDirectory() as tmp:
    work = Path(tmp)
    path = work/'types.c'
    path.write_text('\n'.join(source))
    run(ref,'-std=c17','-pedantic-errors',path,'-o','reference')
    run(work/'reference')
    for level in ('-O0','-O1'):
        run(cc,level,'-fintegrated-as','--verify-each',path,'-o','program')
        run(work/'program')
    joined = Path(__file__).resolve().with_name('composite.c')
    run(ref,'-std=c17','-pedantic-errors',joined,'-o','composite-ref')
    run(work/'composite-ref')
    for level in ('-O0', '-O1'):
        run(cc,level,'--verify-each','-fintegrated-as',joined,'-o','composite')
        run(work/'composite')
    control = Path(__file__).resolve().with_name('statement_scope.c')
    run(ref,'-std=c17','-pedantic-errors',control,'-o','control-ref')
    run(work/'control-ref')
    for level in ('-O0', '-O1'):
        run(cc,level,'--verify-each','-fintegrated-as',control,'-o','control')
        run(work/'control')
    # The tag visibility warning describes the scope under test.
    scope = Path(__file__).resolve().with_name('parameter_scope.c')
    run(clang_reference(ref),'-std=c17','-pedantic-errors','-Wno-visibility',scope,'-o','scope-ref')
    run(work/'scope-ref')
    for level in ('-O0', '-O1'):
        run(cc,level,'--verify-each','-fintegrated-as',scope,'-o','scope')
        run(work/'scope')
    # A call through a non-prototype C17 declaration passes int and
    # double. An explicit prototype on the definition consumes them.
    path.write_text("""int legacy();
int call(void){short i=40;float d=2;return legacy(i,d);}
int legacy(int i,double d){return i+(int)d;}
int main(void){return call()!=42;}
""")
    for level in ('-O0','-O1'):
        run(cc,level,'-fintegrated-as','--verify-each',path,'-o','program')
        run(work/'program')
    arrays = Path(__file__).with_name('array_qualifiers.c').resolve()
    for level in ('-O0','-O1'):
        run(ref,level,'-std=c17','-pedantic-errors','-DEXPLICIT_POINTER',arrays,'-o','partner')
        run(work/'partner')
        run(cc,level,'-fintegrated-as','--verify-each',arrays,'-o','program')
        run(work/'program')
        run(cc,level,'-S',arrays,'-o','arrays.s')
        asm=(work/'arrays.s').read_text()
        assert asm.count('lock xaddq')==2 and 'lock cmpxchgq' in asm and 'lock xaddl' in asm
    # A C17 identifier-list definition receives promoted values even
    # when the parameter in the body has narrower storage.
    legacy = Path(__file__).resolve().with_name('legacy.c')
    for level in ('-O0','-O1'):
        flags=[level,'-fintegrated-as','--verify-each']
        run(cc,*flags,legacy.with_name('legacy_bool.c'),'-o','program')
        run(work/'program')
        run(cc,*flags,legacy,'-o','program')
        run(work/'program')
        for role in ('CALLER','CALLEE'):
            other='CALLER' if role=='CALLEE' else 'CALLEE'
            run(cc,*flags,'-D'+role+'_ONLY','-c',legacy,'-o','ours.o')
            run(ref,level,'-std=c17','-Wno-deprecated-non-prototype','-D'+other+'_ONLY',
                '-c',legacy,'-o','partner.o')
            run(cc,'ours.o','partner.o','-o','program')
            run(work/'program')
    # Clang treats a macro named after a keyword as a pedantic extension.
    # Exercise preprocessing independently of the strict reference fixture.
    path.write_text('#define while name\nint while=42;\n#undef while\nint main(void){return name!=42;}\n')
    run(cc,'-O1','-fintegrated-as',path,'-o','program')
    run(work/'program')
    old = (work/'program').read_bytes()
    for text in cases:
        path.write_text(text+'\n')
        r = subprocess.run([cc,'-O1','-fintegrated-as','--verify-each','-c',path,'-o','program'],
                           cwd=work,timeout=15,capture_output=True)
        assert r.returncode==1 and not r.stdout and re.search(rb'types.c:1:\d+: error:',r.stderr),(text,r)
        assert (work/'program').read_bytes()==old and not list(work.glob('.ironc.*'))
    print(len(spellings),'type orderings passed at both levels and with reference,',
          len(cases),'diagnostics preserved output')
