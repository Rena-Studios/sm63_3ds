#!/usr/bin/env python3
"""Puts function names and lines on the crashes of a crashlog.txt.

usage: crashlog.py <crashlog.txt> <sm63_3ds.elf> [addr2line]

The .elf must come from the same build as the log ("version ..." in the crash):
the "sm63_3ds-elf" artifact of its run on GitHub Actions. The addresses of the
stack are only guesses at who called what.
"""
import re, subprocess, sys

log, elf = sys.argv[1], sys.argv[2]
tool = sys.argv[3] if len(sys.argv) > 3 else 'arm-none-eabi-addr2line'
nm = tool.replace('addr2line', 'nm')

base = None
for l in subprocess.run([nm, elf], capture_output=True, text=True, check=True).stdout.split('\n'):
    p = l.split()
    if len(p) == 3 and p[2] == 'logInit':
        base = int(p[0], 16)
if base is None:
    sys.exit('no logInit in ' + elf)


def names(addresses):
    out = subprocess.run([tool, '-f', '-s', '-e', elf] + ['%x' % a for a in addresses],
                         capture_output=True, text=True, check=True).stdout.split('\n')
    return ['%s (%s)' % (out[2 * i], out[2 * i + 1]) for i in range(len(addresses))]


shift = 0
crash = stack = False
for l in open(log, encoding='utf-8', errors='replace'):
    l = l.rstrip('\n')
    print(l)
    if l.startswith('CRASH'):
        crash = True
    m = re.search(r'logInit at ([0-9A-F]{8})', l)
    if m:
        shift = int(m.group(1), 16) - base
    m = re.match(r'  pc ([0-9A-F]{8})  lr ([0-9A-F]{8})', l)
    if m and crash:
        for what, name in zip(('pc', 'lr'), names([int(a, 16) - shift for a in m.groups()])):
            print('      %s: %s' % (what, name))
    if stack and re.match(r'    [0-9A-F]{8}', l):
        a = [int(x, 16) - shift for x in l.split()]
        for x, name in zip(a, names(a)):
            if not name.startswith('??'):
                print('      ' + name)
    elif l.strip() != 'stack:':
        stack = False
    if l.strip() == 'stack:':
        stack = True
