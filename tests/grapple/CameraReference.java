import com.alrex.parcool.ParCool;
import com.alrex.parcool.client.GrappleCameraHandler;
import com.alrex.parcool.common.Parkourability;
import com.alrex.parcool.util.EntityUtil;
import net.minecraft.client.Minecraft;
import net.minecraft.world.phys.Vec3;
import net.neoforged.neoforge.client.event.ComputeFovModifierEvent;
import net.neoforged.neoforge.client.event.ViewportEvent;

public class CameraReference {
    public static void main(String[] args) {
        var mc=Minecraft.getInstance();
        var hook=Parkourability.action;
        var view=ParCool.getConfig().client().grapplingHook;
        for(int t=0;t<1024;t++){
            int phase=t%128;
            hook.attached=phase<46;
            hook.momentum=phase>=46 && phase<62;
            var v=new Vec3(Math.sin(.23*t)*2, 1, Math.cos(.5*t)*.75);
            var offset=t%13==0 ? new Vec3(0,10,0) : new Vec3(5*Math.sin(.3*t),7,8*Math.cos(.41*t));
            var look=new Vec3(-Math.sin(.07*t),0,Math.cos(.07*t));
            mc.player.delta=v;
            hook.pivot=mc.player.position().add(offset);
            EntityUtil.look=look;
            GrappleCameraHandler.onClientTick(null);
            for(float a:new float[]{0,.35f,1}){
                mc.alpha=a;
                double f=t%11==0?0:.6, r=t%9==0?0:1;
                view.fovIntensity().value=f;
                view.cameraRollIntensity().value=r;
                var zoom=new ComputeFovModifierEvent();
                var bank=new ViewportEvent.ComputeCameraAngles();
                GrappleCameraHandler.onComputeFov(zoom);
                GrappleCameraHandler.onComputeCameraAngles(bank);
                System.out.println(phase+" "+v.x+" "+v.z+" "+offset.x+" "+offset.z+" "+look.x+" "+look.z+
                    " "+a+" "+f+" "+r+" "+zoom.getNewFovModifier()+" "+bank.getRoll());
            }
        }
    }
}
