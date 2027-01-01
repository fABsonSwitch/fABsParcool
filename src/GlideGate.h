#pragma once

namespace parcool {

// Java refuses to open a glider while Grapple, Hang On, Hang Down, Slide Down,
// Ride Zipline or Horizontal Wall Run was active at the end of the last tick.
// It never closes a glider that was already open.
// The integrated host can handle the same jump a little later, after the client
// action has ended, so remember a refusal for a few host ticks.
struct GlideGate {
    static constexpr int hostTicks = 3;

    bool blocked{};
    bool clientOpen{}, hostOpen{};
    int  refused{};

    // Each returns true when this side must close the glider again.
    constexpr bool client(bool gliding) noexcept {
        bool const close = gliding && !clientOpen && blocked;
        clientOpen       = gliding && !close;
        if (close) refused = hostTicks;
        else if (clientOpen) refused = 0;
        return close;
    }
    constexpr bool host(bool gliding) noexcept {
        bool const close = gliding && !hostOpen && !clientOpen && (blocked || refused > 0);
        hostOpen         = gliding && !close;
        if (refused > 0) --refused;
        return close;
    }
};

} // namespace parcool
