"""qasm.py <hexaddr> [nbytes=160]: capstone disasm of ghidra/bin/q.bin (file offset = addr - 0x10000). Ground truth when the decomp hides registers."""
import sys, os
from capstone import Cs, CS_ARCH_X86, CS_MODE_32
a = int(sys.argv[1], 16); n = int(sys.argv[2]) if len(sys.argv) > 2 else 160
b = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'ghidra', 'bin', 'q.bin'), 'rb').read()[a - 0x10000:a - 0x10000 + n]
for i in Cs(CS_ARCH_X86, CS_MODE_32).disasm(b, a): print('%x  %s %s' % (i.address, i.mnemonic, i.op_str))
