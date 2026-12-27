#pragma once
#include "gameplay_protocol.h"

// Pure C++ window-mode & parked-safety policy (no Qt dependency; unit-tested on host).
namespace gameplay {

enum class ViewMode { Closed = 0, Side = 1, Full = 2 };
enum class ActiveTab { Steam = 0, Library = 1 };

enum class FullscreenDenial {
    Allowed = 0,
    NotOpen,
    NotParked,
    Reversing,
    CoveredByAlert
};

struct LayoutContext {
    bool open = false;
    bool park_confirmed = false;
    bool reversing = false;
    bool covered_by_alert = false;
    int full_width = GPT_FULL_WIDTH;
    int full_height = GPT_FULL_HEIGHT;
};

struct Geometry {
    int width = GPT_SIDE_WIDTH;
    int height = GPT_SIDE_HEIGHT;
    int content_y = GPT_TOOLBAR_HEIGHT;
    int content_height = GPT_SIDE_HEIGHT - GPT_TOOLBAR_HEIGHT;
};

class GamePlayLayout {
public:
    ViewMode mode() const { return mode_; }
    ActiveTab tab() const { return tab_; }

    // Default when opening GamePlay from the app bar: Side panel showing Steam login UI.
    void open_default(const LayoutContext &) {
        mode_ = ViewMode::Side;
        tab_ = ActiveTab::Steam;
    }

    void close() {
        mode_ = ViewMode::Closed;
        tab_ = ActiveTab::Steam;
    }

    void set_tab(ActiveTab t) { tab_ = t; }

    FullscreenDenial can_enter_fullscreen(const LayoutContext &ctx) const {
        if (!ctx.open && mode_ == ViewMode::Closed) return FullscreenDenial::NotOpen;
        if (ctx.reversing) return FullscreenDenial::Reversing;
        if (ctx.covered_by_alert) return FullscreenDenial::CoveredByAlert;
        if (!ctx.park_confirmed) return FullscreenDenial::NotParked;
        return FullscreenDenial::Allowed;
    }

    FullscreenDenial request_mode(ViewMode target, const LayoutContext &ctx) {
        if (target == ViewMode::Closed) {
            close();
            return FullscreenDenial::Allowed;
        }
        if (target == ViewMode::Side) {
            mode_ = ViewMode::Side;
            return FullscreenDenial::Allowed;
        }
        auto denial = can_enter_fullscreen(ctx);
        if (denial == FullscreenDenial::Allowed) {
            mode_ = ViewMode::Full;
        } else if (mode_ == ViewMode::Full) {
            // Drop back to safe side panel or closed on safety loss.
            mode_ = ctx.reversing || ctx.covered_by_alert ? ViewMode::Closed : ViewMode::Side;
        }
        return denial;
    }

    FullscreenDenial toggle_fullscreen(const LayoutContext &ctx) {
        if (mode_ == ViewMode::Full) {
            mode_ = ViewMode::Side;
            return FullscreenDenial::Allowed;
        }
        return request_mode(ViewMode::Full, ctx);
    }

    // Enforce parked/reverse safety when vehicle state changes.
    bool enforce_safety(const LayoutContext &ctx) {
        if (mode_ == ViewMode::Full && can_enter_fullscreen(ctx) != FullscreenDenial::Allowed) {
            mode_ = (ctx.reversing || ctx.covered_by_alert) ? ViewMode::Closed : ViewMode::Side;
            return true;
        }
        if (mode_ == ViewMode::Side && (ctx.reversing || ctx.covered_by_alert)) {
            mode_ = ViewMode::Closed;
            return true;
        }
        return false;
    }

    Geometry geometry(const LayoutContext &ctx) const {
        if (mode_ == ViewMode::Full) {
            const int top = tab_ == ActiveTab::Steam ? 0 : GPT_TOOLBAR_HEIGHT;
            return {ctx.full_width, ctx.full_height, top, ctx.full_height - top};
        }
        return {GPT_SIDE_WIDTH, GPT_SIDE_HEIGHT, GPT_TOOLBAR_HEIGHT,
                GPT_SIDE_HEIGHT - GPT_TOOLBAR_HEIGHT};
    }

private:
    ViewMode mode_ = ViewMode::Closed;
    ActiveTab tab_ = ActiveTab::Steam;
};

} // namespace gameplay
