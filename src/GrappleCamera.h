#pragma once
#include "GrapplePhysics.h"

namespace parcool::grapple {
// GrappleCameraHandler 4.0.2.0 smooths the unscaled values once per
// client tick. Partial ticks only sample the last two results.
struct CameraMotion {
    float oldSpeed{},speed{},oldBank{},bank{};

    bool visible() const noexcept {
        return oldSpeed>1.e-4 || speed>1.e-4 || std::abs(oldBank)>1.e-4 || std::abs(bank)>1.e-4;
    }
    void advance(bool attached,bool momentum,Point delta,Point toward,Point look) noexcept {
        double intensity=attached || momentum ? std::hypot(delta[0],delta[2])/1.6 : 0.;
        float gain=std::isfinite(intensity) ? float(std::clamp(intensity,0.,1.)) : 0.f;
        float lean=0.f;
        if(attached && gain>0) {
            double horizontal=std::hypot(toward[0],toward[2]);
            if(horizontal>=1.e-4) {
                double side=(-toward[0]*look[2]+toward[2]*look[0])/horizontal;
                if(std::isfinite(side))lean=float(side*8.*gain);
            }
        }
        oldSpeed=speed;
        oldBank=bank;
        speed=float(oldSpeed+.18*(double(gain)-oldSpeed));
        bank=float(oldBank+.18*(double(lean)-oldBank));
        if(!visible() && !attached && !momentum)*this={};
    }
    float fovScale(float t,float strength) const noexcept {
        float amount=oldSpeed+t*(speed-oldSpeed);
        return strength>0 && amount>1.e-4 ? 1.f+.18f*amount*strength : 1.f;
    }
    float rollDegrees(float t,float strength) const noexcept {
        float amount=oldBank+t*(bank-oldBank);
        return strength>0 && std::abs(amount)>1.e-4 ? amount*strength : 0.f;
    }
};
} // namespace parcool::grapple
