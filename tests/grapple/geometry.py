"""Isolated full-block collision fixtures for the Java rope and aim tests."""
from pathlib import Path

# Minimal level surface consumed by GrappleTargeting and RopeState. The JAR
# supplies both algorithms. Only the synthetic scene is implemented here.
SOURCES = {
    "core.BlockPos": "record BlockPos(int x,int y,int z) {}",
    "core.Direction": """record Direction(int x,int y,int z) {
        public int getStepX(){return x;}
        public int getStepY(){return y;}
        public int getStepZ(){return z;}
    }""",
    "world.entity.Entity": "class Entity {}",
    "world.entity.player.Player": """class Player extends Entity {
        public Level scene;
        public Vec3 eye,look,velocity;
        public Level level(){return scene;}
        public Vec3 getEyePosition(){return eye;}
        public Vec3 getLookAngle(){return look;}
        public Vec3 getDeltaMovement(){return velocity;}
    }""",
    "world.level.BlockGetter": "interface BlockGetter {}",
    "world.level.ClipContext": """record ClipContext(Vec3 a, Vec3 b, Block block, Fluid fluid, Entity entity) {
        public enum Block { COLLIDER }
        public enum Fluid { NONE }
    }""",
    "world.phys.HitResult": """class HitResult {
        public enum Type { MISS, BLOCK }
        public Type type=Type.MISS;
        public Vec3 point;
        public Type getType(){return type;}
        public Vec3 getLocation(){return point;}
    }""",
    "world.phys.BlockHitResult": """class BlockHitResult extends HitResult {
        public BlockPos pos;
        public Direction normal;
        public BlockPos getBlockPos(){return pos;}
        public Direction getDirection(){return normal;}
    }""",
    "world.phys.AABB": """class AABB {
        public double minX,minY,minZ,maxX,maxY,maxZ;
        public AABB(double x,double y,double z,double a,double b,double c) {
            this(new Vec3(Math.min(x,a),Math.min(y,b),Math.min(z,c)),
                 new Vec3(Math.max(x,a),Math.max(y,b),Math.max(z,c)));
        }
        public boolean contains(Vec3 v) {
            return v.x>=minX && v.x<maxX && v.y>=minY && v.y<maxY && v.z>=minZ && v.z<maxZ;
        }
        public AABB(Vec3 a,Vec3 b) {
            minX=a.x;minY=a.y;minZ=a.z;maxX=b.x;maxY=b.y;maxZ=b.z;
        }
        public AABB inflate(double r) {
            return new AABB(new Vec3(minX-r,minY-r,minZ-r),new Vec3(maxX+r,maxY+r,maxZ+r));
        }
        public AABB move(BlockPos p) {
            return new AABB(new Vec3(minX+p.x(),minY+p.y(),minZ+p.z()),
                            new Vec3(maxX+p.x(),maxY+p.y(),maxZ+p.z()));
        }
    }""",
    "world.phys.shapes.VoxelShape": """class VoxelShape {
        public boolean isEmpty(){return false;}
        public AABB bounds(){return new AABB(new Vec3(0,0,0),new Vec3(1,1,1));}
    }""",
    "world.level.block.state.BlockState": """class BlockState {
        public VoxelShape getCollisionShape(BlockGetter level,BlockPos p){return new VoxelShape();}
    }""",
    "world.level.Level": """class Level implements BlockGetter {
        public java.util.List<BlockPos> blocks=new java.util.ArrayList<>();
        public BlockState getBlockState(BlockPos pos) {return new BlockState();}
        public boolean noCollision(AABB b) {
            for (BlockPos p:blocks) {
                if (p.x()<b.maxX && p.x()+1>b.minX && p.y()<b.maxY && p.y()+1>b.minY &&
                    p.z()<b.maxZ && p.z()+1>b.minZ) return false;
            }
            return true;
        }
        public BlockHitResult clip(ClipContext ctx) {
            if(ctx.block()!=ClipContext.Block.COLLIDER || ctx.fluid()!=ClipContext.Fluid.NONE)
                throw new AssertionError("Unexpected ray flags");
            BlockHitResult result=new BlockHitResult();
            Vec3 start=ctx.a(), delta=ctx.b().subtract(start);
            double[] a={start.x,start.y,start.z}, d={delta.x,delta.y,delta.z};
            double nearest=2.;
            outer: for (BlockPos pos:blocks) {
                int[] lo={pos.x(),pos.y(),pos.z()};
                double near=0., far=1.;
                int face=-1;
                for(int i=0;i<3;i++) {
                    if (Math.abs(d[i])<1.e-12) {
                        if (a[i]<=lo[i] || a[i]>=lo[i]+1) continue outer;
                        continue;
                    }
                    double v=(lo[i]-a[i])/d[i],w=(lo[i]+1-a[i])/d[i];
                    if (Math.min(v,w)>near) {near=Math.min(v,w);face=i;}
                    far=Math.min(far,Math.max(v,w));
                    if(near>far) continue outer;
                }
                if(near>=nearest) continue;
                nearest=near;
                int[] dir=new int[3];
                if(face>=0) dir[face]=d[face]>0?-1:1;
                result.type=HitResult.Type.BLOCK;
                result.normal=new Direction(dir[0],dir[1],dir[2]);
                result.pos=pos;
                result.point=start.add(delta.scale(near));
            }
            return result;
        }
    }"""
}


def sources(folder):
    imports = "".join("import net.minecraft." + name + ";\n" for name in SOURCES)
    imports += "import net.minecraft.world.phys.Vec3;\n"
    for name, source in SOURCES.items():
        package, cls = name.rsplit(".", 1)
        file = Path(folder, cls + ".java")
        file.write_text(f"package net.minecraft.{package};\n{imports}public {source}\n", encoding="ascii")
        yield file
