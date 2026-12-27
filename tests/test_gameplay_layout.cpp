#include <cstdio>
#include <initializer_list>
#include "../src/gameview/gameplay_pinch.h"
#include "../src/gameview/gameplay_layout.h"

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #expr); return 1; } } while (0)

int main() {
    using namespace gameplay;
    CHECK(GPT_FULL_PANEL_HEIGHT == 1200 && GPT_TOP_BAR_HEIGHT == 0);
    ExitPinch pinch;
    CHECK(!pinch.update(1, 0, 0) && !pinch.consuming());
    CHECK(!pinch.update(3, 300, 0) && pinch.consuming());
    CHECK(!pinch.update(3, 240, 0));
    CHECK(!pinch.update(5, 180, 0));  // new finger, new baseline
    CHECK(pinch.update(5, 100, 0));
    CHECK(!pinch.update(1, 0, 0) && pinch.consuming());
    CHECK(!pinch.update(0, 0, 0) && !pinch.consuming());
    GamePlayLayout l;
    LayoutContext ctx{};
    ctx.open = true;
    // Unconfirmed is the default; neither view may open.
    l.open_default(ctx);
    CHECK(l.mode() == ViewMode::Closed);
    CHECK(l.request_mode(ViewMode::Full, ctx) != FullscreenDenial::Allowed);
    CHECK(l.request_mode(ViewMode::Side, ctx) != FullscreenDenial::Allowed);

    ctx.park_confirmed = true;
    l.open_default(ctx);
    CHECK(l.mode() == ViewMode::Side);
    CHECK(l.tab() == ActiveTab::Steam);
    auto g = l.geometry(ctx);
    CHECK(g.width == GPT_SIDE_WIDTH && g.height == GPT_SIDE_HEIGHT);
    CHECK(g.content_y == GPT_TOOLBAR_HEIGHT && g.content_height == GPT_SIDE_HEIGHT - GPT_TOOLBAR_HEIGHT);
    CHECK(l.request_mode(ViewMode::Full, ctx) == FullscreenDenial::Allowed);
    g = l.geometry(ctx);
    CHECK(g.width == GPT_FULL_WIDTH && g.height == GPT_FULL_HEIGHT);
    CHECK(g.content_y == 0 && g.content_height == 1200);
    CHECK(l.toggle_fullscreen(ctx) == FullscreenDenial::Allowed);
    CHECK(l.mode() == ViewMode::Side);

    // Check each unsafe condition in both visible modes.
    for (auto mode : {ViewMode::Side, ViewMode::Full}) {
        for (int reason = 0; reason < 4; ++reason) {
            LayoutContext safe{};
            safe.open = true;
            safe.park_confirmed = true;
            l.open_default(safe);
            CHECK(l.request_mode(mode, safe) == FullscreenDenial::Allowed);
            l.set_tab(ActiveTab::Library);
            LayoutContext bad = safe;
            if (reason == 0) bad.park_confirmed = false;
            if (reason == 1) bad.reversing = true;
            if (reason == 2) bad.covered_by_alert = true;
            if (reason == 3) bad.open = false;
            CHECK(l.enforce_safety(bad));
            CHECK(l.mode() == ViewMode::Closed && l.tab() == ActiveTab::Steam);
            CHECK(!l.enforce_safety(safe)); // Never auto-reopen.
            CHECK(l.request_mode(mode, safe) != FullscreenDenial::Allowed);
            l.open_default(safe);
            CHECK(l.request_mode(mode, safe) == FullscreenDenial::Allowed);
            CHECK(l.toggle_fullscreen(bad) != FullscreenDenial::Allowed);
            CHECK(l.mode() == ViewMode::Closed);
        }
    }
    ctx.covered_by_alert = true;
    l.open_default(ctx);
    CHECK(l.mode() == ViewMode::Closed);
    ctx.covered_by_alert = false;
    ctx.reversing = true;
    l.open_default(ctx);
    CHECK(l.mode() == ViewMode::Closed);
    l.close();

    std::printf("test_gameplay_layout: ALL PASS\n");
    return 0;
}
