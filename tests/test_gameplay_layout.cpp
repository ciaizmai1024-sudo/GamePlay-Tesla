#include <cstdio>
#include "../src/gameview/gameplay_layout.h"

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #expr); return 1; } } while (0)

int main() {
    using namespace gameplay;
    GamePlayLayout l;
    LayoutContext ctx{};
    ctx.open = true;
    ctx.park_confirmed = false;

    // 1. Default open -> Side panel, Steam tab
    l.open_default(ctx);
    CHECK(l.mode() == ViewMode::Side);
    CHECK(l.tab() == ActiveTab::Steam);
    auto g = l.geometry(ctx);
    CHECK(g.width == GPT_SIDE_WIDTH && g.height == GPT_SIDE_HEIGHT);
    CHECK(g.content_y == GPT_TOOLBAR_HEIGHT && g.content_height == GPT_SIDE_HEIGHT - GPT_TOOLBAR_HEIGHT);

    // 2. Fullscreen blocked when NOT parked
    CHECK(l.request_mode(ViewMode::Full, ctx) == FullscreenDenial::NotParked);
    CHECK(l.mode() == ViewMode::Side);

    // 3. Fullscreen allowed when parked & clear
    ctx.park_confirmed = true;
    CHECK(l.request_mode(ViewMode::Full, ctx) == FullscreenDenial::Allowed);
    CHECK(l.mode() == ViewMode::Full);
    g = l.geometry(ctx);
    CHECK(g.width == GPT_FULL_WIDTH && g.height == GPT_FULL_HEIGHT);

    // 4. Losing park drops Full -> Side
    ctx.park_confirmed = false;
    CHECK(l.enforce_safety(ctx) == true);
    CHECK(l.mode() == ViewMode::Side);

    // 5. Reversing closes even Side panel
    ctx.reversing = true;
    CHECK(l.enforce_safety(ctx) == true);
    CHECK(l.mode() == ViewMode::Closed);

    // 6. Alert covers -> Fullscreen denied
    ctx.reversing = false;
    ctx.park_confirmed = true;
    ctx.covered_by_alert = true;
    l.open_default(ctx);
    CHECK(l.toggle_fullscreen(ctx) == FullscreenDenial::CoveredByAlert);
    CHECK(l.mode() == ViewMode::Side);

    // 7. Close resets tab back to Steam
    l.set_tab(ActiveTab::Library);
    l.close();
    CHECK(l.mode() == ViewMode::Closed);
    CHECK(l.tab() == ActiveTab::Steam);

    std::printf("test_gameplay_layout: ALL PASS\n");
    return 0;
}
