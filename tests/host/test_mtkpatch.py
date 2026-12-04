"""Host test for tools/mtkpatch.py: instruction encoding and patching a synthetic file (no car files needed)."""
import os, struct, subprocess, sys, tempfile
sys.path.insert(0, os.path.join(os.path.dirname(__file__), '..', '..', 'tools'))
import mtkpatch as m

fails = checks = 0
def check(ok, what):
    global fails, checks
    checks += 1
    if not ok: fails += 1; print('FAIL', what)

check(m.decode_id(struct.unpack('<I', m.ART_ORIG)[0]) == 2891, 'original instruction decodes to id 2891')
check(m.decode_id(0xE3A03000) == 0, 'mov r3, #0 is id 0')
for pid in (1, 255, 2891, 2900, 2816 + 1020, 2000, 3000, 4096, 5104):
    w = m.encode_id(pid)
    check(w is not None and m.decode_id(w) == pid, 'encode/decode %d' % pid)
with tempfile.TemporaryDirectory() as t:
    src, dst = os.path.join(t, 'a.exe'), os.path.join(t, 'b.exe')
    d = bytearray(m.BT_OFF + 64); d[m.ART_OFF:m.ART_OFF + 4] = m.ART_ORIG; d[m.BT_OFF:m.BT_OFF + 4] = m.BT_PAIRING
    open(src, 'wb').write(d)
    tool = os.path.join(os.path.dirname(__file__), '..', '..', 'tools', 'mtkpatch.py')
    r = subprocess.run([sys.executable, tool, src, dst, '--music-art', 'blank'], capture_output=True)
    check(r.returncode != 0, 'unknown build refused without --force')
    r = subprocess.run([sys.executable, tool, src, dst, '--music-art', 'blank', '--force'], capture_output=True)
    out = open(dst, 'rb').read()
    check(r.returncode == 0 and out[m.ART_OFF:m.ART_OFF + 4] == bytes.fromhex('0030a0e3'), 'blank patch written')
    check(sum(a != b for a, b in zip(out, d)) <= 4 and len(out) == len(d), 'only the one instruction changes')
    check(open(src, 'rb').read() == bytes(d), 'source untouched')
    r = subprocess.run([sys.executable, tool, src, dst, '--music-art', 'blank', '--bt-start', 'music', '--force'], capture_output=True)
    out = open(dst, 'rb').read()
    check(r.returncode == 0 and out[m.BT_OFF:m.BT_OFF + 4] == m.BT_MUSIC and out[m.ART_OFF:m.ART_OFF + 4] == bytes.fromhex('0030a0e3'),
          'both patches written')
    check(sum(a != b for a, b in zip(out, d)) <= 8, 'only the two instructions change')
    # the branch: bls at VA 0x39398 must land on VA 0x393b4 (mov r0, #4); ARM target = pc + 8 + imm24 * 4
    imm = struct.unpack('<I', m.BT_MUSIC)[0] & 0xFFFFFF
    check(0x39398 + 8 + imm * 4 == 0x393b4 and m.BT_OFF == 0x39398 - 0x11000 + 0x400, 'branch target is the music page')
    r = subprocess.run([sys.executable, tool, dst, os.path.join(t, 'c.exe'), '--bt-start', 'pairing', '--force'], capture_output=True)
    check(r.returncode == 0 and open(os.path.join(t, 'c.exe'), 'rb').read()[m.BT_OFF:m.BT_OFF + 4] == m.BT_PAIRING, 'pairing restores')
    bad = bytearray(d); bad[m.BT_OFF] = 0x11; open(src, 'wb').write(bad)
    r = subprocess.run([sys.executable, tool, src, dst, '--bt-start', 'music', '--force'], capture_output=True)
    check(r.returncode != 0, 'unknown bytes at the BT spot refused')
print('mtkpatch: %d checks, %d failed' % (checks, fails))
sys.exit(1 if fails else 0)
