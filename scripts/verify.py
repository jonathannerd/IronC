"""Verify independent generations of IronC, keeping logs and identity separate."""
from concurrent.futures import ThreadPoolExecutor
from hashlib import sha256
from pathlib import Path
import shlex
import subprocess
import sys

root=Path(__file__).resolve().parents[1]
ref=root/'scripts/clang-x86' if sys.platform=='darwin' else 'cc'
dest=Path(sys.argv[1]).resolve()
stages=[dest.parent]+[dest/f'stage{i}' for i in (1,2,3)]
for stage in stages:
    if not (stage/'ironc').is_file():
        sys.exit(f'missing {stage}/ironc')
def suite(job):
    index,name,cmd=job
    log=dest/f'stage{index}-{name}.log'
    r=subprocess.run(cmd,cwd=root,timeout=240,capture_output=True,text=True)
    log.write_text(shlex.join(map(str,cmd))+'\n'+r.stdout+r.stderr)
    if name=='cx16' and r.returncode==77:
        print(f'stage{index} cx16: skipped (needs CX16 and Clang)',flush=True)
        return True
    summary=r.stdout.strip().splitlines()[-1] if r.stdout.strip() else r.stderr[:200]
    print(f'stage{index} {name}: {summary}',flush=True)
    return r.returncode==0

jobs=[]
for index,stage in enumerate(stages):
    candidate=stage/'ironc'
    jobs.append((index,'language-modes',[sys.executable,root/'tests/language_modes.py',candidate,ref]))
    jobs.append((index,'generic-math',[sys.executable,root/'tests/generic_math.py',candidate,ref]))
    jobs.append((index,'integer-sources',[sys.executable,root/'tests/integer_sources.py',candidate,ref]))
    jobs.append((index,'va-postfix',[sys.executable,root/'tests/va_postfix.py',candidate,ref]))
    jobs.append((index,'dynamic',[sys.executable,root/'tests/dynamic.py',candidate,ref]))
    jobs.append((index,'constant-limits',[sys.executable,root/'tests/constant_limits.py',candidate,ref]))
    jobs.append((index,'signed-division',[sys.executable,root/'tests/signed_division.py',candidate,ref]))
    jobs.append((index,'atomic-complex',[sys.executable,root/'tests/atomic_complex.py',candidate,ref]))
    jobs.append((index,'atomic-boolean',[sys.executable,root/'tests/atomic_boolean.py',candidate,ref]))
    jobs.append((index,'enums',[sys.executable,root/'tests/enums.py',candidate,ref]))
    jobs.append((index,'parallel-copy',[sys.executable,root/'tests/parallel_copy.py',candidate,ref]))
    jobs.append((index,'readonly',[sys.executable,root/'tests/readonly.py',dest.parent,candidate]))
    jobs.append((index,'header-options',[sys.executable,root/'tests/header_options.py',candidate,ref]))
    jobs.append((index,'directives',[sys.executable,root/'tests/directives.py',candidate,ref]))
    jobs.append((index,'dependencies',[sys.executable,root/'tests/dependencies.py',candidate]))
    jobs.append((index,'bit-fields',[sys.executable,root/'tests/bitfields.py',candidate,ref]))
    jobs.append((index,'initializers',[sys.executable,root/'tests/initializers.py',candidate,ref]))
    jobs.append((index,'retention',[sys.executable,root/'tests/retention.py',candidate,ref]))
    jobs.append((index,'classification',[sys.executable,root/'tests/classification.py',candidate,ref]))
    jobs.append((index,'declarations',[sys.executable,root/'tests/declarations.py',candidate,ref]))
    jobs.append((index,'pragmas',[sys.executable,root/'tests/pragmas.py',candidate]))
    jobs.append((index,'predefined',[sys.executable,root/'tests/predefined.py',candidate]))
    jobs.append((index,'addressing',[sys.executable,root/'tests/addressing.py',candidate]))
    jobs.append((index,'conditions',[sys.executable,root/'tests/conditions.py',candidate]))
    jobs.append((index,'switches',[sys.executable,root/'tests/switches.py',candidate,ref]))
    jobs.append((index,'cx16',[sys.executable,root/'tests/cx16.py',candidate]))
    jobs.append((index,'tls-objects',[sys.executable,root/'tests/tls_bad.py',candidate]))
    jobs.append((index,'complex',[sys.executable,root/'tests/complex.py',candidate,ref]))
    for opt in (0,1):
        flags=[f'-O{opt}','--verify-each']
        jobs.append((index,f'acceptance-O{opt}',[sys.executable,root/'acceptance/run.py',candidate,
             '--cc',ref,'--through','5' if opt else '6',*('--flag='+f for f in flags)]))
        jobs.append((index,f'independent-O{opt}',[sys.executable,root/'tests/check.py',candidate,ref,*flags]))
    jobs.append((index,'integrated',[sys.executable,root/'acceptance/run.py',candidate,
        '--cc',ref,'--through','6','--flag=-O1','--flag=--verify-each','--flag=-fintegrated-as']))
    jobs.append((index,'independent-integrated',[sys.executable,root/'tests/check.py',candidate,ref,
        '-O1','--verify-each','-fintegrated-as']))
with ThreadPoolExecutor(max_workers=4) as pool:
    results=list(pool.map(suite,jobs))
for stage in stages[1:]:
    print(stage.name,sha256((stage/'ironc').read_bytes()).hexdigest())
files={p.name for p in stages[2].glob('*.o')}
assert files and files=={p.name for p in stages[3].glob('*.o')}
mismatches=[name for name in sorted(files|{'ironc'}) if
            (stages[2]/name).read_bytes()!=(stages[3]/name).read_bytes()]
if mismatches:
    sys.exit(f'Stage 2/3 differences: {mismatches}')
print(f'Stage 2 and 3 identical: {len(files)} objects and executable')
if not all(results):
    sys.exit(f'Failed tests, see {dest}')
