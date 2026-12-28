"""Detect internal failures on damaged inputs. A mutation may still be valid C."""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import random
import re
import subprocess
import sys
import tempfile
from collections import Counter
root=Path(__file__).resolve().parents[1]
compiler=Path(sys.argv[1]).resolve()
count=int(sys.argv[2]) if len(sys.argv)>2 else 256
sources=[p.read_text() for p in sorted((root/'acceptance').glob('*/*.c')) if '#include "' not in p.read_text()]
def exercise(seed):
    rng=random.Random(seed)
    data=rng.choice(sources)
    index=rng.randrange(len(data))
    change=rng.choice(['', '(',')','[','}','=','*',';',',','"',"'",'...','sizeof ','int ','&','0','/*','#','\n','++'])
    text=data[:index]+change+data[index+rng.randint(0,9):]
    with tempfile.TemporaryDirectory() as td:
        path=Path(td)/'mutation.c'
        path.write_text(text)
        try:
            r=subprocess.run([compiler,'--verify-each','-O1','-S',path,'-o',Path(td)/'out.s'],capture_output=True,timeout=5)
            if not r.returncode and not r.stderr:
                return 'accepted'
            if r.returncode==1 and re.search(rb':\d+:\d+: error:',r.stderr) and b'Sanitizer' not in r.stderr:
                return 'diagnosed'
            msg=f'status {r.returncode}\n'+r.stderr.decode(errors='replace')
        except subprocess.TimeoutExpired:
            msg='timeout'
        dest=compiler.parent/'malformed'
        dest.mkdir(exist_ok=True)
        (dest/f'{seed}.c').write_text(text)
        (dest/f'{seed}.txt').write_text(msg)
        print(seed,msg[:150],flush=True)
        return 'unexpected'
with ThreadPoolExecutor(max_workers=4) as pool:
    results=Counter(pool.map(exercise,range(count)))
print(results)
sys.exit(bool(results['unexpected']))
