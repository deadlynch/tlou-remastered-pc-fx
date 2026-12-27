"""Fails when a program holds instructions that Sandy Bridge lacks (AVX2, FMA, F16C, BMI, LZCNT, MOVBE, XOP...).

usage: isa_check.py <elf>...
tzcnt is only counted: compilers write it as "rep bsf", which older CPUs run as bsf (same result for
non-zero inputs, the only ones they use it for).
"""
import collections
import re
import subprocess
import sys

NEWER = re.compile(
    r"^(vfn?m(add|sub)\w*|vcvtph2ps|vcvtps2ph|andn|bextr|bls(r|i|msk)|bzhi|mulx|pdep|pext|rorx|sarx|shlx|shrx|lzcnt|movbe"
    r"|vpbroadcast\w+|vbroadcasti128|vinserti128|vextracti128|vperm2i128|vperm(d|q|ps|pd)|vpblendd|vps(ll|rl)v[dq]|vpsravd"
    r"|vpmaskmov\w+|v(p?gather)\w+|vpcom\w+|vprot\w+|vpcmov|vpperm|vpmacs\w+|vfrcz\w+|rdrand|rdseed|rdfsbase|wrfsbase|adcx|adox)$")
# libstdc++'s std::random_device: called only after CPUID says the CPU has rdrand/rdseed.
GUARDED = re.compile(r"__x86_rd(rand|seed|seed_rdrand)EPv")
YMM_INTEGER = re.compile(r"^v(p(?!ermilp|test)\w+|movntdqa|mpsadbw)$")   # 256-bit integer operations are AVX2


def main():
    failed = False
    for elf in sys.argv[1:]:
        found, tzcnt, total, function = collections.Counter(), 0, 0, "?"
        with subprocess.Popen(["objdump", "-d", "--no-show-raw-insn", "-M", "intel", elf], stdout=subprocess.PIPE, text=True) as p:
            for line in p.stdout:
                if line.endswith(">:\n"):
                    function = line.split("<", 1)[1][:-3]
                    continue
                parts = line.split("\t", 1)
                if len(parts) < 2 or not parts[1].strip():
                    continue
                name, _, operands = parts[1].strip().partition(" ")
                total += 1
                if name == "tzcnt":
                    tzcnt += 1
                elif NEWER.match(name) or ("zmm" in operands) or ("ymm" in operands and YMM_INTEGER.match(name)):
                    if not (name in ("rdrand", "rdseed") and GUARDED.search(function)):
                        found[(function, name)] += 1
        if p.returncode or not total:
            sys.exit(f"{elf}: could not be disassembled")
        print(f"{elf}: {total} instructions, {tzcnt} tzcnt, {sum(found.values())} newer than Sandy Bridge")
        for (function, name), count in found.most_common(40):
            print(f"  {count:5} {name:14} {function[:140]}")
        failed |= bool(found)
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
