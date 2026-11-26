"""wramdiff.py STATE FRAMES 'scriptA' 'scriptB' ... : run each script from STATE, diff WRAM at the end."""
import subprocess, sys, os
here = os.path.dirname(os.path.abspath(__file__))
exe = os.path.join(here, '..', 'build', 'ogre'); rom = os.path.join(here, '..', 'ogre.sfc')
st, frames = sys.argv[1], int(sys.argv[2])
dumps = []
for k, sc in enumerate(sys.argv[3:]):
    sp = f'/tmp/claude-1000/wd_{k}.txt'; os.makedirs('/tmp/claude-1000', exist_ok=True)
    open(sp, 'w').write('\n'.join(p.strip() for p in sc.split(';') if p.strip()) + '\n')
    out = f'/tmp/claude-1000/wd_{k}.bin'
    subprocess.run([exe, '--no-sram', '--load-state', st, '--headless', str(frames), '--script', sp, '--dump-wram', out, rom], capture_output=True)
    dumps.append(open(out, 'rb').read())
for a in range(0x20000):
    vals = [d[a] for d in dumps]
    if len(set(vals)) > 1:
        print('%05X' % a, ' '.join('%02X' % v for v in vals))
