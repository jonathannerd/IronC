"""Build a local, unmodified copy of Nokogiri's Gumbo fork and compare trees."""
from pathlib import Path
from concurrent.futures import ThreadPoolExecutor
import argparse
import sys
import tempfile
import subprocess
import os

root=Path(__file__).resolve().parents[1]
parser=argparse.ArgumentParser()
parser.add_argument('compiler',nargs='?',type=Path,default=Path('build/ironc'))
parser.add_argument('--src',type=Path,help='directory containing gumbo.h')
parser.add_argument('--output',type=Path,default=Path('build/html'))
args=parser.parse_args()
src=args.src
if src is None:
    sdk=Path('/Library/Developer/CommandLineTools/SDKs')
    candidates=sorted(sdk.glob('MacOSX*.sdk/System/Library/Frameworks/Ruby.framework/Versions/*/usr/lib/ruby/gems/*/gems/nokogiri-*/gumbo-parser/src'))
    if not candidates:
        sys.exit('BLOCKED: give --src /path/to/nokogiri/gumbo-parser/src')
    src=candidates[-1]
print(src,flush=True)
files=sorted(src.glob('*.c'))+[root/'tests/gumbo.c']
assert len(files)>1
ref=root/'scripts/clang-x86' if sys.platform=='darwin' else 'cc'
args.output.parent.mkdir(parents=True,exist_ok=True)
corpus=['','plain text','<!doctype html><title>π</title>','<p>&#x1f680; &eacute; &nbsp; &lt; &copy;</p>',
        '<html><head><style>p{color:red}</style><body>Hello</html>','<!-- lead --><hr/>',
        '<table><tr><td>Bird<td>Leaf</table>','<b><i>x</b>y</i>','<svg viewBox="0 0 1 1"><path d="M0,0"/></svg>',
        '<math><mi>&alpha;</mi></math>','<script>if(x<3) alert("hi")</script>',
        '<template><p id="x">content</template>','<form><select><option>x<option>y</select></form>',
        '<ol><li>1<li>2</ol>', '<!DOCTYPE html><div hidden data-v=ab>é 中</div>','<a foo=1 foo=2>a&amp;b</a>']
for tag in ('ul','table','section','pre','code','article','body','textarea'):
    for text in ('<p>x</p>','<a href="x">y</a>','a > b','<!-- c -->','&#48;', 'αβ'):
        corpus.append(f'<{tag}>{text}</{tag}>')
def run(*cmd):
    r=subprocess.run(cmd,capture_output=True,timeout=90)
    if r.stderr and cmd[0]==ref and not r.returncode:
        print(r.stderr.decode().splitlines()[0],file=sys.stderr)
    if r.returncode or (r.stderr and cmd[0]!=ref):
        raise RuntimeError((cmd[:6],r.returncode,r.stdout[:1000],r.stderr[:1500]))
    return r.stdout

with tempfile.TemporaryDirectory(dir=args.output.parent) as tmp:
    tmp=Path(tmp)
    expected=None
    for mode in ('reference','-O0','-O1'):
        tool=[ref,'-std=c17','-O0'] if mode=='reference' else [args.compiler,mode,'--verify-each','-fvoid-return']
        folder=tmp/mode
        folder.mkdir()
        def compile_one(file):
            obj=folder/(file.stem+'.o')
            run(*tool,'-I',src,'-c',file,'-o',obj)
            return obj
        with ThreadPoolExecutor(max_workers=3) as pool:
            objects=list(pool.map(compile_one,files))
        exe=folder/'html'
        run(tool[0],*objects,'-o',exe)
        assert run(exe)==b'greeting: A & B (2 items)\n'
        observed=run(exe,*corpus)
        if expected is None:
            expected=observed
        elif expected!=observed:
            for snippet in corpus:
                left,right=run(tmp/'reference/html',snippet),run(exe,snippet)
                if left!=right:
                    raise RuntimeError((snippet,left,right))
            raise RuntimeError('batch mismatch')
        print(f'{mode}: {len(files)-1} library objects, driver, demo and {len(corpus)} trees passed',flush=True)
    os.replace(exe,args.output)
print(args.output)
