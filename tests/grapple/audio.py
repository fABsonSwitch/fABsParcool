"""Run the original swing sound handler with minimal game stand-ins."""
import argparse
import hashlib
import os
from pathlib import Path
import subprocess
import tempfile

from reference import HERE, OUTPUT, REFERENCE

SOURCES = {
    "net.minecraft.client.player.LocalPlayer": "class LocalPlayer {}",
    "net.minecraft.sounds.SoundEvent": "class SoundEvent {}",
    "net.minecraft.sounds.SoundEvents": "class SoundEvents {public static final SoundEvent ELYTRA_FLYING=new SoundEvent();}",
    "net.minecraft.util.Mth": """class Mth {
        public static double clamp(double x,double a,double b){return Math.max(a,Math.min(b,x));}
    }""",
    "com.alrex.parcool.api.action.ContinuableAction": "class ContinuableAction {}",
    "com.alrex.parcool.common.grapple.GrapplePhase": "enum GrapplePhase {FLYING,ATTACHED}",
    "com.alrex.parcool.common.action.impl.Grapple": """class Grapple extends ContinuableAction {
        public Vec3 velocity;
        public GrapplePhase phase;
        public Vec3 getVelocity(){return velocity;}
        public GrapplePhase getPhase(){return phase;}
    }""",
    "com.alrex.parcool.client.sound.ActionLoopSoundInstance": """class ActionLoopSoundInstance<T extends ContinuableAction> {
        protected T action;
        protected float volume,pitch;
        public ActionLoopSoundInstance(LocalPlayer p,T a,SoundEvent e){action=a;}
    }""",
    "com.alrex.parcool.client.sound.AudioReference": """class AudioReference {
        public static void main(String[] args){
            Grapple a=new Grapple();
            GrappleSwingSoundInstance s=new GrappleSwingSoundInstance(new LocalPlayer(),a);
            for(int i=-240;i<=240;i++){
                double x=i/100., y=i%9*.05, z=i%11*.03;
                a.velocity=new Vec3(x,y,z);
                a.phase=GrapplePhase.ATTACHED;
                s.tickInAlive();
                System.out.println(x+" "+y+" "+z+" "+s.volume+" "+s.pitch);
                a.phase=GrapplePhase.FLYING;
                s.tickInAlive();
                if(s.volume!=0)throw new AssertionError("Detached wind");
            }
        }
    }""",
}


def generate(jar, jdk):
    if hashlib.sha256(jar.read_bytes()).hexdigest() != REFERENCE:
        raise ValueError("Expected ParCool 4.0.2.0")
    OUTPUT.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=OUTPUT.parent) as tmp:
        files = [HERE/"Vec3.java"]
        imports = "".join(f"import {name};\n" for name in SOURCES)+"import net.minecraft.world.phys.Vec3;\n"
        for name, body in SOURCES.items():
            package, _, cls = name.rpartition(".")
            path = Path(tmp)/(cls+".java")
            path.write_text(f"package {package};\n{imports}public {body}\n")
            files.append(path)
        subprocess.run([jdk/"javac","-proc:none","-classpath",jar,"-d",tmp,*files],check=True)
        rows = subprocess.check_output([jdk/"java","-cp",os.pathsep.join((tmp,str(jar))),
                                        "com.alrex.parcool.client.sound.AudioReference"])
        if len(rows.splitlines()) != 481:
            raise RuntimeError("Incomplete sound output")
        OUTPUT.with_name("audio.txt").write_bytes(rows)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("jar", type=Path)
    parser.add_argument("--bin", type=Path, default=Path("."))
    args = parser.parse_args()
    generate(args.jar.resolve(),args.bin)
