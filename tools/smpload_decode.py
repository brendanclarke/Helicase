#!/usr/bin/env python3
"""
Decode smpload.bin, the DEV sample-install trace (S107).

What: reads the binary trace that a DEV_MODE_LOGGING build writes to the card
root during Load:[Samples] and prints one line per record, with every code
named:
  - 'R' records (raw 32-byte FAT directory entries, one run per folder the
    installer entered) are printed as a table. VFAT long-name chains are
    rebuilt and judged by the firmware's own rules (asyncfatfs.c
    afatfs_objectScanAppendLfn() and the final checksum test in
    afatfs_findNextObject()), and each entry shows the display name the
    firmware resolves and whether the host-metadata filter hides it.
  - 'P' (pick) records are resolved to the picked entry's names by
    (sector, index).
  - 'W', 'S', 'T' records show the parse reason, sample step and table event.
Why: the device writes only fixed binary records (no text formatting in
firmware, user R3); all naming lives here.

Record format (filesystem.c, the comment above filesystem_installLogWrite()):
8-byte header, little-endian: kind (u8), code (u8), a (u16), b (u32); kind
'R' is followed by 32 raw directory-entry bytes. The file is truncated by each
install. A cleanly closed log has its exact size and ends with 'E'. A log cut
short by a hang or power loss keeps the open file's cluster-rounded size, and
the bytes after its last record are stale: an old cache sector, or the
previous install's log, 'E' included. Every 'Y' (sync) record carries a
sequence number and the install's nonce, so decoding stops at a 'Y' from
another install or out of sequence, at an unknown kind, or at an all-zero
header, and records after the last good 'Y' are flagged as unconfirmed.
An empty file means the install ran without a trace (a file slot was
already in use when it started).

Inputs: argv[1] = path to smpload.bin (read only).
Output: the decoded listing on stdout. Exit 0 when the 'E' end record is
present, 1 when it is missing, 2 on bad usage.
Keep in step with filesystem.c: FS_WAV_*, FS_INSTALL_S_*, FS_INSTALL_T_*,
FS_INSTALL_STEP_*, FS_TABLE_FILE_*, and fat_standard.c
fat_isHostMetadataName().
Standard library only.
"""
import struct
import sys

HEADER = struct.Struct('<BBHI')
RAW_BYTES = 32
LFN_OFFSETS = (1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30)
LFN_ENTRY_MAX = 4      # AFATFS_LONG_FILENAME_ENTRY_MAX
LFN_NAME_MAX = 48      # AFATFS_LONG_FILENAME_MAX

WAV_REASONS = {
    0x00: 'ok', 0x01: 'I/O: open failed', 0x02: 'I/O: filesystem not ready',
    0x10: 'under 12 bytes', 0x11: 'no RIFF/WAVE', 0x12: 'chunk past end',
    0x13: 'fmt chunk too short', 0x14: 'fmt chunk truncated',
    0x15: 'fmt rejected', 0x16: 'no fmt chunk', 0x17: 'no data chunk',
}
SAMPLE_STEPS = {
    0: 'installed', 1: 'skipped: parse', 2: 'skipped: no frames',
    3: 'skipped: begin refused', 4: 'failed: open', 5: 'failed: stream',
    6: 'failed: finish',
}
TABLE_VERDICTS = {0: 'take', 1: 'skip', 2: 'I/O', 3: 'mixed length/format/range'}
ABORT_STEPS = {
    1: 'pick', 2: 'parse I/O', 3: 'file changed since pass 1', 4: 'open',
    5: 'stream', 6: 'finish',
}

HOST_PREFIXES = ('._', '.trash-', 'com.apple.', '.com.apple.')
HOST_EXACT = {
    '.ds_store', '.spotlight-v100', '.fseventsd', '.trashes',
    '.temporaryitems', '.apdisk', '.volumeicon.icns', '__macosx',
    'system volume information', '$recycle.bin', 'thumbs.db', 'desktop.ini',
}


def host_hidden(name):
    low = name.lower()
    return low.startswith(HOST_PREFIXES) or low in HOST_EXACT


def lfn_checksum(sfn11):
    total = 0
    for byte in sfn11:
        total = (((total & 1) << 7) + (total >> 1) + byte) & 0xFF
    return total


def lfn_chars(raw):
    out = []
    for off in LFN_OFFSETS:
        ch = raw[off] | (raw[off + 1] << 8)
        if ch == 0x0000:
            break
        if ch == 0xFFFF:
            continue
        out.append(chr(ch) if ch < 0x80 else '_')
    return ''.join(out)


def lfn_shape_ok(raw):
    if raw[11] != 0x0F or raw[12] != 0 or raw[26] != 0 or raw[27] != 0:
        return False
    terminated = False
    for off in LFN_OFFSETS:
        ch = raw[off] | (raw[off + 1] << 8)
        if ch in (0x0000, 0xFFFF):
            terminated = True
        elif terminated:
            return False
    return True


def sfn_display(raw):
    """fat_convertFATStyleToFilename() + fat_applyFilenameCaseFlags()."""
    base = raw[0:8].decode('latin-1').replace(' ', '')
    ext = raw[8:11].decode('latin-1').split(' ')[0]
    if raw[12] & 0x08:
        base = base.lower()
    if raw[12] & 0x10:
        ext = ext.lower()
    return base + ('.' + ext if ext else '')


class Chain:
    def __init__(self):
        self.reset()

    def reset(self):
        self.valid = False
        self.malformed = False
        self.checksum = 0
        self.expected = 0
        self.count = 0
        self.parts = {}


def print_dir(entries, names):
    """Print one folder's raw entries; record SFN names by position."""
    chain = Chain()
    for index, sector, raw in entries:
        where = '[%d:%2d]' % (sector, index)
        first = raw[0]
        attrib = raw[11]
        if first == 0x00:
            print('  %s end of directory' % where)
            break
        if first == 0xE5:
            chain.reset()
            print('  %s deleted' % where)
            continue
        if (attrib & 0x0F) == 0x0F:
            seq = first & 0x1F
            note = ''
            if (seq == 0 or seq > LFN_ENTRY_MAX or (first & 0xA0)
                    or not lfn_shape_ok(raw)):
                chain.valid = False
                chain.malformed = True
                note = '  REJECTED (ordinal/shape)'
            elif first & 0x40:
                chain.reset()
                chain.valid = True
                chain.checksum = raw[13]
                chain.count = 1
                chain.expected = seq - 1
                chain.parts = {seq: lfn_chars(raw)}
            elif (not chain.valid or chain.expected != seq
                  or chain.checksum != raw[13]
                  or chain.count >= LFN_ENTRY_MAX):
                chain.valid = False
                chain.malformed = True
                note = '  REJECTED (out of sequence/checksum)'
            else:
                chain.parts[seq] = lfn_chars(raw)
                chain.count += 1
                chain.expected = seq - 1
            print("  %s LFN  ord=%02X cks=%02X '%s'%s"
                  % (where, first, raw[13], lfn_chars(raw), note))
            continue
        if attrib & 0x08:
            chain.reset()
            print('  %s volume label' % where)
            continue
        if attrib & 0x10 and raw[0:11] in (b'.          ', b'..         '):
            chain.reset()
            print('  %s %s' % (where, raw[0:2].decode('latin-1').strip()))
            continue
        sfn = sfn_display(raw)
        long_name = ''.join(chain.parts[k] for k in sorted(chain.parts))
        long_name = long_name[:LFN_NAME_MAX]
        sum_ok = chain.checksum == lfn_checksum(raw[0:11])
        if chain.malformed or (chain.valid and (chain.expected != 0
                                                or not sum_ok
                                                or long_name == '')):
            display, how = sfn, 'MALFORMED chain: SFN shown'
        elif chain.valid:
            display, how = long_name, 'LFN'
        else:
            display, how = sfn, 'SFN only'
        hidden = host_hidden(display)
        size = struct.unpack_from('<I', raw, 28)[0]
        cluster = (struct.unpack_from('<H', raw, 20)[0] << 16) | \
            struct.unpack_from('<H', raw, 26)[0]
        print("  %s %s sfn=%-12s attr=%02X nt=%02X size=%-8d clus=%-7d -> '%s' "
              '(%s%s)' % (where, 'DIR ' if attrib & 0x10 else 'FILE', sfn,
                          attrib, raw[12], size, cluster, display, how,
                          ', HIDDEN by host filter' if hidden else ''))
        names[(sector, index)] = (display, sfn)
        chain.reset()


def decode_table(code, a, b):
    if code == 1:
        return 'pass 1: file skipped (not a usable WAV), %d counted' % a
    if code == 2:
        return 'pass 1: table REFUSED (%s) after %d frames' % (
            TABLE_VERDICTS.get(b, b), a)
    if code == 3:
        return 'pass 1 done: %d frames of %d points' % (a, b)
    if code == 4:
        return 'begin REFUSED: %d frames of %d points (space, count or format)' % (a, b)
    if code == 5:
        return 'frame %d written' % a
    if code == 6:
        return 'pass 2: file skipped (not a usable WAV) before frame %d' % a
    if code == 7:
        return 'ABORT after %d frames: %s' % (a, ABORT_STEPS.get(b, b))
    if code == 8:
        return 'table INSTALLED: %d frames of %d points' % (a, b)
    return 'unknown table event %d (a=%d b=%d)' % (code, a, b)


def main(argv):
    if len(argv) != 2:
        print('usage: smpload_decode.py <smpload.bin>')
        return 2
    with open(argv[1], 'rb') as handle:
        data = handle.read()
    if not data:
        print('EMPTY LOG: this install ran without a trace '
              '(a file slot was already in use when it started)')
        return 1
    names = {}
    pending = None
    ended = False
    nonce = None
    syncs = 0
    offset = 0
    while offset + HEADER.size <= len(data):
        kind, code, a, b = HEADER.unpack_from(data, offset)
        if kind == 0 and code == 0 and a == 0 and b == 0:
            break
        if chr(kind) not in 'HDRPWSTYCE':
            print('?  unknown kind %02X at offset %d: stale bytes from here'
                  % (kind, offset))
            break
        offset += HEADER.size
        tag = chr(kind)
        if tag == 'R':
            if offset + RAW_BYTES > len(data):
                print('truncated R record')
                break
            if pending is None:
                pending = []
            pending.append((a, b, data[offset:offset + RAW_BYTES]))
            offset += RAW_BYTES
            continue
        if pending is not None:
            print_dir(pending, names)
            pending = None
        if tag == 'H':
            print('H  log v%d, catalogue v%d, sample flash free %d B' % (code, a, b))
        elif tag == 'D':
            print('D  entered %s folder, depth %d' % (
                'samples' if code == ord('s') else 'wavetables', a))
        elif tag == 'P':
            display, sfn = names.get((b, a), ('?', '?'))
            print("P  picked %s '%s' (sfn %s)%s%s  [%d:%d]" % (
                'folder' if code & 4 else 'file', display, sfn,
                ' long-name' if code & 1 else '',
                ' MALFORMED-LFN' if code & 2 else '', b, a))
        elif tag == 'W':
            if code == 0:
                print('W  parse ok: %d-bit, %d ch, data %d B' % (a & 0xFF, a >> 8, b))
            else:
                print('W  parse refused: %s' % WAV_REASONS.get(code, hex(code)))
        elif tag == 'S':
            print('S  sample %s (flash free %d B)' % (SAMPLE_STEPS.get(code, code), b))
        elif tag == 'T':
            print('T  ' + decode_table(code, a, b))
        elif tag == 'Y':
            if nonce is None and a == 1:
                nonce = b
            if b != nonce or a != syncs + 1:
                print('Y  sync record %d from another install or out of order: '
                      'stale bytes from here' % a)
                break
            syncs = a
            print('Y  sync point %d (on the card up to here)' % a)
        elif tag == 'C':
            print('C  commit %s: %d samples, %d wavetables' % (
                'ok' if code else 'FAILED', a, b))
        elif tag == 'E':
            print('E  end of install')
            ended = True
            break
    if pending is not None:
        print_dir(pending, names)
    if not ended:
        print('NO END RECORD: the install did not finish, or the log stopped. '
              'Lines after sync point %d are unconfirmed and may be stale.'
              % syncs)
    return 0 if ended else 1


if __name__ == '__main__':
    sys.exit(main(sys.argv))
