"""Drive the supplied GrappleCameraHandler through a simulated client and render loop."""
import argparse
import hashlib
import os
from pathlib import Path
import subprocess
import tempfile

from reference import HERE, OUTPUT, REFERENCE

STUBS = {
    "net.minecraft.world.entity.Entity": "",
    "net.minecraft.world.entity.player.Player": "",
    "net.minecraft.client.player.LocalPlayer": """
        public Vec3 position(){return new Vec3(10,50,-20);}
        public Vec3 delta;
        public Vec3 getDeltaMovement(){return delta;}
    """,
    "net.minecraft.client.DeltaTracker": "float getGameTimeDeltaPartialTick(boolean running);",
    "net.minecraft.client.Minecraft": """
        public LocalPlayer player=new LocalPlayer();
        public float alpha;
        public boolean isPaused(){return false;}
        public DeltaTracker getTimer(){return running->alpha;}
        public static final Minecraft instance=new Minecraft();
        public static Minecraft getInstance(){return instance;}
    """,
    "net.minecraft.util.Mth": """
        public static double clamp(double v,double lo,double hi){return Math.min(hi,Math.max(lo,v));}
        public static double lerp(double a,double x,double y){return x+a*(y-x);}
        public static float lerp(float a,float x,float y){return x+a*(y-x);}
    """,
    "net.neoforged.neoforge.client.event.ClientTickEvent": "public static class Post {}",
    "net.neoforged.neoforge.client.event.ComputeFovModifierEvent": """
        float value=1.13f;
        public float getNewFovModifier(){return value;}
        public void setNewFovModifier(float v){value=v;}
    """,
    "net.neoforged.neoforge.client.event.ViewportEvent": """
        public static class ComputeCameraAngles {
            float roll=3.5f;
            public float getRoll(){return roll;}
            public void setRoll(float value){roll=value;}
            public double getPartialTick(){return Minecraft.getInstance().alpha;}
        }
    """,
    "net.neoforged.neoforge.common.ModConfigSpec": """
        public static class DoubleValue {
            public double value=.6;
            public Object get(){return value;}
        }
    """,
    "com.alrex.parcool.config.ParCoolConfig": """
        public static class Client {
            public record GrapplingHookView(DoubleValue fovIntensity,DoubleValue cameraRollIntensity) {}
            public GrapplingHookView grapplingHook=new GrapplingHookView(new DoubleValue(),new DoubleValue());
        }
        private final Client view=new Client();
        public Client client(){return view;}
    """,
    "com.alrex.parcool.ParCool": """
        private static final ParCoolConfig config=new ParCoolConfig();
        public static ParCoolConfig getConfig(){return config;}
    """,
    "com.alrex.parcool.util.EntityUtil": """
        public static Vec3 look;
        public static Vec3 getHorizontalLookAngle(Entity p){return look;}
    """,
    "com.alrex.parcool.api.action.ActionEntry": "",
    "com.alrex.parcool.api.action.Action": "",
    "com.alrex.parcool.common.action.ParCoolActions": "public static final ActionEntry GRAPPLE=new ActionEntry();",
    "com.alrex.parcool.common.Parkourability": """
        public static final Grapple action=new Grapple();
        public static Parkourability get(Player p){return new Parkourability();}
        public Action get(ActionEntry e){return action;}
    """,
    "com.alrex.parcool.common.action.impl.Grapple": """
        public boolean attached,momentum;
        public Vec3 pivot;
        public boolean isAttached(){return attached;}
        public boolean isMomentumActive(){return momentum;}
        public Vec3 getPivot(){return pivot;}
    """,
}
TYPES = {"Player": "class Player extends Entity", "LocalPlayer": "class LocalPlayer extends Player",
         "Grapple": "class Grapple extends Action", "DeltaTracker": "interface DeltaTracker"}


def generate(jar, jdk):
    if hashlib.sha256(jar.read_bytes()).hexdigest() != REFERENCE:
        raise ValueError("Expected ParCool 4.0.2.0")
    imports = "".join(f"import {name};\n" for name in STUBS)
    imports += ("import net.minecraft.world.phys.Vec3;\n"
                "import net.neoforged.neoforge.common.ModConfigSpec.DoubleValue;\n")
    OUTPUT.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=OUTPUT.parent) as tmp:
        files = [HERE/"Vec3.java", HERE/"CameraReference.java"]
        for name, body in STUBS.items():
            package, _, cls = name.rpartition(".")
            path = Path(tmp)/(cls+".java")
            kind = TYPES.get(cls, "class "+cls)
            path.write_text(f"package {package};\n{imports}public {kind} {{\n{body}\n}}\n")
            files.append(path)
        subprocess.run([jdk/"javac","-proc:none","-classpath",jar,"-d",tmp,*files],check=True)
        rows = subprocess.check_output([jdk/"java","-cp",os.pathsep.join((tmp,str(jar))),"CameraReference"])
        if len(rows.splitlines()) != 3072:
            raise RuntimeError("Incomplete camera output")
        OUTPUT.with_name("camera.txt").write_bytes(rows)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("jar", type=Path)
    parser.add_argument("--bin", type=Path, default=Path("."))
    args = parser.parse_args()
    generate(args.jar.resolve(),args.bin)
