#pragma once
// Native QtCar touch forwarding & full-width expand/restore controller for GamePlayView.
// - No OTA blocking, no geofence changes, no steering-wheel hijacking, no AllPlayView coupling.
// - Loads libX11 lazily via dlopen/dlsym so libGamePlayView.so adds zero extra DT_NEEDED entries.
// - Parked fullscreen fills the center display below blind-spot/vital popups.
#include "gameplay_pinch.h"
#include "gameplay_park.h"
#include <cmath>

#include "gameplay_protocol.h"
#include <QtCore/QCoreApplication>
#include <QtCore/QMetaObject>
#include <QtCore/QObject>
#include <QtCore/QPointer>
#include <QtCore/QPoint>
#include <QtCore/QRect>
#include <QtCore/QSize>
#include <QtCore/QString>
#include <QtCore/QTimerEvent>
#include <QtCore/QVariant>
#include <cstdio>
#include <dlfcn.h>
#include <functional>

enum TouchGesture : int { PairTouches = 1 };
enum TouchState : int { TouchDown = 1, TouchMove = 2, TouchUp = 3 };

class DisplayView {
public:
    enum TouchBehavior : int { SingleTouch = 2 };
    void autoResizeToParent(const QRectF &);
    void changeParent(DisplayView *);
    DisplayView *parentView() const;
    DisplayView *getSubViewByUIMarkupName(const QString &, bool);
    DisplayView *getNextSibling();
    bool isInFrontOf(const DisplayView *) const;
    void raise(DisplayView *);
    void setFrame(QRect);
    void show(bool);
    QRect relativePositionRect(DisplayView *) const;
    void setTouchBehavior(TouchBehavior, bool);
    void setTouchGesture(TouchGesture, bool);
};

class AppWindow : public DisplayView {
public:
    void showControls(bool);
    QRect contentRect() const;
    bool appIsAllowed() const;
};

class AppView;
class CenterDisplay : public DisplayView {
public:
    void maximizeAppWindow(const QString &, bool);
    void setAppFullScreenMode(bool);
    bool fullScreenAppModeEngaged() const;
};

class AppViewManagerCoriander {
public:
    AppView *appByName(const QString &);
    AppView *activeApp();
};

class TouchDevice {
public:
    void iterateTouchesForView(DisplayView *, bool,
        std::function<void(int, TouchState, const QPoint &)> &&);
};

class ShiftStateDataValueDataHolder;
class BoolDataValueHolder;
template<class T, QVariant::Type, T (QVariant::*)(bool *) const> class DataValueRealData;
template<class T> class TypedDataValue {
public:
    QVariant variant() const;
};
class ShiftStateDataValue;

extern CenterDisplay *theCenterDisplay;
extern AppViewManagerCoriander *theAppViewManager;
extern TouchDevice *theTouchDevice;
extern ShiftStateDataValue VAPI_shiftState;
namespace VehicleUtils {
    bool isGearValid();
    bool isGearReverse();
}

namespace gameplay {

struct X11Api {
    struct XClientMsg {
        int type;
        unsigned long serial;
        int send_event;
        void *display;
        unsigned long window;
        unsigned long message_type;
        int format;
        union {
            char b[20];
            short s[10];
            long l[5];
        } data;
    };

    typedef void *(*fn_open_t)(const char *);
    typedef int (*fn_close_t)(void *);
    typedef unsigned long (*fn_root_t)(void *);
    typedef unsigned long (*fn_intern_t)(void *, const char *, int);
    typedef unsigned long (*fn_owner_t)(void *, unsigned long);
    typedef int (*fn_send_t)(void *, unsigned long, int, long, void *);
    typedef int (*fn_flush_t)(void *);
    typedef int (*fn_get_prop_t)(void *, unsigned long, unsigned long, long, long, int,
                                 unsigned long, unsigned long *, int *, unsigned long *,
                                 unsigned long *, unsigned char **);
    typedef int (*fn_change_prop_t)(void *, unsigned long, unsigned long, unsigned long, int,
                                    int, const unsigned char *, int);
    typedef int (*fn_free_t)(void *);

    static constexpr unsigned long kXaCardinal = 6;
    static constexpr int kPropModeReplace = 0;

    void *dpy = nullptr;
    unsigned long touch_atom = 0;
    unsigned long mode_atom = 0;
    unsigned long state_atom = 0;
    fn_open_t open = nullptr;
    fn_close_t close = nullptr;
    fn_root_t root = nullptr;
    fn_intern_t intern = nullptr;
    fn_owner_t owner = nullptr;
    fn_send_t send_event = nullptr;
    fn_flush_t flush = nullptr;
    fn_get_prop_t get_prop = nullptr;
    fn_change_prop_t change_prop = nullptr;
    fn_free_t xfree = nullptr;

    bool load() {
        void *h = dlopen("libX11.so.6", RTLD_LAZY | RTLD_LOCAL);
        if (!h) return false;
        open = reinterpret_cast<fn_open_t>(dlsym(h, "XOpenDisplay"));
        close = reinterpret_cast<fn_close_t>(dlsym(h, "XCloseDisplay"));
        root = reinterpret_cast<fn_root_t>(dlsym(h, "XDefaultRootWindow"));
        intern = reinterpret_cast<fn_intern_t>(dlsym(h, "XInternAtom"));
        owner = reinterpret_cast<fn_owner_t>(dlsym(h, "XGetSelectionOwner"));
        send_event = reinterpret_cast<fn_send_t>(dlsym(h, "XSendEvent"));
        flush = reinterpret_cast<fn_flush_t>(dlsym(h, "XFlush"));
        get_prop = reinterpret_cast<fn_get_prop_t>(dlsym(h, "XGetWindowProperty"));
        change_prop = reinterpret_cast<fn_change_prop_t>(dlsym(h, "XChangeProperty"));
        xfree = reinterpret_cast<fn_free_t>(dlsym(h, "XFree"));
        return open && close && root && intern && owner && send_event && flush &&
               get_prop && change_prop && xfree;
    }

    bool ensure_display() {
        if (!open || !intern) return false;
        if (!dpy) dpy = open(nullptr);
        if (!dpy) return false;
        if (!touch_atom) touch_atom = intern(dpy, GPT_TOUCH_ATOM, 0);
        if (!mode_atom) mode_atom = intern(dpy, GPT_MODE_ATOM, 0);
        if (!state_atom) state_atom = intern(dpy, GPT_STATE_ATOM, 0);
        return touch_atom != 0 && mode_atom != 0 && state_atom != 0;
    }

    ~X11Api() {
        if (dpy && close) close(dpy);
    }

    int read_mode(bool *ok_out = nullptr) {
        if (ok_out) *ok_out = false;
        if (!ensure_display()) return 0;
        unsigned long type = 0, n = 0, rem = 0;
        int fmt = 0;
        unsigned char *data = nullptr;
        int rc = get_prop(dpy, root(dpy), mode_atom, 0, 1, 0, kXaCardinal,
                          &type, &fmt, &n, &rem, &data);
        int val = 0;
        if (rc == 0 && data && type == kXaCardinal && fmt == 32 && n >= 1) {
            unsigned long raw = *reinterpret_cast<unsigned long *>(data);
            val = raw ? 1 : 0;
            if (ok_out) *ok_out = true;
        }
        if (data) xfree(data);
        return val;
    }

    void write_mode(int mode) {
        if (!ensure_display()) return;
        unsigned long val = mode ? 1UL : 0UL;
        change_prop(dpy, root(dpy), mode_atom, kXaCardinal, 32, kPropModeReplace,
                    reinterpret_cast<const unsigned char *>(&val), 1);
        flush(dpy);
    }

    void write_state(int w, int h, int mode) {
        if (!ensure_display()) return;
        unsigned long vals[3] = {
            static_cast<unsigned long>(w),
            static_cast<unsigned long>(h),
            mode ? 1UL : 0UL
        };
        change_prop(dpy, root(dpy), state_atom, kXaCardinal, 32, kPropModeReplace,
                    reinterpret_cast<const unsigned char *>(vals), 3);
        flush(dpy);
    }
};

// Places GamePlayView immediately above ClusterWindow inside "popups" so blind-spot,
// backup camera, HVAC, and vital popups always render above it.
inline bool place_below_blind_spot(DisplayView *center, DisplayView *content) {
    if (!center || !content) return false;
    auto *popups = center->getSubViewByUIMarkupName(QString::fromLatin1("popups"), false);
    auto *vital = center->getSubViewByUIMarkupName(QString::fromLatin1("vitalPopups"), false);
    if (!popups || !vital || popups == content || vital == content ||
        popups->parentView() != center || vital->parentView() != center ||
        !vital->isInFrontOf(popups)) {
        return false;
    }
    auto *parent = content->parentView();
    if (parent != center && parent != popups) return false;

    DisplayView *cluster = nullptr;
    const QList<QObject *> kids = reinterpret_cast<QObject *>(popups)->children();
    for (int i = 0; i < kids.size(); ++i) {
        if (kids.at(i)->inherits("ClusterWindow")) {
            cluster = reinterpret_cast<DisplayView *>(kids.at(i));
            break;
        }
    }
    if (!cluster) {
        cluster = popups->getSubViewByUIMarkupName(QString::fromLatin1("ClusterWindow"), false);
    }
    if (!cluster || cluster == content || cluster->parentView() != popups) return false;

    if (parent == center) {
        const QRect frame = content->relativePositionRect(center);
        const QRect bounds = popups->relativePositionRect(center);
        if (!frame.isValid() || !bounds.contains(frame)) return false;
        content->changeParent(popups);
        content->setFrame(frame.translated(-bounds.topLeft()));
    }
    if (cluster->getNextSibling() != content) content->raise(cluster);
    return content->parentView() == popups && cluster->getNextSibling() == content;
}

class NativeController : public QObject {
public:
    NativeController(AppWindow *app, DisplayView *view)
        : QObject(reinterpret_cast<QObject *>(view)),
          app_obj_(reinterpret_cast<QObject *>(app)),
          view_obj_(reinterpret_cast<QObject *>(view)),
          view_(view) {
        setObjectName(QString::fromLatin1("GamePlayTouchBridge"));
        x11_.load();
        bind_touch();
        timer_id_ = startTimer(100);
    }

    ~NativeController() override {
        if (presented_ && !QCoreApplication::closingDown()) {
            restore_view(false);
            leave_native_fullscreen();
        }
    }

    void cancel_touch() {
        if (target_) {
            send_touch(GPT_TOUCH_CANCEL, last_x_, last_y_);
            x11_.flush(x11_.dpy);
        }
        target_ = 0;
        active_id_ = -1;
        seen_ = 0;
    }

    int qt_metacall(QMetaObject::Call c, int id, void **a) override {
        id = QObject::qt_metacall(c, id, a);
        if (id < 0 || c != QMetaObject::InvokeMetaMethod) return id;
        switch (id) {
        case 0: // touched(DisplayView*, QPoint)
            handle_touch(true);
            break;
        case 1: // dragged(DisplayView*, QSize)
        case 2: // released(DisplayView*)
            handle_touch(false);
            break;
        case 3: // touchCanceled(DisplayView*)
            cancel_touch();
            break;
        default:
            break;
        }
        return -1;
    }

protected:
    void timerEvent(QTimerEvent *ev) override {
        if (ev->timerId() != timer_id_) return;
        if (!app_obj_ || !view_obj_ || QCoreApplication::closingDown()) return;
        if (!theCenterDisplay || !theAppViewManager) return;

        AppView *mine = theAppViewManager->appByName(name_);
        if (!mine) return;
        AppView *active = theAppViewManager->activeApp();
        bool is_active = (active && active == mine);
        bool allowed = app_window()->appIsAllowed();
        bool gear_valid = VehicleUtils::isGearValid();
        bool reversing = gear_valid && VehicleUtils::isGearReverse();
        const GearSample gear = read_gear(gear_valid);
        const LiveFlag rail = gear_valid ? LiveFlag::Missing : drive_rail();
        const LiveFlag brake = gear_valid ? LiveFlag::Missing : park_brake();
        bool parked = park_gate_.update(gear, rail, brake, read_motion());

        if (!state_initialized_) {
            publish_state();
        }

        if (presented_ && (!is_active || !allowed || reversing || !parked ||
                           immersive_center_.data() != reinterpret_cast<QObject *>(theCenterDisplay) ||
                           !theCenterDisplay->fullScreenAppModeEngaged() ||
                           !x11_.owner(x11_.dpy, x11_.touch_atom))) {
            std::fprintf(stderr,
                         "GamePlayView: safety restore (active=%d allowed=%d rev=%d parked=%d)\n",
                         is_active ? 1 : 0, allowed ? 1 : 0, reversing ? 1 : 0, parked ? 1 : 0);
            std::fflush(stderr);
            restore_view(true);
            return;
        }

        if (presented_) {
            poll_pinch();
            if (exit_requested_) {
                restore_view(true);
                return;
            }
        }
        bool ok = false;
        int want_full = x11_.read_mode(&ok);
        if (!ok) return;
        if (want_full == 1 && !presented_) {
            if (!is_active || !allowed || reversing || !parked || !theTouchDevice ||
                !x11_.owner(x11_.dpy, x11_.touch_atom)) {
                if (want_full != last_denied_mode_) {
                    std::fprintf(stderr,
                                 "GamePlayView: expand denied (active=%d allowed=%d rev=%d parked=%d gear_valid=%d rail=%d brake=%d)\n",
                                 is_active ? 1 : 0, allowed ? 1 : 0, reversing ? 1 : 0, parked ? 1 : 0,
                                 gear_valid ? 1 : 0, int(rail), int(brake));
                    std::fflush(stderr);
                    last_denied_mode_ = want_full;
                }
                x11_.write_mode(0);
                return;
            }
            last_denied_mode_ = -1;
            expand_view();
            return; // Publish _GAMEPLAY_STATE_V1 on next tick after QtCar commits new layer.
        } else if (want_full == 0 && presented_) {
            last_denied_mode_ = -1;
            restore_view(false);
            return; // Publish _GAMEPLAY_STATE_V1 on next tick after QtCar commits restored layer.
        }
        publish_state();
    }

private:
    AppWindow *app_window() const {
        return reinterpret_cast<AppWindow *>(app_obj_.data());
    }

    static GearSample read_gear(bool valid) {
        if (!valid) return GearSample::Missing;
        using ShiftView = TypedDataValue<ShiftStateDataValueDataHolder>;
        const QVariant shift = reinterpret_cast<const ShiftView *>(&VAPI_shiftState)->variant();
        bool ok = false;
        int code = shift.toInt(&ok);
        if (!ok || code < 1 || code > 4) return GearSample::Unreadable;
        return code == 1 ? GearSample::Park : GearSample::Other;
    }

    // Read-only QtCar values; LoadPlugin already checks the host ABI before a
    // controller can call these. No symbol or a nonmatching type fails closed.
    static LiveFlag read_bool(const QObject *object) {
        if (!object || !object->inherits("BoolDataValue")) return LiveFlag::Missing;
        const QVariant v = reinterpret_cast<const TypedDataValue<BoolDataValueHolder> *>(object)->variant();
        if (v.type() != QVariant::Bool || v.isNull()) return LiveFlag::Missing;
        return v.toBool() ? LiveFlag::On : LiveFlag::Off;
    }

    static LiveFlag drive_rail() {
        static const auto *value = static_cast<const QObject *>(dlsym(RTLD_DEFAULT, "VAPI_driveRailOn"));
        return read_bool(value);
    }

    static LiveFlag park_brake() {
        static const auto *value = static_cast<const QObject *>(dlsym(RTLD_DEFAULT, "VAPI_parkBrakeApplied"));
        return read_bool(value);
    }

    static MotionSample read_motion() {
        static const auto *value = static_cast<const QObject *>(dlsym(RTLD_DEFAULT, "VAPI_vehicleSpeed"));
        if (!value || !value->inherits("RealDataValue")) return MotionSample::Missing;
        using SpeedView = TypedDataValue<DataValueRealData<double, QVariant::Double, &QVariant::toDouble>>;
        const QVariant sample = reinterpret_cast<const SpeedView *>(value)->variant();
        bool ok = false;
        double speed = sample.type() == QVariant::Double ? sample.toDouble(&ok) : 0;
        if (!ok || sample.isNull() || !std::isfinite(speed)) return MotionSample::Missing;
        return speed == 0 ? MotionSample::Stopped : MotionSample::Moving;
    }

    bool bind_touch() {
        if (!view_obj_ || !x11_.ensure_display()) return false;
        // Let Steam handle drags/swipes directly instead of QtCar consuming pair/scroll gestures.
        view_->setTouchBehavior(DisplayView::SingleTouch, false);
        view_->setTouchGesture(PairTouches, false);

        const QMetaObject *mo = view_obj_->metaObject();
        if (!mo) return false;
        int base = QObject::staticMetaObject.methodCount();
        bool ok = true;
        ok &= connect_sig(mo, "touched(DisplayView*,QPoint)", base + 0);
        ok &= connect_sig(mo, "dragged(DisplayView*,QSize)", base + 1);
        ok &= connect_sig(mo, "released(DisplayView*)", base + 2);
        ok &= connect_sig(mo, "touchCanceled(DisplayView*)", base + 3);
        std::fprintf(stderr, "gameplay-touch: bound=%d native_dev=%d atom=0x%lx mode_atom=0x%lx\n",
                     ok ? 1 : 0, theTouchDevice ? 1 : 0, x11_.touch_atom, x11_.mode_atom);
        std::fflush(stderr);
        return ok;
    }

    bool connect_sig(const QMetaObject *mo, const char *sig, int slot_idx) {
        int sig_idx = mo->indexOfSignal(sig);
        if (sig_idx < 0) {
            std::fprintf(stderr, "gameplay-touch: signal missing: %s\n", sig);
            return false;
        }
        return QMetaObject::connect(view_obj_.data(), sig_idx, this, slot_idx,
                                    Qt::DirectConnection, nullptr);
    }

    void send_touch(long phase, int x, int y) {
        if (!target_ || !x11_.ensure_display()) return;
        X11Api::XClientMsg ev{};
        ev.type = 33; // ClientMessage
        ev.display = x11_.dpy;
        ev.window = target_;
        ev.message_type = x11_.touch_atom;
        ev.format = 32;
        ev.data.l[0] = phase;
        ev.data.l[1] = x;
        ev.data.l[2] = y;
        ev.data.l[3] = presented_ ? GPT_FULL_WIDTH : restore_size_.width();
        ev.data.l[4] = presented_ ? GPT_FULL_PANEL_HEIGHT : restore_size_.height();
        x11_.send_event(x11_.dpy, target_, 0, 0, &ev);
        if (log_count_ < 20) {
            ++log_count_;
            std::fprintf(stderr, "gameplay-touch: phase=%ld x=%d y=%d target=0x%lx full=%d\n",
                         phase, x, y, target_, presented_ ? 1 : 0);
            std::fflush(stderr);
        }
    }

    void poll_pinch() {
        if (!theTouchDevice) { exit_requested_ = true; return; }
        unsigned mask = 0;
        QPoint a, b;
        theTouchDevice->iterateTouchesForView(view_, false,
            [&](int id, TouchState state, const QPoint &pt) {
                if (state == TouchUp || id < 0 || id >= 16) return;
                if (!mask) a = pt; else b = pt;
                mask |= 1u << id;
            });
        if (pinch_.update(mask, a.x() - b.x(), a.y() - b.y())) exit_requested_ = true;
        if (pinch_.consuming() && target_) cancel_touch();
    }

    void handle_touch(bool pressed) {
        if (!view_obj_ || !theTouchDevice || !x11_.ensure_display()) return;
        if (presented_) {
            poll_pinch();
            if (exit_requested_ || pinch_.consuming()) return;
        }
        if (!target_) {
            if (!pressed) return;
            target_ = x11_.owner(x11_.dpy, x11_.touch_atom);
            if (!target_) return;
        }

        unsigned current = 0;
        bool active_seen = false;
        theTouchDevice->iterateTouchesForView(view_, false,
            [&](int id, TouchState state, const QPoint &pt) {
                if (id < 0 || id >= 16) return;
                const unsigned bit = 1u << id;
                if (state == TouchDown || state == TouchMove) current |= bit;
                if (active_id_ == id) {
                    active_seen = true;
                    last_x_ = pt.x();
                    last_y_ = pt.y();
                    if (state == TouchUp) {
                        send_touch(GPT_TOUCH_UP, last_x_, last_y_);
                        active_id_ = -1;
                    } else {
                        send_touch(GPT_TOUCH_MOVE, last_x_, last_y_);
                    }
                    return;
                }
                if (active_id_ < 0 && pressed && !(seen_ & bit) && (current & bit)) {
                    active_id_ = id;
                    active_seen = true;
                    last_x_ = pt.x();
                    last_y_ = pt.y();
                    send_touch(GPT_TOUCH_DOWN, last_x_, last_y_);
                }
            });
        seen_ = current;
        if (active_id_ >= 0 && !active_seen) {
            cancel_touch();
            return;
        }
        if (!current) target_ = 0;
        x11_.flush(x11_.dpy);
    }

    void expand_view() {
        if (!view_ || !app_obj_ || !theCenterDisplay || presented_) return;
        // Do not take over a fullscreen mode owned by another native app.
        if (theCenterDisplay->fullScreenAppModeEngaged()) {
            std::fputs("GamePlayView: native fullscreen already owned; staying in side panel\n", stderr);
            x11_.write_mode(0);
            return;
        }
        cancel_touch();
        QSize cur = app_window()->contentRect().size();
        if (cur.isValid() && cur.width() > 0 && cur.height() > 0 && cur.width() <= GPT_SIDE_WIDTH) {
            restore_size_ = cur;
        } else {
            restore_size_ = QSize(GPT_SIDE_WIDTH, GPT_SIDE_HEIGHT);
        }
        view_->changeParent(reinterpret_cast<DisplayView *>(theCenterDisplay));
        view_->setFrame(QRect(0, GPT_TOP_BAR_HEIGHT, GPT_FULL_WIDTH, GPT_FULL_PANEL_HEIGHT));
        presented_ = true;
        if (!place_below_blind_spot(theCenterDisplay, view_)) {
            std::fprintf(stderr, "GamePlayView: blind-spot layer unavailable; staying in side panel\n");
            std::fflush(stderr);
            restore_view(true);
            return;
        }
        immersive_center_ = reinterpret_cast<QObject *>(theCenterDisplay);
        // Hide ordinary chrome through QtCar's native application mode.
        // The view stays beneath the host's safety and popup layers.
        theCenterDisplay->setAppFullScreenMode(true);
        view_->show(true);
        std::fprintf(stderr, "GamePlayView: expanded to 0,%d %dx%d\n",
                     GPT_TOP_BAR_HEIGHT, GPT_FULL_WIDTH, GPT_FULL_PANEL_HEIGHT);
        std::fflush(stderr);
    }

    void leave_native_fullscreen() {
        const bool owned = immersive_center_ && immersive_center_.data() == reinterpret_cast<QObject *>(theCenterDisplay);
        immersive_center_ = nullptr;
        if (owned && theCenterDisplay->fullScreenAppModeEngaged())
            theCenterDisplay->setAppFullScreenMode(false);
    }

    void restore_view(bool sync_prop) {
        if (!view_ || !app_obj_ || !presented_) return;
        cancel_touch();
        QSize sz = restore_size_.isValid() && restore_size_.width() > 0
                       ? restore_size_
                       : QSize(GPT_SIDE_WIDTH, GPT_SIDE_HEIGHT);
        view_->changeParent(reinterpret_cast<DisplayView *>(app_obj_.data()));
        view_->setFrame(QRect(QPoint(0, 0), sz));
        view_->autoResizeToParent(QRectF(0.0, 0.0, 100.0, 100.0));
        view_->show(true);
        presented_ = false;
        leave_native_fullscreen();
        pinch_ = ExitPinch{};
        exit_requested_ = false;
        if (theCenterDisplay && app_window()->contentRect().width() > GPT_SIDE_WIDTH) {
            theCenterDisplay->maximizeAppWindow(name_, false);
        }
        if (sync_prop) x11_.write_mode(0);
        std::fprintf(stderr, "GamePlayView: restored side panel %dx%d\n", sz.width(), sz.height());
        std::fflush(stderr);
    }

    void publish_state() {
        if (!view_ || !theCenterDisplay) return;
        int target_w = presented_ ? GPT_FULL_WIDTH : restore_size_.width();
        int target_h = presented_ ? GPT_FULL_PANEL_HEIGHT : restore_size_.height();
        if (target_w <= 0) target_w = GPT_SIDE_WIDTH;
        if (target_h <= 0) target_h = GPT_SIDE_HEIGHT;
        if (presented_) {
            const QRect r = view_->relativePositionRect(theCenterDisplay);
            if (!immersive_center_ || !theCenterDisplay->fullScreenAppModeEngaged() ||
                r != QRect(0, GPT_TOP_BAR_HEIGHT, GPT_FULL_WIDTH, GPT_FULL_PANEL_HEIGHT)) return;
        } else if (app_obj_) {
            const QRect r = view_->relativePositionRect(app_window());
            if (r.isValid() && r.width() > GPT_SIDE_WIDTH) return;
        }
        int mode = presented_ ? 1 : 0;
        if (!state_initialized_ || pub_w_ != target_w || pub_h_ != target_h || pub_mode_ != mode) {
            x11_.write_state(target_w, target_h, mode);
            state_initialized_ = true;
            pub_w_ = target_w;
            pub_h_ = target_h;
            pub_mode_ = mode;
            std::fprintf(stderr, "GamePlayView: published state %dx%d mode=%d\n",
                         target_w, target_h, mode);
            std::fflush(stderr);
        }
    }

    const QString name_ = QString::fromLatin1(GPT_APP_NAME);
    QPointer<QObject> app_obj_;
    QPointer<QObject> view_obj_;
    QPointer<QObject> immersive_center_;
    DisplayView *view_ = nullptr;
    QSize restore_size_{GPT_SIDE_WIDTH, GPT_SIDE_HEIGHT};
    ExitPinch pinch_;
    ParkGate park_gate_;
    bool exit_requested_ = false;
    bool presented_ = false;
    bool state_initialized_ = false;
    int pub_w_ = 0;
    int pub_h_ = 0;
    int pub_mode_ = -1;
    int timer_id_ = 0;
    int last_denied_mode_ = -1;
    unsigned long target_ = 0;
    int active_id_ = -1;
    unsigned seen_ = 0;
    int last_x_ = 0;
    int last_y_ = 0;
    int log_count_ = 0;
    X11Api x11_;
};

} // namespace gameplay
