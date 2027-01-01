"""Regenerate the demo, check its data, and optionally exercise the UI in Chrome."""
import argparse
import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('compiler', type=Path)
parser.add_argument('--chrome', help='path to a Chromium-compatible browser')
args = parser.parse_args()


def data(html):
    return json.loads(re.search('<script id="snapshot" type="application/json">(.*?)</script>', html)[1])


def generate(*extra):
    subprocess.run([sys.executable, root/'scripts/explore.py', '--compiler', args.compiler,
                    '-o', page, *extra], check=True, timeout=120)
    return page.read_text()


probe = '''<script>
for (const [i, program] of snapshot.items.entries()) {
  el('example').selectedIndex = i;
  el('example').dispatchEvent(new Event('change'));
  for (const mode of el('levels').children) {
    mode.click();
    for (const b of el('tabs').children) {
      if (b.disabled) continue;
      b.click();
      if (el('panes').children.length !== (level===2 ? 2 : 1) ||
          !el('panes').textContent.trim() || b.value!==stage ||
          el('file').textContent!==program.name) throw Error('invalid pane');
      if (stage==='cfg' && !document.querySelector('.node')) throw Error('no blocks');
      for (const a of document.querySelectorAll('.node a'))
        if (!el(a.hash.slice(1))) throw Error('broken edge');
      if (document.documentElement.scrollWidth>innerWidth) throw Error('page overflow');
    }
  }
}
document.body.dataset.checked='yes';
</script>'''

with tempfile.TemporaryDirectory() as d:
    work = Path(d)
    page = work/'snapshot.html'
    html = generate()
    actual = data(html)
    published = (root/'docs/explorer.html').read_text()
    saved = data(published)
    for content in (html, published):
        assert 'href="https://github.com/jonathannerd/IronC"' in content
        assert not re.search(r'/(?:Users|home|var/folders)/|file://|<script[^>]* src=', content)
    # Platform-specific output may differ. The page shell must always match.
    def shell(content):
        return re.sub(r'(<script id="snapshot"[^>]*>).*?(</script>)', r'\1\2', content)
    assert shell(html) == shell(published), 'stale published page assets'
    assert actual['version'] == saved['version']
    assert len(actual['items']) == len(saved['items']) == 8
    for item, prior in zip(actual['items'], saved['items']):
        assert item['source'] == prior['source'] and item['name'] == prior['name']
        for index, view in enumerate(item['levels']):
            assert view['tokens'] and view['output'] == prior['levels'][index]['output']
            if item['name'] == 'diagnostic.c':
                assert view['rejected'] and 'modifiable lvalue' in view['diagnostics']
            else:
                assert all(view[k] for k in ('ast','ir','cfg','asm','output'))
                assert ('ssa' in view) == bool(index)
    if actual['host'] == saved['host']:
        assert html == (root/'docs/explorer.html').read_text(), 'regenerate the committed snapshot'
    if args.chrome:
        page.write_text(html.replace('</body>', probe+'</body>'))
        for size in ('1400,940', '390,820', '320,680'):
            result = subprocess.run([args.chrome, '--headless', '--disable-background-networking',
                                     '--no-first-run', '--disable-gpu', '--user-data-dir='+str(work/'profile'),
                                     '--window-size='+size, '--dump-dom', page.as_uri()],
                                    check=True, capture_output=True, timeout=90)
            assert b'<body data-checked="yes">' in result.stdout, (size, result.stderr[-500:])
    custom = work/'custom.c'
    custom.write_text('/* </script><script>bad()</script> */ int main(void){return 1;}')
    html = generate(custom)
    assert '<script>bad()' not in html
    assert all(v['output'] is None for v in data(html)['items'][0]['levels'])
    print('Verified snapshots, expected diagnostic, custom file escaping and disabled execution')
