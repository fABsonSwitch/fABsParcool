#include "../src/GrappleInput.h"
#include <cassert>
#include <iostream>

int main() {
    using namespace parcool::hook;
    Controls controls;
    Bindings mouse;
    mouse.map("key.attack",-99);
    mouse.map("key.use",-98);
    assert(!controls.key(-99,true));
    assert(!controls.sample(mouse).attackPressed); // Held before, so not a new press.
    assert(controls.key(-99,false));
    assert(!controls.key(0,true) && !controls.key('Q',true));
    assert(controls.key(-99,true) && controls.key(-99,false));
    assert(controls.sample(mouse).attackPressed); // tap within one tick
    assert(!controls.sample(mouse).attackPressed);
    assert(controls.key(-99,true));
    assert(controls.sample(mouse).attackPressed);
    assert(controls.key(-99,true) && !controls.sample(mouse).attackPressed);
    assert(controls.key(-98,true));
    assert(controls.sample(mouse).use && controls.sample(mouse).use);
    assert(controls.key(-99,false) && controls.key(-99,true));
    auto swap=controls.sample({-98,-99});
    assert(!swap.attackPressed && !swap.use);
    assert(controls.key(-99,true) && controls.sample({-98,-99}).use);
    Bindings keyboard;
    keyboard.map("attack",'Q');
    keyboard.map("use",'E');
    keyboard.map("not_attack",'R');
    assert(!controls.sample(keyboard).use);
    assert(!controls.key(-98,true) && !controls.key(-99,true));
    assert(controls.key('Q',true) && controls.key('E',true));
    controls.clear(); // menu, disable
    auto clear=controls.sample({});
    assert(!clear.attackPressed && !clear.use);
    // Without the hook no key is taken from the game, only remembered.
    assert(!controls.key('E',true) && !controls.key('Q',true));
    auto select=controls.sample(keyboard);
    assert(!select.attackPressed && select.use);
    assert(controls.key('Q',true) && !controls.sample(keyboard).attackPressed); // Key repeat.
    controls.sample({});
    assert(!controls.key('E',false) && !controls.key('Q',false)); // Released without the hook.
    assert(!controls.sample(keyboard).use);
    controls.sample({});
    assert(!controls.key('E',true) && !controls.key('Q',true));
    controls.clear(); // Disabled while both are still held.
    auto resume=controls.sample(keyboard);
    assert(!resume.attackPressed && !resume.use);
    assert(controls.key('Q',true) && controls.key('E',true));
    auto active=controls.sample(keyboard);
    assert(active.attackPressed && active.use);
    controls.sample({'Q','Q'});
    assert(!controls.key('Q',true));
    std::cout<<"PASS grapple mouse, keyboard, short tap, key repeat, swaps, disable and reactivation\n";
}
