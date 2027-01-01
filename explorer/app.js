'use strict';
const snapshot = JSON.parse(document.getElementById('snapshot').textContent);
const el = id => document.getElementById(id);
const make = (tag, cls, value) => {
  const item = document.createElement(tag);
  if (cls) item.className = cls;
  if (value !== undefined) item.textContent = value;
  return item;
};
const titles = {tokens:'Expanded tokens', ast:'Typed syntax tree', ir:'IronIR',
  ssa:'SSA before sparse propagation', cfg:'Basic blocks and successors',
  asm:'x86-64 assembly', diagnostics:'Diagnostics and optimization report'};
const labels = {tokens:'Tokens', ast:'AST', ir:'IR', ssa:'SSA', cfg:'CFG', asm:'Assembly', diagnostics:'Diagnostics'};
const modes = ['-O0', '-O1', 'Compare'];
let item = snapshot.items[0], stage = 'ir', level = 1;

function code(text) {
  const pre = make('pre', 'code');
  const pattern = /(\/\/.*|"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*'|%[a-z]\w*|\$?-?\b\d+(?:\.\d+)?[uUlL]*\b|\b(?:int|unsigned|double|const|typedef|struct|void|return|if|while|for|func|ret|phi|jmp|br|load|store|call|addr|mov|i32|u32|u64|f64|identifier|number|punctuator|character|string)\b|\b(?:v\d+|B\d+|[A-Za-z_]\w*(?=\())\b)/g;
  for (const row of text.replace(/\n$/, '').split('\n')) {
    const line = make('span', 'line');
    row.split(pattern).forEach((part, i) => {
      if (!(i % 2)) { line.append(part); return; }
      const type = part.startsWith('//') ? 'c' : /^["']/.test(part) ? 's' :
        /^[-$\d]/.test(part) ? 'n' : /^(%|v\d|B\d)/.test(part) || row.includes(part+'(') ? 'v' : 'k';
      line.append(make('span', type, part));
    });
    pre.append(line);
  }
  return pre;
}

function graph(dot, prefix) {
  const container = make('div', 'graph');
  const edges = Array.from(dot.matchAll(/B(\d+) -> B(\d+) \[label="([^"]*)"\]/g));
  for (const [, id, name] of dot.matchAll(/B(\d+) \[label="([^"]+) B\d+"\]/g)) {
    const row = make('div', 'node');
    row.id = prefix+'B'+id;
    row.append(make('strong', '', name+' · B'+id));
    for (const [, from, to, kind] of edges) {
      if (from !== id) continue;
      const link = make('a', '', (kind || 'jump')+' → B'+to);
      link.href = '#'+prefix+'B'+to;
      row.append(link);
    }
    if (row.children.length === 1) row.append('exit');
    container.append(row);
  }
  const details = make('details');
  details.append(make('summary', '', 'View Graphviz source'), code(dot));
  container.append(details);
  return container;
}

function render() {
  const levels = level === 2 ? [0,1] : [level];
  const available = key => levels.some(i => key in item.levels[i]);
  if (!available(stage)) stage = 'diagnostics';
  for (const button of el('tabs').children) {
    button.disabled = !available(button.value);
    button.setAttribute('aria-pressed', String(stage === button.value));
  }
  [...el('levels').children].forEach((b,i) => b.setAttribute('aria-pressed', String(i === level)));
  el('heading').textContent = titles[stage];
  el('command').textContent = stage === 'diagnostics' ? '' :
    'ironc '+(level === 2 ? '' : modes[level]+' ')+(stage === 'ssa' ? '--emit-ssa' : '--dump-'+stage);
  const panes = el('panes');
  panes.replaceChildren();
  for (const i of levels) {
    const view = item.levels[i], pane = make('div','pane');
    const text = view[stage];
    const head = make('h2', '', modes[i]);
    if (text) head.append(make('small', '', text.trimEnd().split('\n').length+' lines'));
    pane.append(head);
    if (stage === 'diagnostics' || text === undefined) {
      const fallback = stage === 'ssa' ? 'SSA construction runs at -O1.' : 'No diagnostics.';
      pane.append(make('pre', 'diagnostics', text || fallback));
    } else pane.append(stage === 'cfg' ? graph(text, 'opt'+i) : code(text));
    panes.append(pane);
  }
  const current = item.levels[levels[0]];
  el('stdout').textContent = current.output ?? (current.rejected ? 'Compilation stopped.' : 'Custom file · execution disabled.');
  el('status').textContent = current.output !== null ? '✓ Verified · exit 0' : 'No execution';
}

function choose(index) {
  item = snapshot.items[index];
  el('file').textContent = item.name;
  el('tip').textContent = item.tip;
  el('count').textContent = item.source.trimEnd().split('\n').length+' lines';
  el('source').replaceChildren(code(item.source));
  if (item.levels[0].rejected) stage = 'diagnostics';
  else if (stage === 'diagnostics') stage = 'ir';
  render();
}
for (const [key, label] of Object.entries(labels)) {
  const b = make('button', '', label);
  b.value = key;
  b.onclick = () => { stage = key; render(); };
  el('tabs').append(b);
}
modes.forEach((label, i) => {
  const b = make('button', '', label);
  b.onclick = () => { level = i; render(); };
  el('levels').append(b);
});
el('version').textContent = snapshot.version+' · '+snapshot.host;
snapshot.items.forEach(entry => el('example').append(make('option','',entry.title)));
el('example').onchange = () => choose(el('example').selectedIndex);
choose(0);
