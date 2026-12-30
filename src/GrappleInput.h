#pragma once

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

public:
    bool key(int code, bool down) noexcept {
        if (!code) return false;
        std::lock_guard lock(mutex);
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
        if (next.attack!=current.attack) attacking=pressed=false;
        if (next.use!=current.use) reeling=false;
        current=next;
        Sample result{pressed,reeling};
        pressed=false;
        return result;
    }
};
} // namespace parcool::hook
