"""Verify predefined macros, physical include paths, and logical source locations."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile

cc = Path(sys.argv[1]).resolve()
def run(*cmd,epoch='0',want=b'',error=None):
    env = dict(os.environ, SOURCE_DATE_EPOCH=epoch)
    r = subprocess.run(cmd,cwd=work,env=env,capture_output=True,timeout=30)
    if error:
        assert r.returncode==1 and error in r.stderr and not r.stdout,(cmd,r)
        assert (work/'keep').read_bytes()==b'old' and not list(work.glob('keep.*'))
    else:
        assert (r.returncode,r.stdout,r.stderr)==(0,want,b''),(cmd,r,want)

with tempfile.TemporaryDirectory() as tmp:
    work = Path(tmp)
    (work/'keep').write_bytes(b'old')
    (work/'inner.h').write_text('#define HERE __LINE__\n#define FILE_NAME __FILE__\nint header = HERE;\n')
    (work/'test.c').write_text(r'''#include <stdio.h>
#if !defined(__LINE__) || !defined __FILE__ || !defined(__DATE__) || !defined(__TIME__)
#error missing_predefined
#endif
#ifndef __FILE__
#error file
#endif
#ifndef __LINE__
#error line
#endif
#if __STDC_HOSTED__ != EXPECT
#error hosted
#endif
#line 23 "folder/virtual.c"
#if __LINE__ != 23
#error logical
#endif
#line 900 "path\\quoted\".c"
#include "inner.h"
int main(void) {
    printf("%s|%s|%s|%d|%d\n",__DATE__,__TIME__,FILE_NAME,HERE,header);
    return 0;
}
''')
    dates = [('0','Jan  1 1970','00:00:00'), ('951868799','Feb 29 2000','23:59:59'),
             ('2147483648','Jan 19 2038','03:14:08'), ('253402300799','Dec 31 9999','23:59:59')]
    for j,(epoch,date,clock) in enumerate(dates):
        free = j%2
        flags = ['-ffreestanding'] if free else []
        exe=work/f'program{j}'
        run(cc,'-O1','--verify-each','-fintegrated-as',*flags,f'-DEXPECT={1-free}',
            'test.c','-o',exe,epoch=epoch)
        run(exe,want=f'{date}|{clock}|path\\quoted".c|902|3\n'.encode())
    # Backslashes and quotes in a physical filename are ordinary path bytes.
    path='a"b\\c.c'
    (work/path).write_text('#include <stdio.h>\nint main(void){puts(__FILE__);return 0;}')
    run(cc,path,'-o','file')
    run(work/'file',want=(path+'\n').encode())
    for bad in ('', '-1', '1.0', ' 2', '253402300800', '9'*80):
        run(cc,'-c',path,'-o','keep',epoch=bad,error=b'SOURCE_DATE_EPOCH')
    for source,message in [
        ('#line 12x\nint x;',b'invalid line number'),
        ('#line 2147483647\nint x;\nint y;',b'logical line number'),
        ('#line 900 "renamed.c"\n#error bad',b'renamed.c:900:1:'),
        ('#define __LINE__ 42',b'predefined macro'),
        ('#undef __DATE__',b'predefined macro')]:
        (work/'bad.c').write_text(source+'\n')
        run(cc,'-c','bad.c','-o','keep',error=message)
    print('5 predefined macro executions and 11 preserved-output diagnostics passed')
