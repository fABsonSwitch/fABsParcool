package net.minecraft.world.phys;

// The arithmetic needed by GrapplePhysics, without a Minecraft game runtime.
public final class Vec3 {
    public final double x, y, z;
    public double x() {return x;}
    public double y() {return y;}
    public double z() {return z;}
    public Vec3(double x, double y, double z) { this.x=x; this.y=y; this.z=z; }
    public Vec3 add(double a,double b,double c) { return new Vec3(x+a,y+b,z+c); }
    public Vec3 add(Vec3 v) { return add(v.x,v.y,v.z); }
    public Vec3 subtract(double a,double b,double c) {return add(-a,-b,-c);}
    public Vec3 subtract(Vec3 v) { return new Vec3(x-v.x,y-v.y,z-v.z); }
    public Vec3 scale(double s) { return new Vec3(x*s,y*s,z*s); }
    public double dot(Vec3 v) { return x*v.x+y*v.y+z*v.z; }
    public double lengthSqr() { return dot(this); }
    public double length() { return Math.sqrt(lengthSqr()); }
    public double distanceToSqr(Vec3 p) { return subtract(p).lengthSqr(); }
    public double distanceTo(Vec3 p) { return Math.sqrt(distanceToSqr(p)); }
    public Vec3 normalize() {
        double n=length();
        return n<1.e-4 ? new Vec3(0,0,0) : new Vec3(x/n,y/n,z/n);
    }
    public Vec3 cross(Vec3 p) { return new Vec3(y*p.z-z*p.y,z*p.x-x*p.z,x*p.y-y*p.x); }
}
