#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <span>

namespace parcool::pose {

// ParCool's animation space, before a renderer converts to its own skeleton.
// Body is a root transform about (0, .9, 0). The other entries are part-local.
enum Bone : unsigned { Body, Head, RightArm, LeftArm, RightLeg, LeftLeg, Count };
enum class Action { None, FastRun, FastSwim };
struct Vec { float x{}, y{}, z{}; };
struct Quat { float w{1}, x{}, y{}, z{}; };
struct Part { Vec translation{}; Quat rotation{}; };
using Keys = std::array<Part, Count>;
// Source timelines use half-unit cubic caches. Preserve raw quaternion channels
// until after interpolation. Frame 24 is needed at the end of the loop.
using Clip = std::array<Keys, 25>;
struct Clips { Clip const& run; Clip const& swim; Clip const& legs; };

inline float unit(float t) noexcept { return t > 0.f ? (std::min)(t, 1.f) : 0.f; }
inline float ease(float t) noexcept {
    t = unit(t);
    float const end = 2.f - 2.f * t;
    return t < .5f ? 2.f * t * t : 1.f - end * end * .5f;
}
inline float radians(float degrees) noexcept {
    float a = std::fmod(degrees, 360.f);
    if (a >= 180.f) a -= 360.f;
    if (a < -180.f) a += 360.f;
    return a * (std::numbers::pi_v<float> / 180.f);
}
inline Quat normalize(Quat q) noexcept {
    float const n = std::sqrt(q.w*q.w + q.x*q.x + q.y*q.y + q.z*q.z);
    if (!(n > 1.e-7f)) return {};
    return {q.w/n, q.x/n, q.y/n, q.z/n};
}
inline Quat multiply(Quat a, Quat b) noexcept {
    return {a.w*b.w-a.x*b.x-a.y*b.y-a.z*b.z, a.w*b.x+a.x*b.w+a.y*b.z-a.z*b.y,
            a.w*b.y-a.x*b.z+a.y*b.w+a.z*b.x, a.w*b.z+a.x*b.y-a.y*b.x+a.z*b.w};
}
inline Quat pitch(float angle) noexcept {
    return {std::cos(angle*.5f), std::sin(angle*.5f), 0, 0};
}
inline Quat fromIdentity(Quat q, float weight) noexcept {
    q = normalize(q);
    if (q.w < 0) q = {-q.w, -q.x, -q.y, -q.z};
    float const angle = std::acos(unit(q.w));
    if (angle < 1.e-5f) return {};
    float const scale = std::sin(weight * angle) / std::sin(angle);
    return {std::cos(weight * angle), q.x * scale, q.y * scale, q.z * scale};
}
inline Part channel(std::span<Keys const> clip, Bone bone, float at) noexcept {
    if (clip.size()<2 || !std::isfinite(at)) return {};
    auto const end = static_cast<unsigned>(clip.size()-1);
    float const index = std::clamp(at * 2.f, 0.f, float(end));
    auto const i = (std::min)(end-1, static_cast<unsigned>(index));
    auto const& a = clip[i][bone];
    auto const& b = clip[i+1][bone];
    auto mix = [t = index - static_cast<float>(i)](float v, float w) { return v + t * (w - v); };
    return {{mix(a.translation.x,b.translation.x), mix(a.translation.y,b.translation.y),
             mix(a.translation.z,b.translation.z)},
            {mix(a.rotation.w,b.rotation.w), mix(a.rotation.x,b.rotation.x),
             mix(a.rotation.y,b.rotation.y), mix(a.rotation.z,b.rotation.z)}};
}

struct Phase {
    float previous{}, current{};
    static float wrap(float value, float period) noexcept {
        return value - period * std::floor(value / period);
    }
    void advance(float delta, float period) noexcept {
        previous = wrap(current, period);
        current = previous + delta;
    }
    float at(float partial, float period) const noexcept {
        return wrap(previous + unit(partial) * (current - previous), period);
    }
};

// AnimationProgresses.velocity_h caps the distance travelled at the
// horizontal speed limit, including after a position correction.
inline float horizontalLimit(float movementSpeed) noexcept {
    constexpr float friction = .6f;
    return (std::max)(0.f, movementSpeed) * (.216f / (friction * friction * friction))
         / (1.f - .91f * friction);
}
inline float horizontalProgress(Vec delta, float movementSpeed) noexcept {
    if (!std::isfinite(delta.x) || !std::isfinite(delta.z) || !std::isfinite(movementSpeed)) return 0;
    float const top = horizontalLimit(movementSpeed);
    double const x = delta.x, z = delta.z;
    return static_cast<float>((std::min)(std::sqrt(x*x+z*z), double(top)));
}

// One independent clock per action and actor. Start on an accepted action
// edge. During the ten-tick release the group's component clocks still advance.
struct Clock {
    Action action{};
    int ticks{}, release{-1};
    Phase primary{}, kicks{};

    void start(Action next) noexcept { *this = {}; action = next; }
    void advance(bool doing, Vec delta, float movementSpeed) noexcept {
        if (action == Action::None) return;
        if (!std::isfinite(delta.x) || !std::isfinite(delta.y) || !std::isfinite(delta.z)
            || !std::isfinite(movementSpeed)) {
            *this = {};
            return;
        }
        if (!doing && release < 0) release = 0;
        if (release >= 0 && ++release >= 10) { *this = {}; return; }
        if (ticks < 10) ++ticks;
        double const x = delta.x, y = delta.y, z = delta.z;
        if (action == Action::FastRun) {
            float const distance = horizontalProgress(delta,movementSpeed);
            primary.advance(distance * 4.f, 12.f);
        } else {
            float const distance = static_cast<float>(std::sqrt(x*x+y*y+z*z));
            primary.advance(distance * 2.f, 11.7f);
            kicks.advance(distance * 6.1f, 12.f);
        }
    }
    float weight(float partial, bool firstPerson) const noexcept {
        if (action == Action::None) return 0;
        float const t = unit(partial);
        float const fade = release >= 0 ? 1.f - (float(release) + t) / 10.f
                                        : (float(ticks) + t) / (action == Action::FastRun ? 10.f : 6.f);
        float const result = ease(fade) * (firstPerson && action == Action::FastRun ? .1f : 1.f);
        return result >= .99f ? 1.f : result;
    }
};

struct View {
    float partial{}, bodyYaw{}, headYaw{}, pitchDegrees{}, swimAmount{};
    bool swimmable{}, firstPerson{}, passenger{}, fallFlying{};
    bool animationEnabled{true}, fpvEnabled{true};
};
struct Sample {
    Keys parts{};
    float blend{};
    bool applyBody{};
};

// The adapter supplies interpolated body and head yaw and FPV owner status.
// No camera rotation or item transform is authored by these two action sets.
inline Sample sample(Clips clips, Clock const& clock, View view) noexcept {
    if (clock.action == Action::None || view.fallFlying || view.passenger || !view.animationEnabled
        || (view.firstPerson && !view.fpvEnabled)) return {};
    bool const run = clock.action == Action::FastRun;
    Sample result{};
    result.blend = clock.weight(view.partial, view.firstPerson);
    result.applyBody = !view.firstPerson;
    float const main = clock.primary.at(view.partial, run ? 12.f : 11.7f);
    float const feet = clock.kicks.at(view.partial, 12.f);
    for (unsigned i = 0; i < Count; ++i) {
        bool const legs = !run && i >= RightLeg;
        auto& part = result.parts[i];
        part = channel(run ? clips.run : legs ? clips.legs : clips.swim,
                       static_cast<Bone>(i), legs ? feet : main);
        part.rotation = normalize(part.rotation);
    }
    if (run) {
        float const yaw = .5f * radians(view.bodyYaw - view.headYaw);
        auto const correction = multiply({std::cos(yaw),0,std::sin(yaw),0}, pitch(radians(-view.pitchDegrees)));
        auto& head = result.parts[Head];
        head.rotation = multiply(head.rotation, fromIdentity(correction,
            ease((float(clock.ticks) + unit(view.partial)) / 10.f)));
    } else {
        // The source body already includes the horizontal swim rotation.
        float const a = view.swimmable ? radians(-view.pitchDegrees) * unit(view.swimAmount) : 0.f;
        auto& body = result.parts[Body];
        body.rotation = multiply(pitch(a), body.rotation);
        auto const offset = body.translation;
        body.translation.y = std::cos(a) * offset.y - std::sin(a) * offset.z - .6f;
        body.translation.z = std::sin(a) * offset.y + std::cos(a) * offset.z;
    }
    return result;
}

} // namespace parcool::pose
