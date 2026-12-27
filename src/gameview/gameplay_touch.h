#pragma once
#include "gameplay_protocol.h"
#include <QtCore/QMetaObject>
#include <QtCore/QObject>
#include <QtCore/QPoint>
#include <QtCore/QSize>
#include <cstdio>
#include <dlfcn.h>

// Lightweight X11 ClientMessage touch forwarder for QtCar ExternalInteractiveView.
// Loads libX11 lazily via dlopen/dlsym so libGamePlayView.so / gameplay_sched4.so
// add no extra DT_NEEDED library entries.
namespace gameplay {

class TouchBridge : public QObject {
public:
    explicit TouchBridge(QObject *content_obj, QObject *parent = 0)
        : QObject(parent), content_(content_obj) {
        load_x11();
    }

    ~TouchBridge() override {
        if (dpy_ && fn_close_) fn_close_(dpy_);
    }

    bool bind() {
        if (!content_ || !ensure_display()) return false;
        const QMetaObject *mo = content_->metaObject();
        if (!mo) return false;
        int base = QObject::staticMetaObject.methodCount();
        bool ok = true;
        ok &= connect_sig(mo, "touched(DisplayView*,QPoint)", base + 0);
        ok &= connect_sig(mo, "dragged(DisplayView*,QSize)", base + 1);
        ok &= connect_sig(mo, "released(DisplayView*)", base + 2);
        ok &= connect_sig(mo, "touchCanceled(DisplayView*)", base + 3);
        std::fprintf(stderr, "gameplay-touch: bound=%d atom=0x%lx\n", ok ? 1 : 0, atom_);
        return ok;
    }

    int qt_metacall(QMetaObject::Call c, int id, void **a) override {
        id = QObject::qt_metacall(c, id, a);
        if (id < 0 || c != QMetaObject::InvokeMetaMethod) return id;
        switch (id) {
        case 0: { // touched(DisplayView*, QPoint)
            if (a && a[2]) {
                const QPoint *pt = static_cast<const QPoint *>(a[2]);
                last_x_ = pt->x();
                last_y_ = pt->y();
                active_ = true;
                resolve_target();
                send(GPT_TOUCH_DOWN, last_x_, last_y_);
            }
            break;
        }
        case 1: { // dragged(DisplayView*, QSize)
            if (a && a[2] && active_) {
                const QSize *delta = static_cast<const QSize *>(a[2]);
                last_x_ += delta->width();
                last_y_ += delta->height();
                if (last_x_ < 0) last_x_ = 0;
                if (last_y_ < 0) last_y_ = 0;
                send(GPT_TOUCH_MOVE, last_x_, last_y_);
            }
            break;
        }
        case 2: { // released(DisplayView*)
            if (active_) {
                send(GPT_TOUCH_UP, last_x_, last_y_);
                active_ = false;
                target_ = 0;
            }
            break;
        }
        case 3: { // touchCanceled(DisplayView*)
            if (active_ || target_) {
                send(GPT_TOUCH_CANCEL, last_x_, last_y_);
                active_ = false;
                target_ = 0;
            }
            break;
        }
        default:
            break;
        }
        return -1;
    }

private:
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
    typedef unsigned long (*fn_intern_t)(void *, const char *, int);
    typedef unsigned long (*fn_owner_t)(void *, unsigned long);
    typedef int (*fn_send_t)(void *, unsigned long, int, long, void *);
    typedef int (*fn_flush_t)(void *);

    void load_x11() {
        void *h = dlopen("libX11.so.6", RTLD_LAZY | RTLD_LOCAL);
        if (!h) return;
        fn_open_ = reinterpret_cast<fn_open_t>(dlsym(h, "XOpenDisplay"));
        fn_close_ = reinterpret_cast<fn_close_t>(dlsym(h, "XCloseDisplay"));
        fn_intern_ = reinterpret_cast<fn_intern_t>(dlsym(h, "XInternAtom"));
        fn_owner_ = reinterpret_cast<fn_owner_t>(dlsym(h, "XGetSelectionOwner"));
        fn_send_ = reinterpret_cast<fn_send_t>(dlsym(h, "XSendEvent"));
        fn_flush_ = reinterpret_cast<fn_flush_t>(dlsym(h, "XFlush"));
    }

    bool ensure_display() {
        if (!fn_open_ || !fn_intern_ || !fn_owner_ || !fn_send_ || !fn_flush_) return false;
        if (!dpy_) dpy_ = fn_open_(nullptr);
        if (!dpy_) return false;
        if (!atom_) atom_ = fn_intern_(dpy_, GPT_TOUCH_ATOM, 0);
        return atom_ != 0;
    }

    bool connect_sig(const QMetaObject *mo, const char *sig, int slot_idx) {
        int sig_idx = mo->indexOfSignal(sig);
        if (sig_idx < 0) {
            std::fprintf(stderr, "gameplay-touch: signal missing: %s\n", sig);
            return false;
        }
        return QMetaObject::connect(content_, sig_idx, this, slot_idx, Qt::DirectConnection, nullptr);
    }

    void resolve_target() {
        if (!ensure_display()) return;
        target_ = fn_owner_(dpy_, atom_);
    }

    void send(long phase, int x, int y) {
        if (!target_ || !ensure_display()) return;
        XClientMsg ev{};
        ev.type = 33; // ClientMessage
        ev.display = dpy_;
        ev.window = target_;
        ev.message_type = atom_;
        ev.format = 32;
        ev.data.l[0] = phase;
        ev.data.l[1] = x;
        ev.data.l[2] = y;
        ev.data.l[3] = GPT_SIDE_WIDTH;
        ev.data.l[4] = GPT_SIDE_HEIGHT;
        fn_send_(dpy_, target_, 0, 0, &ev);
        fn_flush_(dpy_);
        if (log_count_ < 12) {
            ++log_count_;
            std::fprintf(stderr, "gameplay-touch: phase=%ld x=%d y=%d target=0x%lx\n",
                         phase, x, y, target_);
        }
    }

    QObject *content_ = nullptr;
    void *dpy_ = nullptr;
    unsigned long atom_ = 0;
    unsigned long target_ = 0;
    int last_x_ = 0;
    int last_y_ = 0;
    bool active_ = false;
    int log_count_ = 0;
    fn_open_t fn_open_ = nullptr;
    fn_close_t fn_close_ = nullptr;
    fn_intern_t fn_intern_ = nullptr;
    fn_owner_t fn_owner_ = nullptr;
    fn_send_t fn_send_ = nullptr;
    fn_flush_t fn_flush_ = nullptr;
};

} // namespace gameplay
