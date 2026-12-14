"""Function inventory for the Ghidra export of SuperMeatBoy.exe.

Splits SuperMeatBoy.exe.c into functions and guesses which original source
file each one came from, using:
  1. assert/__FILE__ strings in the body ("SuperMeatBoy\\Src\\SMBMenu.cpp",
     "Src\\Engine.cpp")                                     -> evidence "file"
  2. SMB_1 vftable stores (constructors/destructors), mapped to a file by
     class name when a file of that name exists             -> evidence "vtable"
  3. call-graph propagation: an unassigned function whose assigned callers
     all sit in one file goes to that file                  -> evidence "callers"
Functions in the statically linked libraries (CRT, ConcRT, Crypto++, ...)
are tagged "lib" by name pattern so they don't count toward progress.

Writes docs/inventory.csv and docs/inventory_summary.md.

    python -I tools/inventory.py "<path to SuperMeatBoy.exe.c>" [docs dir]

Reconstruction progress is tracked by docs/progress.csv (address -> our
function); this script merges it in when present.
"""
import collections
import csv
import os
import re
import sys

SIG_NAME = re.compile(r'([A-Za-z_~][A-Za-z0-9_:~<>,\s\*]*?)\s*\(')
ADDR_IN_NAME = re.compile(r'_([0-9a-f]{8})$')
FILE_STR = re.compile(r'L?"((?:SuperMeatBoy\\\\)?Src\\\\[A-Za-z0-9_\\\\]+\.(?:cpp|h))"')
VTABLE = re.compile(r'SMB_1::([A-Za-z0-9_]+)::vftable')
CALL = re.compile(r'\b((?:thunk_)?FUN_[0-9a-f]{8}|[A-Za-z_][A-Za-z0-9_]*(?:::[A-Za-z_~][A-Za-z0-9_]*)+)\s*\(')
LIB_PREFIXES = ('Concurrency::', 'std::', 'CryptoPP::', '__', '_', 'Catch_', 'Unwind_', '`')
LIB_NAMES = re.compile(r'^(?:[a-z_][a-z0-9_]*|[A-Z][A-Za-z]+Ex?[AW]?)$')


def parse_functions(path):
    funcs = []
    with open(path, encoding='utf-8', errors='replace') as f:
        lines = f.read().split('\n')
    i, n = 0, len(lines)
    while i < n:
        if lines[i] == '{':
            j = i - 1
            while j >= 0 and lines[j].strip() == '':
                j -= 1
            sig = lines[j]
            # Signatures can wrap; walk back to the line that starts it.
            k = j
            while k > 0 and '(' not in lines[k] and lines[k - 1].strip():
                k -= 1
                sig = lines[k] + ' ' + sig
            end = i + 1
            while end < n and lines[end] != '}':
                end += 1
            m = SIG_NAME.search(sig.split('(')[0] + '(')
            name = m.group(1).split()[-1].lstrip('*') if m else '?'
            funcs.append({'name': name, 'sig': sig.strip(), 'start': k + 1, 'end': end + 1,
                          'body': '\n'.join(lines[i:end])})
            i = end + 1
        else:
            i += 1
    return funcs


def is_lib(name):
    if name.startswith(LIB_PREFIXES):
        return True
    if '::' in name and not name.startswith(('SMB_1::', 'Tweening::')):
        return not name.split('::')[0] in ('SMB_1',)
    if name.startswith(('FUN_', 'thunk_FUN_', 'LAB_')):
        return False
    return bool(LIB_NAMES.match(name))


def main():
    src = sys.argv[1]
    out_dir = sys.argv[2] if len(sys.argv) > 2 else os.path.join(os.path.dirname(__file__), '..', 'docs')
    funcs = parse_functions(src)
    by_name = {f['name']: f for f in funcs}

    known_files = set()
    for f in funcs:
        f['files'] = collections.Counter(s.replace('\\\\', '\\') for s in FILE_STR.findall(f['body']))
        known_files.update(f['files'])
        f['classes'] = sorted(set(VTABLE.findall(f['body'])))
        f['calls'] = set(c for c in CALL.findall(f['body']) if c in by_name and c != f['name'])
        m = ADDR_IN_NAME.search(f['name'])
        f['addr'] = int(m.group(1), 16) if m else None
        f['lib'] = is_lib(f['name'])
        f['file'], f['evidence'] = '', ''

    stem_to_file = {}
    for kf in known_files:
        stem_to_file[os.path.splitext(os.path.basename(kf))[0].lower()] = kf

    for f in funcs:
        if f['lib']:
            continue
        game = [x for x in f['files'] if x.startswith('SuperMeatBoy')]
        if f['files']:
            pick = (collections.Counter({k: f['files'][k] for k in game}) if game else f['files']).most_common(1)[0][0]
            f['file'], f['evidence'] = pick, 'file'
        elif f['classes']:
            for cls in f['classes']:
                hit = stem_to_file.get(cls.lower()) or stem_to_file.get(('smb' + cls).lower())
                if hit:
                    f['file'], f['evidence'] = hit, 'vtable'
                    break

    callers = collections.defaultdict(set)
    for f in funcs:
        for c in f['calls']:
            callers[c].add(f['name'])
    changed = True
    while changed:
        changed = False
        for f in funcs:
            if f['lib'] or f['file']:
                continue
            files = set(by_name[c]['file'] for c in callers[f['name']] if by_name[c]['file'])
            unassigned = [c for c in callers[f['name']] if not by_name[c]['file'] and not by_name[c]['lib']]
            if len(files) == 1 and not unassigned:
                f['file'], f['evidence'] = files.pop(), 'callers'
                changed = True

    # 4. Link order: MSVC emits each .obj's functions together, so an
    #    unassigned function between two functions with direct evidence
    #    ("file"/"vtable") from the same file, less than GAP bytes apart,
    #    belongs to it too. One pass only: chaining guesses spreads errors
    #    (templates and COMDAT-folded helpers land far from their .obj).
    GAP = 0x3000
    placed = sorted((f for f in funcs if f['addr'] is not None and not f['lib']), key=lambda f: f['addr'])
    last, pending = None, []
    for f in placed:
        if f['evidence'] not in ('file', 'vtable'):
            pending.append(f)
            continue
        if last is not None and last['file'] == f['file'] and f['addr'] - last['addr'] < GAP:
            for p in pending:
                if not p['file']:
                    p['file'], p['evidence'] = f['file'], 'between'
        last, pending = f, []

    progress = {}
    prog_path = os.path.join(out_dir, 'progress.csv')
    if os.path.exists(prog_path):
        with open(prog_path, newline='') as pf:
            for row in csv.DictReader(pf):
                progress[row['ghidra_name']] = row

    os.makedirs(out_dir, exist_ok=True)
    with open(os.path.join(out_dir, 'inventory.csv'), 'w', newline='') as cf:
        w = csv.writer(cf)
        w.writerow(['ghidra_name', 'address', 'export_lines', 'body_lines', 'kind', 'source_file',
                    'evidence', 'classes', 'reconstructed_as'])
        for f in funcs:
            w.writerow([f['name'], '%08x' % f['addr'] if f['addr'] is not None else '',
                        '%d-%d' % (f['start'], f['end']), f['end'] - f['start'],
                        'lib' if f['lib'] else 'game', f['file'], f['evidence'], ' '.join(f['classes']),
                        progress.get(f['name'], {}).get('our_function', '')])

    game = [f for f in funcs if not f['lib']]
    per_file = collections.defaultdict(lambda: [0, 0, 0, None, None])
    for f in game:
        e = per_file[f['file'] or '(unassigned)']
        e[0] += 1
        e[1] += f['end'] - f['start']
        e[2] += 1 if f['name'] in progress else 0
        if f['addr'] is not None:
            e[3] = f['addr'] if e[3] is None else min(e[3], f['addr'])
            e[4] = f['addr'] if e[4] is None else max(e[4], f['addr'])
    with open(os.path.join(out_dir, 'inventory_summary.md'), 'w') as sf:
        sf.write('# Function inventory (generated by tools/inventory.py)\n\n')
        sf.write('Functions in export: %d. Library (CRT, ConcRT, Crypto++, ...): %d. Game/engine: %d.\n\n'
                 % (len(funcs), len(funcs) - len(game), len(game)))
        ev = collections.Counter(f['evidence'] or 'none' for f in game)
        sf.write('Attribution evidence: %s.\n\n' % ', '.join('%s %d' % kv for kv in ev.most_common()))
        sf.write('| source file | address range | functions | export lines | reconstructed |\n|---|---|---|---|---|\n')
        for k, v in sorted(per_file.items(), key=lambda kv: (kv[0] == '(unassigned)', kv[1][3] or 0)):
            rng = '%08x-%08x' % (v[3], v[4]) if v[3] is not None and k != '(unassigned)' else ''
            sf.write('| %s | %s | %d | %d | %d |\n' % (k.replace('\\', '\\\\'), rng, v[0], v[1], v[2]))
    print('functions %d, game %d, assigned %d, files %d' % (
        len(funcs), len(game), sum(1 for f in game if f['file']), len(per_file) - 1))


if __name__ == '__main__':
    main()
