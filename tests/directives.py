"""Direct and macro-expanded headers, comment boundaries and directive constraints."""
from pathlib import Path
import re
import subprocess
import sys
import tempfile

cc = Path(sys.argv[1]).resolve()
ref = sys.argv[2]

def run(*cmd, status=0):
    p = subprocess.run(cmd, cwd=work, timeout=30, capture_output=True)
    assert (p.returncode, p.stdout, p.stderr) == (status, b'', b''), (cmd, p)

with tempfile.TemporaryDirectory() as tmp:
    work = Path(tmp)
    inc = work / 'inc'
    inc.mkdir()
    (inc/'project.h').write_text('#define BASE 4\n')
    (inc/'two  spaces.h').write_text('#define SPACE 6\n')
    (inc/'chosen.h').write_text('#define CHOSEN 5\n')
    (inc/'project  dir').mkdir()
    (inc/'project  dir'/'value.h').write_text('#define EXTRA 9\n')
    (work/'local.h').write_text('#define LOCAL 3\n')
    (work/'test.c').write_text(r'''#define project missing
#define local missing
#define chosen_macro chosen
#define HEADER(file) <file.h>
#define quoted "local.h"
#include <project.h>
%:include /* find the operand
   here */ <two  spaces.h>
#include <project  dir/val\
ue.h>
#include HEADER(chosen_macro)
#include quoted
#define X 10 /*
a comment inside a directive
*/ + 5
#if X /* across
a line */ != 15
#error multiline
#endif
#define F(x) x /*
*/ + __LINE__
enum { where = __LINE__ };
int main(void) {
    return BASE + SPACE + CHOSEN + EXTRA + LOCAL + X + (F(0) - where - 2);
}
''')
    rescan = Path(__file__).resolve().with_name('rescan.c')
    run(ref, '-std=c17', rescan, '-o', 'ref-rescan')
    run(work/'ref-rescan')
    run(ref, '-std=c17', '-Iinc', 'test.c', '-o', 'reference')
    run(work/'reference', status=42)
    for opt in ('-O0','-O1'):
        run(cc, opt, '--verify-each', '-fintegrated-as', '-Iinc', 'test.c', '-o', 'test')
        run(work/'test', status=42)
        run(cc, opt, '--verify-each', '-fintegrated-as', rescan, '-o', 'rescan')
        run(work/'rescan')
    run(cc, '-MM', '-Iinc', 'test.c', '-MF', 'test.d')
    assert (work/'test.d').read_text() == (
        'test.o: test.c inc/project.h inc/two\\ \\ spaces.h inc/project\\ \\ dir/value.h '
        'inc/chosen.h local.h\n'), (work/'test.d').read_text()
    (work/'guard.c').write_text('''#if 0
#if
#define NOT_USED(x,x)
#endif
#endif
int value;
''')
    run(cc, '-c', 'guard.c', '-fintegrated-as', '-o', 'guard.o')
    bad = ['#include <>', '#include ""', '#include <project.h> extra',
           '#define EMPTY ""\n#include EMPTY', '#undef', '#undef 1', '#undef X Y',
           '#ifndef 3\n#endif', '#ifdef A B\n#endif', '#if 1\n#else extra\n#endif',
           '#if 0\n#endif extra', '#define F(x,x) x', '#define F(x,) x',
           '#define F(x) #', '#define X ## x', '#define X x ##', '#define F(x) #y',
           '#define F(x) __VA_ARGS__']
    bad += ['#define X 42\n#define X 41',
            '#define X(a) a\n#define X(b) b',
            '#define X(a) a\n#define X(a,...) a',
            '#define X 42\n#define X() 42',
            '#define X(x) x+x\n#define X(x) x +x',
            '#define X(x) #x\n#define X(x) %:x',
            '#define X\n#define X 1']
    (work/'keep').write_bytes(b'old')
    for line in bad:
        (work/'invalid.c').write_text(line+'\nint value;\n')
        p = subprocess.run([cc,'-Iinc','-E','invalid.c','-o','keep'],cwd=work,
                           timeout=10,capture_output=True)
        assert p.returncode==1 and re.search(rb'invalid.c:\d+:\d+: error:',p.stderr), (line,p)
        assert not p.stdout and (work/'keep').read_bytes()==b'old'
        assert not list(work.glob('.ironc.*'))
    print('Macro rescanning, headers, multiline comments, physical lines and Make rules passed,',
          len(bad), 'directive diagnostics preserved output')
