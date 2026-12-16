"""Fail if an ARM binary requires symbol versions the head unit does not provide.

Device: glibc 2.30, libstdc++ 6.0.28 (GLIBCXX_3.4.28 / CXXABI_1.3.12).
"""
import re
import subprocess
import sys

LIMITS = {"GLIBC": (2, 30), "GLIBCXX": (3, 4, 28), "CXXABI": (1, 3, 12), "GCC": (9, 0, 0)}


def main(path):
    out = subprocess.run(["arm-linux-gnueabihf-readelf", "-V", "--wide", path],
                         capture_output=True, text=True, check=True).stdout
    bad = set()
    for name, ver in re.findall(r"Name: (GLIBC|GLIBCXX|CXXABI|GCC)_([\d.]+)", out):
        v = tuple(int(x) for x in ver.split("."))
        if v > LIMITS[name]:
            bad.add(f"{name}_{ver}")
    if bad:
        print(f"ABI check FAILED for {path}: needs {', '.join(sorted(bad))}")
        sys.exit(1)
    print(f"ABI check OK: {path}")


if __name__ == "__main__":
    main(sys.argv[1])
