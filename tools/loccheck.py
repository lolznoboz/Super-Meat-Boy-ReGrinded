"""Reference split of locdb.txt (English column, quotes removed) to compare
with loctest's output.   python -I tools/loccheck.py <locdb.txt> <loctest out>"""
import sys
text = open(sys.argv[1], 'rb').read().decode('utf-16')
rows = text.split('\r\n')
if rows and rows[-1] == '':
    rows.pop()
ref = []
for r in rows:
    cells = r.split('\t')
    ref.append(cells[1].replace('"', '').replace('\r', '').replace('\n', '\\n') if len(cells) > 1 else None)
got = open(sys.argv[2], encoding='utf-8').read().split('\n')[:-1]
print('reference rows', len(ref), 'loaded', len(got))
bad = [(i, a, b) for i, (a, b) in enumerate(zip(ref, got)) if a != b]
print('mismatches', len(bad))
for i, a, b in bad[:10]:
    print(i, repr(a)[:80], '|', repr(b)[:80])
