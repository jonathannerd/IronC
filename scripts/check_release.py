"""Offline release checks. Recompute sample summaries, chart and local links."""
from hashlib import sha256
import json
from pathlib import Path
import re
import statistics
import subprocess
import sys
import tempfile
from urllib.parse import unquote
import xml.etree.ElementTree as xml

root = Path(__file__).resolve().parents[1]
docs = root/'docs'
required = ('ARCHITECTURE INTERNALS OPTIMIZATIONS SELF_HOSTING C17_CONFORMANCE '
            'BENCHMARKS TESTING KNOWN_LIMITATIONS RELEASE_CHECKLIST RELEASE_NOTES '
            'INTERVIEW_GUIDE APPLICATIONS').split()
for name in required:
    assert (docs/(name+'.md')).stat().st_size > 300, name
pages = [root/'README.md', *docs.glob('*.md')]
for page in pages:
    for dest in re.findall(r'\]\(([^)]+)\)', page.read_text()):
        if dest.startswith(('https://', 'http://', '#')):
            continue
        path = (page.parent/unquote(dest.split('#')[0])).resolve()
        assert root in path.parents and path.exists(), (page.name, dest)
results = docs/'measurements.json'
data = json.loads(results.read_text())
assert data['kernels_sha256'] == sha256((root/'benchmarks/kernels.c').read_bytes()).hexdigest()
assert data['repeats'] >= 3 and data['warmups'] >= 1
assert {row['case'] for row in data['results']} == {'kernels', 'self'}
for row in data['results']:
    assert len(row['samples']) == data['repeats']
    for key, pair in row['median_mad'].items():
        values = [sample[key] for sample in row['samples']]
        median = statistics.median(values)
        mad = statistics.median(abs(x-median) for x in values)
        assert pair == [round(median, 3), round(mad, 3)], (key, pair)
with tempfile.TemporaryDirectory() as tmp:
    chart = Path(tmp)/'plot.svg'
    subprocess.run([sys.executable, root/'benchmarks/chart.py', results, chart], check=True, timeout=10)
    xml.parse(chart)
    assert chart.read_bytes() == (docs/'results.svg').read_bytes()
paths = subprocess.check_output(['git','ls-files','-z'], cwd=root).decode().split('\0')
for path in paths:
    assert not re.search(r'(^build[^/]*/|__pycache__/|\.(o|a|log|pyc|dylib|so|exe)$)', path), path
print(f'{len(pages)} documents, {len(data["results"])} benchmark series, chart and tracked file checks passed')
