#!/usr/bin/env python3
"""
GenerateZ80Vectors.py -- Pack the SingleStepTests Z80 vectors into one file.

Source: https://github.com/SingleStepTests/z80 (MIT license)

The Z80 has about 1,600 opcode sequences, so a file per opcode, as the 6502
sets have, isn't practical. Each run writes one packed file with every opcode.

    GenerateZ80Vectors.py --out <file>             the full set
    GenerateZ80Vectors.py --reduced-out <file>     the first --vectors of each

Both options can be given, and the archive is then parsed once.

The reduced set is UnitTest/HarteVectors/z80/z80.bin, which is compiled into
the test DLL as a resource. The first N vectors are kept; they are in random
order upstream, so the first N are a fair sample.

Format, little-endian:

    char[4]    "Z80V"
    uint16     format version
    uint16     opcode count

    Per opcode:
      uint8      group: 0 main, 1 CB, 2 ED, 3 DD, 4 FD, 5 DDCB, 6 FDCB
      uint8      opcode
      uint16     vector count

      Per vector:
        uint8      T-states
        state      before
        state      after
        uint8      port access count
          uint16     port
          uint8      value
          uint8      1 for a write, 0 for a read

    A state is the words AF BC DE HL AF' BC' DE' HL' IX IY SP PC WZ, the bytes
    I R Q IM IFF1 IFF2 EI, a byte with the RAM entry count, and a word address
    and a byte value for each entry.
"""

import argparse
import concurrent.futures
import io
import json
import os
import re
import struct
import sys
import tempfile
import urllib.request
import zipfile


ARCHIVE_URL    = 'https://codeload.github.com/SingleStepTests/z80/zip/refs/heads/main'
FORMAT_VERSION = 1

# Opcode sequences upstream publishes. A different number means that the
# archive isn't the one this script was written for, or is incomplete.
EXPECTED_OPCODES = 1604

GROUPS = {
    '':      0,
    'cb':    1,
    'ed':    2,
    'dd':    3,
    'fd':    4,
    'dd cb': 5,
    'fd cb': 6,
}

NAME_RE = re.compile(r'/v1/(?:(dd cb|fd cb) __ |(cb|ed|dd|fd) )?([0-9a-f]{2})\.json$')


def pack_state(state):
    """One register set and its RAM."""
    words = [state['a'] << 8 | state['f'],
             state['b'] << 8 | state['c'],
             state['d'] << 8 | state['e'],
             state['h'] << 8 | state['l'],
             state['af_'], state['bc_'], state['de_'], state['hl_'],
             state['ix'], state['iy'], state['sp'], state['pc'], state['wz']]
    data  = struct.pack('<13H', *words)
    data += struct.pack('<7B', state['i'], state['r'], state['q'], state['im'],
                        state['iff1'], state['iff2'], state['ei'])
    data += struct.pack('<B', len(state['ram']))

    for address, value in state['ram']:
        data += struct.pack('<HB', address, value)

    return data


def pack_vector(vector):
    """One vector. The T-state count is the length of the recorded bus trace."""
    ports = vector.get('ports', [])
    data  = struct.pack('<B', len(vector['cycles']))
    data += pack_state(vector['initial'])
    data += pack_state(vector['final'])
    data += struct.pack('<B', len(ports))

    for port, value, kind in ports:
        data += struct.pack('<HBB', port, value, 1 if kind == 'w' else 0)

    return data


def list_opcodes(archive):
    """(group, opcode, archive member) for every opcode file, sorted."""
    opcodes = []

    for name in archive.namelist():
        match = NAME_RE.search(name)

        if match:
            prefix = match.group(1) or match.group(2) or ''
            opcodes.append((GROUPS[prefix], int(match.group(3), 16), name))

    return sorted(opcodes)


def pack_opcode(job):
    """(vector count, full bytes, reduced count, reduced bytes) for one opcode."""
    path, name, keep = job

    with zipfile.ZipFile(path) as archive:
        with archive.open(name) as member:
            vectors = json.load(io.TextIOWrapper(member, encoding='utf-8'))

    if not vectors:
        raise ValueError('%s has no vectors' % name)

    packed  = [pack_vector(v) for v in vectors]
    reduced = packed[:keep]

    return len(packed), b''.join(packed), len(reduced), b''.join(reduced)


def open_output(path, opcode_count):
    """The output file with its header written, or None for no path."""
    if not path:
        return None

    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    out = open(path, 'wb')
    out.write(b'Z80V' + struct.pack('<HH', FORMAT_VERSION, opcode_count))

    return out


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--out', default='', help='full set to write')
    parser.add_argument('--reduced-out', default='', help='reduced set to write')
    parser.add_argument('--vectors', type=int, default=10,
                        help='vectors per opcode in the reduced set (default: 10)')
    parser.add_argument('--archive', default='',
                        help='a copy of the upstream zip, instead of a download')
    args = parser.parse_args()

    if not args.out and not args.reduced_out:
        parser.error('--out or --reduced-out is required')

    path = args.archive
    temp = ''

    if not path:
        handle, temp = tempfile.mkstemp(suffix='.zip', prefix='z80_vectors_')
        os.close(handle)
        print('Downloading %s' % ARCHIVE_URL, flush=True)
        urllib.request.urlretrieve(ARCHIVE_URL, temp)
        path = temp

    try:
        with zipfile.ZipFile(path) as archive:
            opcodes = list_opcodes(archive)

        if len(opcodes) != EXPECTED_OPCODES:
            print('error: %d opcode files in the archive, expected %d'
                  % (len(opcodes), EXPECTED_OPCODES), file=sys.stderr)
            return 1

        jobs    = [(path, name, args.vectors) for _, _, name in opcodes]
        workers = max(1, min(8, (os.cpu_count() or 2) // 2))
        full    = open_output(args.out, len(opcodes))
        reduced = open_output(args.reduced_out, len(opcodes))
        total   = 0

        with concurrent.futures.ProcessPoolExecutor(workers) as pool:
            for (group, opcode, _), packed in zip(opcodes, pool.map(pack_opcode, jobs, chunksize=8)):
                count, data, reduced_count, reduced_data = packed
                total += count

                if full:
                    full.write(struct.pack('<BBH', group, opcode, count) + data)

                if reduced:
                    reduced.write(struct.pack('<BBH', group, opcode, reduced_count) + reduced_data)

        for out in (full, reduced):
            if out:
                out.close()
                print('%s: %.1f MB' % (out.name, os.path.getsize(out.name) / 1048576.0))
    finally:
        if temp:
            os.remove(temp)

    print('%d opcodes, %d vectors each at most in the reduced set, %d vectors in all'
          % (len(opcodes), args.vectors, total))

    return 0


if __name__ == '__main__':
    sys.exit(main())
