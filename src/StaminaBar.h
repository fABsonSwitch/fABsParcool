#pragma once

#include "../build/art/StaminaSprites.h"

#include <algorithm>
#include <cstdint>
#include <span>

namespace parcool {

// ParCool 4.0.2.0 Light HUD in GUI pixels. Advance once per simulation tick.
// Draw order is right to left, so adjacent nine-pixel icons overlap by one.
struct StaminaBar {
    void indicator(float request) noexcept {
        show=request>=0;
        previousStatus=status;
        status=(status+std::clamp(request,0.f,1.f))*.5f;
    }
    bool showingStatus() const noexcept {return show;}
    void tick(int value, int maximum, bool infinite, bool exhausted, bool inexhaustible = false) noexcept {
        old = current;
        current = {value, maximum, exhausted, infinite, old.value < old.maximum && value >= maximum};
        effect = inexhaustible;
        if (current == old) {
            if (unchanged < 41) ++unchanged;
        } else {
            unchanged = 0;
        }
        bool const moving = old.value != value;
        changeTicks = moving == changing ? (changeTicks + 1) & 31 : 0;
        changing = moving;

        // The Java HUD rolls this once per tick. Keep cosmetic randomness
        // independent of gameplay and stable across repeated frame draws.
        random ^= random << 13;
        random ^= random >> 17;
        random ^= random << 5;
        vibration = random % 5 == 0 ? ((random & 1) ? 1 : -1) : 0;
    }

    [[nodiscard]] bool visible(bool showAlways, bool hideAutomatically, bool showStatus) const noexcept {
        return showAlways || showStatus || (!current.infinite && (!hideAutomatically || unchanged <= 40));
    }

    // Top-left origin of the 81 x 9 row. Individual icons may bounce one
    // pixel outside it. Alpha is the interpolation fraction, not opacity.
    template <class Paint>
    void draw(int x, int y, float alpha, Paint paint) const {
        double const part = alpha > 0 ? (std::min)(alpha, 1.f) : 0.f;
        double const value = old.value + part * (static_cast<double>(current.value) - old.value);
        float const ratio = current.maximum > 0 ? static_cast<float>(value / current.maximum) : 0.f;
        float const fill = std::clamp(ratio, 0.f, 1.f) * 10.f;
        for (int i = 0; i < 10; ++i) {
            float const start = static_cast<float>(i);
            // Java uses strict comparisons. At exactly zero the first icon
            // shows a half. At exactly one the second icon shows a half.
            int const level = fill < start ? 0 : fill < start + .5f ? 1 : 2;
            int dy = 0;
            if (current.justFilled || (current.value > old.value && changeTicks == i)) dy = -1;
            else if (current.value < old.value && start < fill && fill < start + 1.f) dy = vibration;
            for (auto const& r : sprite(level))
                paint(x + 72 - 8 * i + r.x, y + dy + r.y, r.w, r.argb);
            if(show){
                float const fraction=(previousStatus+float(part)*(status-previousStatus))*10.f-start;
                if(fraction<=0)continue;
                auto edge=int(9.f*(1.f-std::min(fraction,1.f)));
                for(auto const& r:art::stamina_bright_overlay){
                    auto left=std::max(int(r.x),edge);
                    int width=r.x+r.w-left;
                    if(width>0)paint(x+72-8*i+left,y+dy+r.y,width,r.argb);
                }
            }
        }
    }

private:
    struct Context {
        int  value{1}, maximum{1};
        bool exhausted{}, infinite{}, justFilled{};
        bool operator==(Context const&) const = default;
    };
    Context old{}, current{};
    bool show{};
    float previousStatus{},status{};
    bool effect{}, changing{};
    int unchanged{}, changeTicks{}, vibration{};
    std::uint32_t random{0x972AC145u};

    [[nodiscard]] std::span<art::Run const> sprite(int level) const noexcept {
        using Image = std::span<art::Run const>;
        static constexpr Image normal[]{art::stamina_empty, art::stamina_half, art::stamina_full};
        static constexpr Image tired[]{art::stamina_exhausted_empty, art::stamina_exhausted_half,
                                       art::stamina_exhausted_full};
        static constexpr Image buff[]{art::stamina_inexhaustible_empty, art::stamina_inexhaustible_half,
                                      art::stamina_inexhaustible_full};
        if (current.justFilled) return art::stamina_flush;
        if (effect) return buff[level];
        return current.exhausted ? tired[level] : normal[level];
    }
};

} // namespace parcool
