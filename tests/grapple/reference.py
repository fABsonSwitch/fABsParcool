"""Generate the 4,096 numerical test rows from a local ParCool 4.0.2.0 jar."""
import argparse
import hashlib
import os
from pathlib import Path
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
OUTPUT = HERE.parents[1] / "build/motion/grapple.txt"
REFERENCE = "82363025dff28359d740c19457b37ce80fd142a1ebc75df96cd85e2dc12c05ef"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("jar", type=Path)
    parser.add_argument("--bin", type=Path, help="JDK bin directory if missing from PATH")
    args = parser.parse_args()
    jar = args.jar.resolve()
    if hashlib.sha256(jar.read_bytes()).hexdigest() != REFERENCE:
        parser.error("Expected the verified ParCool 1.21.1 4.0.2.0 JAR")
    java = args.bin / "java" if args.bin else "java"
    javac = args.bin / "javac" if args.bin else "javac"
    OUTPUT.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=OUTPUT.parent) as temp:
        subprocess.run([javac, "-proc:none", "-classpath", jar, "-d", temp,
                        HERE / "Vec3.java", HERE / "Reference.java"], check=True)
        result = subprocess.run([java, "-cp", os.pathsep.join((temp, str(jar))), "Reference"],
                                stdout=subprocess.PIPE, check=True)
        rows = result.stdout.splitlines()
        if len(rows) != 4096 or any(len(row.split()) != 35 for row in rows):
            raise ValueError("Unexpected reference output")
        staged = Path(temp) / "grapple.txt"
        staged.write_bytes(result.stdout)
        staged.replace(OUTPUT)
    print(f"{len(rows)} reference rows in {OUTPUT}")


if __name__ == "__main__":
    main()
