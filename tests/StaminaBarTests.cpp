#include "../src/StaminaBar.h"

#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {
using namespace parcool;
struct Mark {
    int x, y, width;
    unsigned color;
    bool operator==(Mark const&) const = default;
};
using Row = std::vector<Mark>;

int checks{};
void check(bool ok, int line) {
    ++checks;
    if (!ok) {
        std::printf("StaminaBar failure at line %d\n", line);
        std::exit(1);
    }
}
#define CHECK(...) check((__VA_ARGS__), __LINE__)

Row draw(StaminaBar const& bar, float partial = 1.f) {
    Row result;
    bar.draw(17, 25, partial, [&](int x, int y, int width, unsigned color) {
        result.push_back({x, y, width, color});
    });
    return result;
}

// Full, half and empty are specified from the rightmost icon to the left.
Row expected(char const* icons, int lifted = -1, int dy = -1) {
    Row result;
    for (int i = 0; i < 10; ++i) {
        auto const key = [&] {
            switch (icons[i]) {
            case 'F': return "stamina_full";
            case 'H': return "stamina_half";
            case 'E': return "stamina_empty";
            case 'X': return "stamina_exhausted_half";
            case 'T': return "stamina_exhausted_empty";
            case 'I': return "stamina_inexhaustible_half";
            case 'U': return "stamina_inexhaustible_empty";
            case 'B': return "stamina_flush";
            default: std::abort();
            }
        }();
        for (auto r : art::get(key))
            result.push_back({89 - 8 * i + r.x, 25 + r.y + ((lifted == i || lifted == 10) ? dy : 0), r.w, r.argb});
    }
    return result;
}
} // namespace

int main() {
    StaminaBar bar;
    CHECK(draw(bar) == expected("FFFFFFFFFF"));
    CHECK(art::get("missing").empty());
    bar.tick(2000, 2000, false, false);
    for (int i = 0; i < 40; ++i) bar.tick(2000, 2000, false, false);
    CHECK(bar.visible(false, true, false));
    bar.tick(2000, 2000, false, false);
    CHECK(!bar.visible(false, true, false));
    CHECK(bar.visible(true, true, false));
    CHECK(bar.visible(false, true, true));
    CHECK(bar.visible(false, false, false));
    bar.tick(2000, 2000, true, false);
    CHECK(!bar.visible(false, false, false));
    CHECK(bar.visible(true, true, false));
    CHECK(bar.visible(false, true, true));
    bar.tick(2000, 2000, false, false);
    CHECK(bar.visible(false, true, false));
    bar.tick(0, 2000, false, false);
    CHECK(draw(bar, 0.f) == expected("FFFFFFFFFF"));
    CHECK(draw(bar, .5f) == expected("FFFFFHEEEE"));
    CHECK(draw(bar) == expected("HEEEEEEEEE"));
    bar.tick(0, 2000, false, true);
    CHECK(draw(bar) == expected("XTTTTTTTTT"));
    bar.tick(0, 2000, false, true, true);
    CHECK(draw(bar) == expected("IUUUUUUUUU"));
    bar.tick(100, 2000, false, false);
    CHECK(draw(bar) == expected("FEEEEEEEEE", 0));
    bar.tick(200, 2000, false, false);
    CHECK(draw(bar) == expected("FHEEEEEEEE", 1));
    bar.tick(2000, 2000, false, true, true);
    CHECK(draw(bar, 0.f) == expected("BBBBBBBBBB", 10));
    CHECK(draw(bar) == expected("BBBBBBBBBB", 10));
    bar.tick(2000, 2000, false, false);
    CHECK(draw(bar) == expected("FFFFFFFFFF"));
    for (int i = 0; i < 40; ++i) bar.tick(2000, 2000, false, false);
    CHECK(bar.visible(false, true, false));
    bar.tick(2000, 2000, false, false);
    CHECK(!bar.visible(false, true, false));

    int up{}, down{};
    for (int n = 999; n > 900; --n) {
        bar.tick(n, 2000, false, false);
        auto marks = draw(bar);
        CHECK(marks == draw(bar));
        if (marks == expected("FFFFFEEEEE", 4, -1)) ++up;
        else if (marks == expected("FFFFFEEEEE", 4, 1)) ++down;
        else CHECK(marks == expected("FFFFFEEEEE"));
    }
    CHECK(up > 0 && down > 0);
    std::printf("PASS %d stamina HUD checks\n", checks);
}
