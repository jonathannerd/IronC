"""Partition disjoint acceptance seeds across workers. No shared test products."""
import argparse
import concurrent.futures
import pathlib
import subprocess
import sys
from importlib.util import spec_from_file_location,module_from_spec

root=pathlib.Path(__file__).resolve().parents[1]
p=argparse.ArgumentParser()
p.add_argument('compiler',type=pathlib.Path)
p.add_argument('--seed',type=int,default=4000)
p.add_argument('--count',type=int,default=1000)
p.add_argument('--jobs',type=int,default=4)
p.add_argument('--flag',action='append',default=[])
a=p.parse_args()
script=root/'acceptance/compare.py'
ref=root/'scripts/clang-x86' if sys.platform=='darwin' else 'cc'
spec=spec_from_file_location('original',script)
mod=module_from_spec(spec)
spec.loader.exec_module(mod)
sources={mod.generate(i) for i in range(a.seed,a.seed+a.count)}
print(f'{len(sources)} distinct sources, {a.count*6} input pairs',flush=True)
def batch(start):
    count=min(25,a.count-start)
    command=[sys.executable,script,a.compiler.resolve(),'--cc',ref,'--seed',str(a.seed+start),'--count',str(count)]
    command.extend('--flag='+f for f in a.flag)
    r=subprocess.run(command,cwd=root,capture_output=True,text=True,timeout=450)
    if r.returncode:
        print(r.stdout,r.stderr,flush=True)
        raise RuntimeError(f'failed batch {start}')
    return count
total=0
with concurrent.futures.ThreadPoolExecutor(max_workers=a.jobs) as pool:
    for n in pool.map(batch,range(0,a.count,25)):
        total+=n
        if total%100==0 or total==a.count:
            print(f'{total} passed',flush=True)
