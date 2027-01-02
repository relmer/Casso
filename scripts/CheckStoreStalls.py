"""Finds store-forwarding stalls in `dumpbin /disasm:nobytes` text.

A processor can pass a store's bytes straight to a later load only when one
store has every byte the load needs. A value built on the stack in small
stores and then copied with wider loads fails that test, and each such load
takes about a dozen more cycles. In C++ the cause is usually a local that is
filled in and then copied to its destination:

    outEvent       = IoEvent();         // built on the stack, then copied
    outEvent.cycle = cycle;

    std::construct_at (&outEvent);      // built in its destination
    outEvent.cycle = cycle;

Two cases are found: the stores and the load in one function, and a caller
whose stores are read by a function it passes the address to. The text is read
in order with no flow analysis, so a hit can be on two branches that never run
together. Used by CheckStoreStalls.ps1.
"""

import argparse
import collections
import re
import subprocess
import sys

WIDTHS = {'byte': 1, 'word': 2, 'dword': 4, 'qword': 8, 'mmword': 8, 'xmmword': 16, 'oword': 16, 'ymmword': 32}
ARGUMENTS = ('rcx', 'rdx', 'r8', 'r9')
STACK = ('rsp', 'rbp')

#  A store this many instructions before the load is in the cache by then.
WINDOW = 60

#  Loads narrower than this are mostly a bool or a Word read back, and cheap.
MIN_LOAD = 8

LABEL = re.compile(r'^(\S.*):\s*$')
INSTRUCTION = re.compile(r'^\s+[0-9A-F]{16}: (\S+)\s*(.*)$')
MEMORY = re.compile(r'(byte|word|dword|qword|xmmword|ymmword|oword|mmword) ptr \[([^\]]+)\]')
ADDRESS = re.compile(r'^(r\w+)(?:([+-])([0-9A-F]+)h?)?$')


def parse_address(text):
    """The register and offset of a simple address, or None."""
    match = ADDRESS.match(text.replace(' ', ''))
    if not match:
        return None
    offset = int(match.group(3), 16) if match.group(3) else 0
    return match.group(1), -offset if match.group(2) == '-' else offset


class Scan:
    def __init__(self):
        self.within = collections.Counter()
        self.calls = []
        self.reads = collections.defaultdict(list)
        self.start(None)

    def start(self, name):
        self.name = name
        self.index = 0
        self.stores = {}
        self.passed = {}
        self.alias = {register: (register, 0) for register in ARGUMENTS}
        self.before_call = True

    def has_narrow_store(self, register, offset, width):
        for byte in range(offset, offset + width):
            store = self.stores.get((register, byte))
            if store and store[0] < width and self.index - store[1] < WINDOW:
                return True
        return False

    def on_call(self, target):
        for argument, (register, offset) in self.passed.items():
            stored = {key[1] - offset: store[0] for key, store in self.stores.items()
                      if key[0] == register and 0 <= key[1] - offset < 160 and self.index - store[1] < WINDOW}
            if stored:
                self.calls.append((self.name, target, argument, stored))
        self.stores = {}
        self.passed = {}
        self.alias = {}
        self.before_call = False

    def on_store(self, memory):
        address = parse_address(memory.group(2))
        width = WIDTHS[memory.group(1)]
        if address and address[0] in STACK:
            for byte in range(width):
                self.stores[(address[0], address[1] + byte)] = (width, self.index)

    def on_load(self, memory):
        address = parse_address(memory.group(2))
        width = WIDTHS[memory.group(1)]
        if not address or width < MIN_LOAD:
            return
        if address[0] in STACK and self.has_narrow_store(address[0], address[1], width):
            self.within[self.name] += 1
        if self.before_call and address[0] in self.alias:
            base, offset = self.alias[address[0]]
            self.reads[self.name].append((base, offset + address[1], width))

    def on_register_write(self, operation, target, source):
        address = parse_address(source.strip().strip('[]')) if operation == 'lea' else None
        self.passed.pop(target, None)
        if target in ARGUMENTS and address and address[0] in STACK:
            self.passed[target] = address
        if operation == 'mov' and source in self.alias:
            self.alias[target] = self.alias[source]
        elif address and address[0] in self.alias:
            base, offset = self.alias[address[0]]
            self.alias[target] = (base, offset + address[1])
        else:
            self.alias.pop(target, None)

    def read(self, lines):
        for line in lines:
            match = INSTRUCTION.match(line)
            if not match:
                match = LABEL.match(line)
                if match:
                    self.start(match.group(1))
                continue

            operation, arguments = match.groups()
            self.index += 1

            if operation == 'call':
                self.on_call(arguments.strip())
                continue
            if operation == 'ret':
                self.stores = {}
                continue

            target, comma, source = arguments.partition(',')
            if not comma:
                continue

            written, loaded = MEMORY.search(target), MEMORY.search(source)
            if loaded:
                self.on_load(loaded)
            if written and 'mov' in operation:
                self.on_store(written)
            elif not written:
                self.on_register_write(operation, target, source)

    def get_hits(self):
        """(function, callee or None) for each stall found."""
        hits = [(name, None) for name in self.within]
        for name, target, argument, stored in self.calls:
            for base, offset, width in self.reads.get(target, ()):
                if base == argument and any(0 < stored.get(offset + byte, 0) < width for byte in range(width)):
                    hits.append((name, target))
                    break
        return sorted(set(hits), key=lambda hit: (hit[0], hit[1] or ''))


def demangle(names, undname):
    """Maps each decorated name to Class::Function."""
    names = sorted(set(names))
    result = {}
    for start in range(0, len(names), 50):
        part = names[start:start + 50]
        text = subprocess.run([undname, '0x1000'] + part, capture_output=True, text=True).stdout
        plain = re.findall(r'^is :- "(.*)"$', text, re.M)
        result.update(zip(part, plain) if len(plain) == len(part) else ((name, name) for name in part))
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--undname', required=True)
    parser.add_argument('--busy', required=True, help='file of regular expressions, one per line')
    parser.add_argument('--all', action='store_true', help='list every hit, not only those in busy functions')
    options = parser.parse_args()

    with open(options.busy, encoding='utf-8') as file:
        patterns = [line.split('#')[0].strip() for line in file]
    busy = re.compile('|'.join(f'(?:{pattern})' for pattern in patterns if pattern))

    scan = Scan()
    scan.read(sys.stdin)
    hits = scan.get_hits()
    plain = demangle([name for hit in hits for name in hit if name], options.undname)

    count = 0
    for name, target in hits:
        text = plain[name] + (f' -> {plain[target]}' if target else '')
        if options.all or busy.match(plain[name]) or (target and busy.match(plain[target])):
            print(text)
            count += 1

    sys.stderr.write(f'{count} listed of {len(hits)} found\n')
    return 1 if count and not options.all else 0


if __name__ == '__main__':
    sys.exit(main())
