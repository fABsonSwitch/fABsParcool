"""Compare ParCool cable shapes on seeded positions and block contacts."""
import argparse
import hashlib
import os
from pathlib import Path
import subprocess
import tempfile

from reference import HERE, OUTPUT, REFERENCE
from geometry import sources

STUB = """package net.minecraft.util;
public class Mth {
    public static double fastInvSqrt(double d) {
        double a=Double.longBitsToDouble(6910469410427058090L-(Double.doubleToRawLongBits(d)>>1));
        return a*(1.5-.5*d*a*a);
    }
    public static float invSqrt(float f) {return 1.f/(float)Math.sqrt(f);}
}
"""

def main():
    args = argparse.ArgumentParser(description=__doc__)
    args.add_argument("jar", type=Path)
    args.add_argument("--bin", type=Path, default=Path())
    config = args.parse_args()
    jar = config.jar.resolve()
    if hashlib.sha256(jar.read_bytes()).hexdigest() != REFERENCE:
        args.error("Expected ParCool 1.21.1 4.0.2.0")
    OUTPUT.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=OUTPUT.parent) as temp:
        mth = Path(temp, "Mth.java")
        mth.write_text(STUB, encoding="ascii")
        # ZiplineType also exposes UI labels. Only its shape factory is exercised.
        chat = [Path(temp, name+".java") for name in ("Component","MutableComponent")]
        chat[0].write_text("package net.minecraft.network.chat; public interface Component {}")
        chat[1].write_text("package net.minecraft.network.chat; public class MutableComponent implements Component {}")
        subprocess.run([config.bin / "javac", "-proc:none", "-classpath", jar, "-d", temp, mth,
                        HERE / "Vec3.java", HERE / "ZiplineReference.java", *chat, *sources(temp)], check=True)
        data = subprocess.check_output([config.bin / "java", "-cp", temp+os.pathsep+str(jar), "ZiplineReference"])
        if len(data.splitlines()) != 4096:
            raise ValueError("Expected 4096 cable samples")
        OUTPUT.with_name("zipline.txt").write_bytes(data)

if __name__ == "__main__":
    main()
