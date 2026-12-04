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
    d = bytearray(m.ART_OFF + 64); d[m.ART_OFF:m.ART_OFF + 4] = m.ART_ORIG
    open(src, 'wb').write(d)
    tool = os.path.join(os.path.dirname(__file__), '..', '..', 'tools', 'mtkpatch.py')
    r = subprocess.run([sys.executable, tool, src, dst, '--music-art', 'blank'], capture_output=True)
    check(r.returncode != 0, 'unknown build refused without --force')
    r = subprocess.run([sys.executable, tool, src, dst, '--music-art', 'blank', '--force'], capture_output=True)
    out = open(dst, 'rb').read()
    check(r.returncode == 0 and out[m.ART_OFF:m.ART_OFF + 4] == bytes.fromhex('0030a0e3'), 'blank patch written')
    check(sum(a != b for a, b in zip(out, d)) <= 4 and len(out) == len(d), 'only the one instruction changes')
    check(open(src, 'rb').read() == bytes(d), 'source untouched')
print('mtkpatch: %d checks, %d failed' % (checks, fails))
sys.exit(1 if fails else 0)
