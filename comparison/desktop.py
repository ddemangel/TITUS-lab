"""Private desktop measurements. Use the same programs and answers as the Linux driver."""
import os
import platform
import random
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path
from time import perf_counter_ns

ROOT = Path(__file__).resolve().parents[1]
SUFFIX = ".exe" if os.name == "nt" else ""
CASES = {
    "numeric": ("selfhost/tests/numeric.titus", 750599939293184),
    "wide": ("bench/wide.titus", 27418815847464960),
    "sum": ("bench/sum.titus", -4194304),
    "dot": ("bench/dot.titus", 375282789777408),
}

def validate(command, answer):
    start = perf_counter_ns()
    run = subprocess.run(command, stdout=subprocess.PIPE, check=True, timeout=15)
    duration = perf_counter_ns() - start
    if run.stdout.replace(b"\r\n", b"\n") != f"{answer}\n".encode("ascii"):
        raise ValueError(f"{command[0]} returned {run.stdout!r}, expected {answer}")
    return duration

def main():
    titus = Path(sys.argv[1]).resolve(strict=True)
    print(platform.platform(), platform.machine(), sys.version, flush=True)
    subprocess.run([titus, "--version"], check=True)
    subprocess.run(["rustc", "-vV"], check=True)
    rng = random.Random(1212)
    with tempfile.TemporaryDirectory() as work:
        folder = Path(work)
        validate([titus, "run", ROOT / "examples/invoice.titus"], 1480)
        invoice = folder / ("invoice" + SUFFIX)
        subprocess.run([titus, "build", ROOT / "examples/invoice.titus", "-o", invoice], check=True)
        validate([invoice], 1480)
        for checks in ("on", "off"):
            subprocess.run(["rustc", "--edition", "2021", "-C", "opt-level=3",
                            "-C", "target-cpu=native", "-C", "overflow-checks=" + checks,
                            ROOT / "comparison/numeric.rs", "-o", folder / ("Rust_" + checks + SUFFIX)],
                           check=True)
        print("case\ttrial\tposition\tbuild\telapsed_ns")
        for name, (source, answer) in CASES.items():
            app = folder / ("TITUS-" + name + SUFFIX)
            subprocess.run([titus, "build", ROOT / source, "-o", app], check=True)
            script = folder / ("Python-" + name)
            shutil.copyfile(ROOT / "comparison/numeric.py", script)
            commands = {"TITUS": [app], "Python": [sys.executable, script]}
            for build in ("Rust_on", "Rust_off"):
                exe = folder / (build + "-" + name + SUFFIX)
                shutil.copy2(folder / (build + SUFFIX), exe)
                commands[build] = [exe]
            order = list(commands)
            for trial in range(-1, 32):
                rng.shuffle(order)
                for pos, build in enumerate(order, 1):
                    ns = validate(commands[build], answer)
                    if trial > 0:
                        print(name, trial, pos, build, ns, sep="\t")
            print("Validated", name, flush=True)
            if len(sys.argv)==3:
                # A separate, paired experiment on this host. Leave the
                # standard four-way measurements and their shuffle intact.
                ref=folder / ("Reference-"+name+SUFFIX)
                subprocess.run([Path(sys.argv[2]).resolve(strict=True),"build",ROOT/source,"-o",ref],check=True)
                print("Linked image sizes",name,ref.stat().st_size,app.stat().st_size,flush=True)
                pairs=random.Random(1313)
                duo=[("reference",ref),("compact",app)]
                for trial in range(-1,32):
                    pairs.shuffle(duo)
                    for position,(label,exe) in enumerate(duo,1):
                        ns=validate([exe],answer)
                        if trial>0:print("paired",name,trial,position,label,ns,sep="\t")

if __name__ == "__main__":
    main()
