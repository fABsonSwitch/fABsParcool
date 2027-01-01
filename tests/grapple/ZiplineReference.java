import com.alrex.parcool.common.zipline.ZiplineType;
import net.minecraft.core.BlockPos;
import net.minecraft.world.level.Level;
import net.minecraft.world.phys.Vec3;
import java.util.Random;

public class ZiplineReference {
    public static void main(String[] args) {
        var random=new Random(4020);
        for(var type: ZiplineType.values()) for(int i=0;i<1024;i++) {
            Vec3 a=new Vec3(-20,65,11);
            double dy=switch (i%6) {
                case 0 -> 0;
                case 1 -> .004;
                default -> random.nextDouble()*190-95;
            };
            Vec3 b=a.add(1+random.nextInt(140),dy,random.nextInt(221)-110);
            var cable=type.getZipline(a,b);
            float t=random.nextFloat()*1.2f-.1f, speed=random.nextFloat()*6-3;
            var mid=cable.getMidPoint(t);
            var p=mid.add(random.nextDouble()-.5,random.nextDouble()*2-1,random.nextDouble()-.5);
            double vy=random.nextDouble()*4-2;
            double weight=Math.max(.4,.7/(.7+Math.abs(vy)));
            var world=new Level();
            world.blocks.add(new BlockPos((int)Math.floor(p.x),(int)Math.floor(p.y),(int)Math.floor(p.z)));
            System.out.println(type.ordinal()+" "+b.x+" "+b.y+" "+b.z+" "+t+" "+speed+" "+p.x+" "+p.y+" "+p.z
                +" "+vy+" "+mid.x+" "+mid.y+" "+mid.z+" "+cable.getLength()+" "+cable.getSlope(t)
                +" "+cable.getParameter(p)+" "+cable.getMovedPositionByParameterApproximately(t,speed)
                +" "+cable.getSquaredDistanceApproximately(p,weight)
                +" "+(cable.isPossiblyHangAble(p) && cable.getSquaredDistanceApproximately(p,weight)<.36 ? 1:0)
                +" "+(cable.conflictsWithSomething(world)?1:0));
        }
    }
}
