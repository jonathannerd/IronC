"""Check internal definitions retained through code, address tables and cycles."""
from pathlib import Path
import re
import subprocess
import sys
import tempfile

candidate = Path(sys.argv[1]).resolve()
reference = sys.argv[2]
source = r'''
#include <math.h>
typedef int (*Step)(int);
typedef struct Cell Cell;
struct Cell { Step call; const Cell *next; };
static inline int unused_inline(int n) {
    static int state = 2;
    return n + ++state;
}
static int cold_data = 99;
static int cold_right(int n);
static int cold_left(int n) {return n ? cold_right(n - 1) : cold_data;}
static int cold_right(int n) {return n ? cold_left(n - 1) : 1;}
static Cell unused_cycle = {cold_left, &unused_cycle};
static int after_fold(int x) {return x+9;}
static inline int hot_step(int x) {
    static int state = 0;
    return x + ++state;
}
static int hot_left(int n);
static int hot_right(int n) {return n ? hot_left(n-1) : 20;}
static int hot_left(int n) {return n ? hot_right(n-1) : 10;}
static const Cell root;
static const Cell second = {hot_step, &root};
static const Cell root = {hot_left, &second};
const Cell *exported = &root;
int dispatch(int n) {
    if (0) return after_fold(n);
    return n;
}
int declared_here(int x) {return x+2;}
'''
partner = r'''
typedef struct Cell Cell;
struct Cell {int (*call)(int); const Cell *next;};
extern const Cell *exported;
int dispatch(int), declared_here(int);
int main(void) {
    const Cell *second=exported->next;
    if (second->next!=exported || exported->call(3)!=20 || exported->call(4)!=10) return 1;
    if (second->call(40)!=41 || second->call(40)!=42) return 2;
    return declared_here(dispatch(40))!=42;
}
'''

with tempfile.TemporaryDirectory() as tmp:
    work=Path(tmp)
    def run(*cmd, report=False):
        result=subprocess.run(cmd,cwd=work,capture_output=True,timeout=30)
        assert not result.returncode and not result.stdout,(cmd,result)
        if report:
            assert re.search(rb'removed [1-9]\d* internal functions and [1-9]\d* data objects',result.stderr),result
        else:
            assert not result.stderr,(cmd,result.stderr)

    (work/'unit.c').write_text(source)
    (work/'caller.c').write_text(partner)
    run(reference,'-std=c17','-pedantic-errors','-c','caller.c','-o','caller.o')
    run(reference,'-std=c17','-pedantic-errors','unit.c','caller.o','-o','reference')
    run(work/'reference')
    for level in ('-O0','-O1'):
        flags=(level,'-fintegrated-as','--verify-each')
        for mode in ('-S','--emit-ir','--emit-ast'):
            run(candidate,*flags,mode,'unit.c','-o','dump')
            text=(work/'dump').read_text()
            for name in ('hot_step','hot_left','hot_right','declared_here','dispatch'):
                assert name in text,(level,mode,name)
            for name in ('__iron_class_', '__iron_cmp_', 'unused_inline'):
                assert (name in text)==(mode=='--emit-ast'),(level,mode,name)
            for name in ('cold_left','cold_right','after_fold'):
                assert (name in text)==(mode=='--emit-ast' or level=='-O0'),(level,mode,name)
            if mode=='-S':
                for name in ('cold_data','unused_cycle'):
                    assert (name in text)==(level=='-O0'),(level,name)
        run(candidate,*flags,'--opt-report','-c','unit.c','-o','unit.o',report=True)
        run(candidate,'unit.o','caller.o','-o','program')
        run(work/'program')
        run(candidate,*flags,'--target=x86_64-linux-gnu','-c',Path(__file__).resolve().with_name('private_names.c'),
            '-o','private.o')
        # A header with no referenced definitions must cost no code or data.
        for name,header in [('with','#include <math.h>\n'),('without','')]:
            (work/'probe.c').write_text(header+'int main(void){return 42;}\n')
            run(candidate,*flags,'--target=x86_64-linux-gnu','-c','probe.c','-o',name+'.o')
        assert (work/'with.o').read_bytes()==(work/'without.o').read_bytes(),level
        print(level,'retention, reference caller, code and data cycles and byte-identical probe passed')
    # Aa and BB collide under the current hash. The test also includes
    # embedded zeroes, concatenations, typed wide literals, writable
    # copies and a first use owned by a discarded inline definition.
    fixture = Path(__file__).resolve().with_name("string_pool.c")
    run(reference,'-std=c17','-pedantic-errors',fixture,'-o','reference')
    run(work/'reference')
    (work/'left.c').write_text('const char *left(void){return "same";}\n')
    (work/'right.c').write_text('const char *left(void); int main(void){'
        'const char *s="same"; return s[2]!=left()[2] || s[3]!=\'e\';}\n')
    for level,count in [('-O0',22),('-O1',13)]:
        flags=(level,'--verify-each','-fintegrated-as')
        run(candidate,*flags,fixture,'-o','strings')
        run(work/'strings')
        run(candidate,*flags,'left.c','right.c','-o','many')
        run(work/'many')
        p=subprocess.run([candidate,*flags,'--target=x86_64-linux-gnu','--opt-report',
                          '-S',fixture,'-o','strings.s'],cwd=work,capture_output=True,timeout=30)
        assert not p.returncode and not p.stdout,p
        assert (b'pooled 10 repeated string literals' in p.stderr)==(level=='-O1'),p.stderr
        asm=(work/'strings.s').read_text()
        labels=re.findall(r'^\.Lstr\d+:',asm,re.M)
        assert len(labels)==count,(level,labels)
        print(level,len(labels),'literal objects, two-unit isolation and encoded bytes passed')
