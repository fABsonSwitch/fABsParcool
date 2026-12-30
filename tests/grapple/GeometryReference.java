import com.alrex.parcool.common.grapple.GrappleTargeting;
import com.alrex.parcool.common.grapple.RopeState;
import net.minecraft.core.BlockPos;
import net.minecraft.world.entity.player.Player;
import net.minecraft.world.level.Level;
import net.minecraft.world.phys.Vec3;

class GeometryReference {
    public static void main(String[] args){
        Player p=new Player();
        Level scene=p.scene=new Level();
        for (int lane=0;lane<12;lane++){
            Vec3 anchor=new Vec3(-3.7,.2+lane*.18,.4);
            RopeState rope=new RopeState(anchor,7.5);
            for (int tick=0;tick<64;tick++){
                var row=new StringBuilder();
                scene.blocks.clear();
                if (tick<48) {
                    for (int y=-1;y<=lane%4;y++) scene.blocks.add(new BlockPos(0,y,0));
                    if(lane>=4) scene.blocks.add(new BlockPos(1,0,0));
                    if(lane>=8) scene.blocks.add(new BlockPos(2,0,1));
                }
                var body=new Vec3(3.9,.4+tick*.035,2.3*Math.sin(tick*.14));
                boolean first=tick%3==0;
                int max=lane==0?0:40;
                if (tick%4==0) rope.setFreeLength(Math.max(1.5,body.distanceTo(rope.pivot())-.08));
                rope.update(scene,p,body,max,true,first);
                Reference.out(row,lane,tick,anchor,body,scene.blocks.size());
                for(var b:scene.blocks) Reference.out(row,b.x(),b.y(),b.z());
                Reference.out(row,rope.length(),rope.wrappedLength(),rope.freeLength(),rope.pivot(),rope.contactCount());
                for(var bend:rope.bends()) Reference.out(row,bend);
                p.eye=anchor;
                p.look=tick%13==0?new Vec3(0,1,0):new Vec3(1,(tick%9-4)*.087,(tick%11-5)*.1).normalize();
                p.velocity=new Vec3(.025*lane,.1,-.3);
                var hit=GrappleTargeting.find(p,48.,14.,3,12,3.);
                Reference.out(row,p.look,p.velocity,hit==null?0:hit.assisted()?2:1);
                if(hit!=null) Reference.out(row,hit.point(),hit.blockPos().x(),hit.blockPos().y(),hit.blockPos().z());
                System.out.println(row);
            }
        }
    }
}
