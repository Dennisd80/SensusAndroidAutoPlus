#!/usr/bin/env python3
"""All tests, side by side: the core on the PC, the unit's program in the emulator, the page.  python tests/run.py"""
import json, os, subprocess, sys, time
from concurrent.futures import ThreadPoolExecutor
HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
t = time.time()
first = subprocess.run([sys.executable, os.path.join(HERE, "tests", "core_test.py")], capture_output=True, text=True, errors="replace")     # it makes the certificates the others use
jobs = {"core": first}
if subprocess.call([sys.executable, os.path.join(HERE, "build.py"), "test"], stdout=subprocess.DEVNULL): sys.exit("the program for the test of the map cannot be built")
STORIES = [*range(1, 49), *range(101, 121), *range(132, 160), *range(180, 188), *range(200, 218), *range(171, 176)]                  # from 101 on: an IHU 3.0, the service, and what a 3.2 has from them
run = {"%s story %d" % (cpu, i): [os.path.join(HERE, "tests", "emulate.py"), str(i)] for cpu in ("A9", "A15") for i in STORIES}
run["page"] = [os.path.join(HERE, "tests", "page.py")]
run["ring"] = [os.path.join(HERE, "tests", "ring.py")]
run["refresh"] = [os.path.join(HERE, "tests", "beat.py")]
run["bands"] = [os.path.join(HERE, "tests", "bands.py")]
run["3.0 picture"] = [os.path.join(HERE, "tests", "graph30.py")]
run["page on 5.1"] = [os.path.join(HERE, "tests", "page51.py")]
run["surface"] = [os.path.join(HERE, "tests", "clusterout.py")]
run["other writing"] = [os.path.join(HERE, "tests", "words.py")]
run["letters"] = [os.path.join(HERE, "tests", "letters_test.py")]
run["map thread"] = [os.path.join(HERE, "tests", "cluster_test.py")]
run["sound decoder"] = [os.path.join(HERE, "tests", "aac.py")]
run["map colours"] = [os.path.join(HERE, "tests", "convert.py")]
# as many at a time as there are processors, for more of them only get in each other's way; those that took longest the last time first, so that none is left alone at the end
TIMES = os.path.join(HERE, "build", "times.json")
try: took = json.load(open(TIMES))
except (OSError, ValueError): took = {}
def one_of(k):
    t0 = time.time(); p = subprocess.run([sys.executable] + run[k], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace", env=dict(os.environ, CPU=k.split()[0]))
    took[k] = round(time.time() - t0, 1); return p
pool = ThreadPoolExecutor(os.cpu_count() or 4)
ps = {k: pool.submit(one_of, k) for k in sorted((k for k, v in run.items() if os.path.exists(v[0])), key=lambda k: -took.get(k, 60 if k.endswith(" story 1") else 5))}
bad = 0
for k, p in [("core", None)] + [(k, ps[k]) for k in run if k in ps]:
    out, code = (first.stdout + first.stderr, first.returncode) if p is None else (p.result().stdout, p.result().returncode)
    lines = out.splitlines()
    print("%-12s %3d ok  %s" % (k, sum(l.startswith("ok ") for l in lines), "" if not code else "FAILED"))
    if code: bad = 1; print("\n".join("         " + l[:230] for l in lines if not l.startswith("ok ") and ("FAIL" in l or "Error" in l or "File" in l)))
    open(os.path.join(HERE, "build", k.replace(" ", "-") + ".txt"), "w", encoding="utf-8").write(out)
json.dump(dict(took), open(TIMES, "w"))
for cpu in ("A9", "A15"):                                    # after story 13, whose messages it compares with those of the 3.0's own library
    p = subprocess.run([sys.executable, os.path.join(HERE, "tests", "vdp_same.py")], capture_output=True, text=True, errors="replace", env=dict(os.environ, CPU=cpu))
    print("%-12s %s" % (cpu + " same", (p.stdout + p.stderr).strip()[-300:])); bad |= p.returncode != 0
print("%.0f s" % (time.time() - t))
sys.exit(bad)
