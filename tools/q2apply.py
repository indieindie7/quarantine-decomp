"""q2apply.py <names file> : apply an ApplyNames file to Quarantine II RWCD.bin, then re-export funcinfo_RWCD.tsv and decomp_RWCD.c.
One Ghidra job at a time (project lock)."""
import os, sys, subprocess
H = os.path.expanduser("~"); BAT = os.path.join(H, "Documents", "Tools", "ghidra-headless.bat")
S = os.path.join(H, "Documents", "Tools", "decomp", "scripts"); G = os.path.join(H, "Documents", "Quarantine2Auto", "ghidra")
def run(args, log):
    p = subprocess.run([BAT, G, "Quarantine2", "-process", "RWCD.bin", "-noanalysis", "-scriptPath", S] + args,
                       capture_output=True, text=True, errors="replace", creationflags=0x08000000)
    open(os.path.join(G, "logs", log), "w").write(p.stdout + p.stderr)
    return [l for l in (p.stdout + p.stderr).splitlines() if "ApplyNames:" in l or "ERROR" in l or "Save succeeded" in l][-3:]
print(run(["-postScript", "ApplyNames.java", os.path.abspath(sys.argv[1])], "names_sig.log"), flush=True)
print(run(["-readOnly", "-postScript", "ExportFuncInfo.java", os.path.join(G, "funcinfo_RWCD.tsv")], "export_sig.log"), flush=True)
print(run(["-readOnly", "-postScript", "CsDumpAll.java", os.path.join(G, "decomp_RWCD.c")], "dump_sig.log"), flush=True)
