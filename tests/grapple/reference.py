"""Generate the 4,096 numerical test rows from a local ParCool 4.0.2.0 jar."""
import argparse
import hashlib
import os
from pathlib import Path
import subprocess
import tempfile
from geometry import sources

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
                        HERE / "Vec3.java", HERE / "Reference.java", HERE / "GeometryReference.java",
                        *sources(temp)], check=True)
        for cls, count, file in (("Reference", 4096, OUTPUT),
                                 ("GeometryReference", 768, OUTPUT.with_name("contacts.txt"))):
            result = subprocess.run([java, "-cp", os.pathsep.join((temp, str(jar))), cls],
                                    stdout=subprocess.PIPE, check=True)
            rows = result.stdout.splitlines()
            if len(rows) != count or (file == OUTPUT and any(len(row.split()) != 35 for row in rows)):
                raise ValueError(f"Unexpected reference output from {cls}")
            (Path(temp) / file.name).write_bytes(result.stdout)
            print(f"{len(rows)} reference rows for {file.name}")
        for file in (OUTPUT, OUTPUT.with_name("contacts.txt")):
            (Path(temp) / file.name).replace(file)


if __name__ == "__main__":
    main()
