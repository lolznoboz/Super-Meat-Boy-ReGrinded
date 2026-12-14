"""Print functions from the Ghidra export by name, using docs/inventory.csv.

    python -I tools/showfn.py <SuperMeatBoy.exe.c> FUN_004f1c00 [more names...]
"""
import csv, os, sys
inv = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'docs', 'inventory.csv')
rows = {r['ghidra_name']: r for r in csv.DictReader(open(inv, newline=''))}
lines = open(sys.argv[1], encoding='utf-8', errors='replace').read().split('\n')
for name in sys.argv[2:]:
    r = rows.get(name)
    if not r:
        print('// %s: not found\n' % name)
        continue
    a, b = map(int, r['export_lines'].split('-'))
    print('// ==== %s  [%s] lines %d-%d' % (name, r['source_file'] or '?', a, b))
    print('\n'.join(lines[a - 1:b]))
    print()
