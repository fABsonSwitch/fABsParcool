import com.alrex.parcool.common.grapple.GrapplePhysics;
import net.minecraft.world.phys.Vec3;
import java.util.Random;

class Reference {
    static Random rng = new Random(20261230);
    static Vec3 random(double size) {
        return new Vec3(rng.nextGaussian()*size,rng.nextGaussian()*size,rng.nextGaussian()*size);
    }
    static void out(StringBuilder line, Object... args) {
        for(Object arg:args) {
            if(arg instanceof Vec3 v) line.append(v.x).append(" ").append(v.y).append(" ").append(v.z);
            else line.append(arg);
            line.append(' ');
        }
    }
    public static void main(String[] args){
        for(int i=0;i<4096;i++){
            Vec3 p=random(i%2==0?3:300000),v=random(i%19==0?0:1.7);
            Vec3 pivot=p.add(random(i%7==0?1e-8:i%17==0?0:5)),force=random(.12);
            double free=i%11==0?0:rng.nextDouble()*10,dt=1./(i%12+1);
            double drag=Math.pow(.997,dt), compliance=.0005+.02*Math.max(0,1.-(i%4)/3.);
            var s=GrapplePhysics.substep(p,v,pivot,free,force,drag,dt,compliance);
            var d=GrapplePhysics.ropeDirection(pivot,p);
            var row=new StringBuilder();
            out(row,p,v,pivot,free,force,drag,dt,compliance,s.position(),s.velocity(),s.tension(),
                GrapplePhysics.attachmentOf(p),d,GrapplePhysics.tangential(v,d),GrapplePhysics.clampSpeed(v,1.6));
            System.out.println(row);
        }
    }
}
