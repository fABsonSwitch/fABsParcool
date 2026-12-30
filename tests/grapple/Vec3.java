package net.minecraft.world.phys;

// The arithmetic needed by GrapplePhysics, without a Minecraft game runtime.
public final class Vec3 {
    public final double x, y, z;
    public Vec3(double x, double y, double z) { this.x=x; this.y=y; this.z=z; }
    public Vec3 add(double a,double b,double c) { return new Vec3(x+a,y+b,z+c); }
    public Vec3 add(Vec3 v) { return add(v.x,v.y,v.z); }
    public Vec3 subtract(Vec3 v) { return new Vec3(x-v.x,y-v.y,z-v.z); }
    public Vec3 scale(double s) { return new Vec3(x*s,y*s,z*s); }
    public double dot(Vec3 v) { return x*v.x+y*v.y+z*v.z; }
    public double lengthSqr() { return dot(this); }
    public double length() { return Math.sqrt(lengthSqr()); }
}
