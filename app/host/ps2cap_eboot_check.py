"""0.86: the built app holds none of the 11-22 template's console-private bytes (Prism no longer compiles ps2_block.h in).

    python3 host/ps2cap_eboot_check.py build/prism_app.elf      exit 0 = none found, 1 = FOUND, 2 = BROKEN

The needles are tools/ps2_block_public.needles(lr/bench): every private field of every bench/ps2_block_*.bin capture
(pad records, LAN setup ...). Only their NAMES are printed, never a value. Calibrated on the 0.85.2 build, which compiled
the template in (it must report FOUND there)."""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "tools"))
try:
    import ps2_block_public
    nd = ps2_block_public.needles(os.path.join(HERE, "..", "..", "bench"))
    elf = open(sys.argv[1], "rb").read()
except Exception as e:	# noqa: BLE001
    print("BROKEN: %s" % type(e).__name__)
    sys.exit(2)
if not nd:
    print("BROKEN: no needles (no lr/bench/ps2_block_*.bin with private fields): the check would be blind")
    sys.exit(2)
hit = [k for k, v in nd.items() if v in elf]
if hit:
    print("FAIL %d of %d private field(s) of the template found in %s, e.g. %s" % (len(hit), len(nd), os.path.basename(sys.argv[1]), hit[0].split(" ", 1)[1]))
    sys.exit(1)
print("PASS none of %d private field(s) of the template in %s (%d bytes)" % (len(nd), os.path.basename(sys.argv[1]), len(elf)))
