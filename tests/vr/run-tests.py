from pathlib import Path
import subprocess
r=Path(__file__).resolve().parent
(r/"logs").mkdir(exist_ok=True)
names=['owned-rotation','drift-hold','view-frame','rotation-safety','tracking-gate','position-stability','paired-policy','eye-math','live-tracking-reset','pose-controls','diagnostic-history','return-recovery','reality-gesture','late-head','stage-continuity','head-distance','vr-settings-policy','yaml-options']
for name in names:
 exe=r/'logs'/name
 c=subprocess.run(['g++','-std=c++20','-Wall','-Wextra','-Werror',str(r/(name+'.cpp')),'-o',str(exe)],capture_output=True,text=True)
 assert c.returncode==0,c.stdout+c.stderr
 t=subprocess.run([str(exe)],capture_output=True,text=True)
 (r/'logs'/(name+'-test.log')).write_text(t.stdout+t.stderr)
 assert t.returncode==0,t.stdout+t.stderr
 print(name+': PASS')

# Generate and exercise the actual collision-lock functions against lightweight engine stubs.
import sys
subprocess.run([sys.executable, str(r / "test-collision-lock.py")], check=True)
