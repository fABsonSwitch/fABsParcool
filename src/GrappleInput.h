#pragma once

#include <bitset>
#include <mutex>
#include <string_view>

namespace parcool::hook {
struct Bindings {
    int attack{}, use{};

    void map(std::string_view name, int code) noexcept {
        if (name.starts_with("key.")) name.remove_prefix(4);
        if (name=="attack") attack=code;
        if (name=="use") use=code;
    }
};

struct Sample {
    bool attackPressed{}, use{};
};

// Input events and movement ticks can arrive on different threads. Switch
// bindings and discard stale presses in the same operation as sampling.
class Controls {
    std::mutex mutex;
    Bindings current;
    bool attacking{}, pressed{}, reeling{};
    std::bitset<384> held; // Mouse buttons are negative, virtual keys positive.

    bool down(int code) const noexcept {
        return code && code>=-128 && code<256 && held[std::size_t(code+128)];
    }

public:
    bool key(int code, bool down) noexcept {
        if (!code) return false;
        std::lock_guard lock(mutex);
        if (code>=-128 && code<256) held[std::size_t(code+128)]=down;
        if (code==current.attack) {
            if (down && !attacking) pressed=true;
            attacking=down;
            return true;
        }
        if (code!=current.use) return false;
        reeling=down;
        return true;
    }

    Sample sample(Bindings next) noexcept {
        std::lock_guard lock(mutex);
        if (next.attack==next.use) next={};
        // A key held before the hook was selected still counts as held, but
        // not as a new press. Rebinding keys starts from nothing.
        if (next.attack!=current.attack) {
            pressed=false;
            attacking=!current.attack && down(next.attack);
        }
        if (next.use!=current.use) reeling=!current.use && down(next.use);
        current=next;
        Sample result{pressed,reeling};
        pressed=false;
        return result;
    }

    // Menus, disabling and leaving the world forget every key.
    void clear() noexcept {
        std::lock_guard lock(mutex);
        current={};
        held.reset();
        attacking=pressed=reeling=false;
    }
};
} // namespace parcool::hook
