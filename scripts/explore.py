"""Write a self-contained, read-only snapshot of actual compiler dumps."""
import argparse
from html import escape
from pathlib import Path
import re
import subprocess
import tempfile

parser=argparse.ArgumentParser()
parser.add_argument('source',type=Path,nargs='?',default=Path('acceptance/06_optimizer/fold.c'))
parser.add_argument('--compiler',type=Path,default=Path('build/ironc'))
parser.add_argument('-o',type=Path,default=Path('build/explorer.html'))
args=parser.parse_args()
args.o.parent.mkdir(parents=True,exist_ok=True)
panes=[]
def code(text):
    return '<pre>'+escape(text)+'</pre>'
def cfg(dot):
    blocks=re.findall(r'B(\d+) \[label="([^"]+) B\d+"\]',dot)
    edges=re.findall(r'B(\d+) -> B(\d+) \[label="([^"]*)"\]',dot)
    rows=[]
    for number,label in blocks:
        links=' '.join(f'<a href="#B{b}">{escape(kind or "jump")} → B{b}</a>'
                       for a,b,kind in edges if a==number)
        rows.append(f'<div id="B{number}"><b>{escape(label)} · B{number}</b>{links or "return"}</div>')
    return '<article>'+''.join(rows)+'</article><details><summary>Graphviz source</summary>'+code(dot)+'</details>'

diagnostics=[]
with tempfile.TemporaryDirectory() as folder:
    for name,mode,opt in [('Typed AST','--emit-ast',0),('IronIR · O0','--emit-ir',0),
                          ('SSA','--emit-ssa',1),('IronIR · O1','--emit-ir',1),
                          ('Control flow','--emit-cfg',1),('Assembly','-S',1)]:
        path=Path(folder)/name
        flags=[mode,f'-O{opt}','--verify-each']
        if name=='IronIR · O1':
            flags.append('--opt-report')
        r=subprocess.run([args.compiler,*flags,args.source,'-o',path],capture_output=True,text=True,timeout=20)
        if r.stderr:
            diagnostics.append(r.stderr.strip())
        if r.returncode:
            break
        dump=path.read_text()
        panes.append((name,cfg(dump) if mode=='--emit-cfg' else code(dump)))
panes.append(('Diagnostics',code('\n'.join(diagnostics) or 'No diagnostics')))
page="""<!doctype html><html lang="en"><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>IronC · Compiler explorer</title>
<style>
*{box-sizing:border-box}body{background:#f6f4ed;color:#1e302e;margin:0;font:15px system-ui}
header,nav,main{max-width:1500px;margin:auto;padding:1rem 3vw}header{display:flex;align-items:baseline;gap:20px}
h1{font:700 31px Georgia;margin:10px 0}small{color:#48615d}nav{display:flex;gap:6px;flex-wrap:wrap}
button,article a{cursor:pointer;display:inline-block;background:white;color:#23514b;border:1px solid #cad5ce;border-radius:5px;padding:8px 12px;font:inherit;text-decoration:none}
button.active,button:hover{background:#105b50;color:#fff}
main{display:grid;grid-template-columns:40% 60%;gap:12px}section,aside{min-width:0}
h2{font-size:15px}pre{padding:20px;margin:0;overflow:auto;background:#142b2d;color:#e6f6e9;
font:14px/1.65 ui-monospace,monospace;border-radius:6px;max-height:72vh}aside pre{background:white;color:#173837}
article div{display:flex;align-items:center;gap:12px;border-bottom:1px solid #bfc9c2;padding:9px;flex-wrap:wrap}
article b{min-width:140px}article div:target{background:#ffe7ab}summary{cursor:pointer;padding:15px}
@media(max-width:760px){main{display:block}pre{max-height:50vh}}
</style><header><h1>IronC</h1><small>Compiler explorer · x86-64</small></header>"""
page+='<nav>'+''.join(f'<button onclick="show({i})">{name}</button>' for i,(name,_) in enumerate(panes))+'</nav>'
page+='<main><aside><h2>'+escape(args.source.name)+'</h2>'+code(args.source.read_text())+'</aside>'
for name,content in panes:
    page+=f'<section><h2>{name}</h2>{content}</section>'
page+="""</main><script>
function show(n){
 document.querySelectorAll('section').forEach((el,i)=>el.hidden=i!==n)
 document.querySelectorAll('button').forEach((el,i)=>el.classList.toggle('active',i===n))
}
show(document.querySelectorAll('section').length===7?3:document.querySelectorAll('section').length-1)
</script></html>"""
args.o.write_text(page)
print(args.o)
