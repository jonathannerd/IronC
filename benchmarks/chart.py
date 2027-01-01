"""Draw a paired runtime / code size plot from run.py's JSON."""
from html import escape
import json
from pathlib import Path
import sys

data = json.loads(Path(sys.argv[1]).read_text())
rows = [r for r in data['results'] if r['case'] == 'kernels']
height = 170 + 48*len(rows)
svg = [f'<svg xmlns="http://www.w3.org/2000/svg" width="1000" height="{height}" viewBox="0 0 1000 {height}" role="img" aria-labelledby="title">',
       '<title id="title">Median elapsed time and linked code size by compiler</title>',
       '<style>text{font:15px system-ui,sans-serif;fill:#162942}.meta{font-size:13px;fill:#4c6177}.title{font-weight:700;font-size:22px}.num{font:14px monospace}.axis{font-size:14px;font-weight:650}</style>',
       f'<rect width="1000" height="{height}" rx="12" fill="#f3f6fb"/>']


def label(x, y, name, style=''):
    svg.append(f'<text class="{style}" x="{x}" y="{y}">{escape(str(name))}</text>')


label(26, 37, 'Eight C kernels  /  Hosted x86-64', 'title')
label(26, 63, f"{data['cpu']}  ·  {data['os']}  ·  {data['execution']}  ·  {data['iterations']} iterations  ·  {data['repeats']} samples", 'meta')
for x, title in [(26,'Compiler'), (188,'Elapsed time (ms)'), (600,'Code section (bytes)')]:
    label(x, 98, title, 'axis')
for i, row in enumerate(rows):
    y = 131 + i*48
    color = {'Clang':'#057769','GCC':'#a55513','IronC':'#2258dc','Baseline':'#76869f'}[row['tool']]
    label(26, y+5, row['tool']+'  '+row['flags'][1])
    for x, field in [(188,'run_ms'), (600,'text_bytes')]:
        peak = max(sum(r['median_mad'][field]) for r in rows)
        value, spread = row['median_mad'][field]
        scale = 245/peak
        svg.append(f'<rect x="{x}" y="{y-10}" width="245" height="20" rx="3" fill="#e2e8f3"/>')
        svg.append(f'<rect x="{x}" y="{y-10}" width="{scale*value:.2f}" height="20" rx="3" fill="{color}"/>')
        if field == 'run_ms':
            label(x+257, y+5, f'{value:.1f} ± {spread:.1f}', 'num')
        else:
            label(x+257, y+5, f'{value:,.0f}', 'num')
label(26, height-18, 'Bars start at zero. Labels show the median and, for time, the median absolute deviation. Lower is better.', 'meta')
svg.append('</svg>')
Path(sys.argv[2]).write_text('\n'.join(svg)+'\n')
