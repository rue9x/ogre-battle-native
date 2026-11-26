"""Explore from a save state: probe.py STATE OUTPREFIX FRAMES EVERY 'f0 f1 BTN; f0 f1 BTN; ...'
Writes OUTPREFIX.png (montage of shots every EVERY frames) and OUTPREFIX.st (end state)."""
import subprocess, sys, os
st, out, frames, every, script = sys.argv[1], sys.argv[2], int(sys.argv[3]), int(sys.argv[4]), sys.argv[5]
here = os.path.dirname(os.path.abspath(__file__))
exe = os.path.join(here, '..', 'build', 'ogre')
rom = os.path.join(here, '..', 'ogre.sfc')
sp = out + '.txt'
with open(sp, 'w') as f:
    for part in script.split(';'):
        part = part.strip()
        if part:
            f.write(part + '\n')
args = [exe, '--no-sram', '--headless', str(frames), '--script', sp, '--save-state', f'{frames-1}:{out}.st']
if st != '-':
    args += ['--load-state', st]
shots = []
for fr in range(every - 1, frames, every):
    p = f'{out}_{fr}.png'; shots.append(p); args += ['--shot', f'{fr}:{p}']
args.append(rom)
subprocess.run(args, stderr=subprocess.DEVNULL, check=True)
subprocess.run([sys.executable, os.path.join(here, 'montage.py'), out + '.png'] + shots[-16:], check=True)
for p in shots: os.remove(p)
