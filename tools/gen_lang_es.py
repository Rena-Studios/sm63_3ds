#!/usr/bin/env python3
"""source/lang_es.c from tools/lang_es.json: the game's English texts and their
Spanish translations (lang.h), sorted for tr()'s binary search, and the list
of the atlases that have a Spanish one (gfx/<name>_es.t3s).

usage: gen_lang_es.py <project_dir>

A text is found by its exact English (as the code has it, after the C
compiler joins its pieces); a Spanish text keeps the English one's printf
formats (%d, %s...) and its <b>/<i> tags."""
import json, os, re, sys

FMT = re.compile(r'%[-+ #0]*\d*(?:\.\d+)?[hlLz]*[diouxXeEfgGcsp%]')

def cstr(s):
    out = []
    for ch in s:
        o = ord(ch)
        if ch == '\\': out.append('\\\\')
        elif ch == '"': out.append('\\"')
        elif ch == '\n': out.append('\\n')
        elif ch == '\t': out.append('\\t')
        elif o < 32 or o == 127: out.append('\\%03o' % o)
        else: out.append(ch)
    return '"' + ''.join(out).replace('??', '?\\?') + '"'

def main():
    root = sys.argv[1] if len(sys.argv) > 1 else '.'
    pairs = json.load(open(os.path.join(root, 'tools', 'lang_es.json'), encoding='utf-8'))
    seen = set()
    for p in pairs:
        if p['en'] in seen:
            sys.exit('twice: %r' % p['en'])
        seen.add(p['en'])
        if '%' in p['en'] and FMT.findall(p['en']) != FMT.findall(p['es']) and '% ' not in p['en']:
            print('warning: formats differ: %r' % p['en'])
    pairs.sort(key=lambda p: p['en'].encode('utf-8'))
    gfx = os.path.join(root, 'gfx')
    sheets = sorted(f[:-7] for f in os.listdir(gfx) if f.endswith('_es.t3s'))
    with open(os.path.join(root, 'source', 'lang_es.c'), 'w', encoding='utf-8') as f:
        f.write('// The Spanish texts (lang.h): each English text of the game and its translation,\n'
                '// sorted by the English one (strcmp) for tr()\'s binary search. Generated from\n'
                '// tools/lang_es.json by tools/gen_lang_es.py; edited there, not here.\n\n#include "lang.h"\n\n')
        f.write('const LangPair langEs[] = {\n')
        for p in pairs:
            f.write('\t{ %s,\n\t  %s },\n' % (cstr(p['en']), cstr(p['es'])))
        f.write('};\nconst int langEsCount = sizeof(langEs) / sizeof(langEs[0]);\n\n')
        f.write('// the atlases with a Spanish one: gfx/<name>_es.t3s\n')
        f.write('const char *const langEsSheets[] = {\n')
        for s in sheets:
            f.write('\t"%s",\n' % s)
        f.write('};\nconst int langEsSheetCount = %d;\n' % len(sheets))
    print(len(pairs), 'texts,', len(sheets), 'atlases')

main()
