// Minimal QtCar AppWindow plugin for GamePlay-Tesla (GPL-3.0).
// Independent of AllPlayView: no OTA blocking, no geofence changes,
// no steering-wheel hijacking, no proprietary headers distributed.
#include <cstdio>
#include <memory>

#include "gameplay_build.h"
#include "gameplay_protocol.h"
#include "gameplay_touch.h"

#if !defined(__linux__) || !defined(__x86_64__)
#error "GamePlayView requires x86_64 Linux"
#endif

#ifndef GPT_VIEW_SIZE
#error "Missing GPT_VIEW_SIZE (see cmake/gameview/qtcar.layout)"
#endif

#include <QtCore/QRectF>
#include <QtCore/QString>

class DisplayView {
public:
    void autoResizeToParent(const QRectF &);
};

class AppWindow : public DisplayView {
public:
    void showControls(bool);
};

class ViewBuffer {
public:
    enum TextureCoordinates : int { TopLeft = 0 };
};

class ExternalDisplayView : public DisplayView {
public:
    enum CompositeMode : int {};
    void setCompositeMode(CompositeMode);
    void setTextureCoordinates(ViewBuffer::TextureCoordinates);
    void setAlwaysUpdateTexture(bool);
    void forceListenXDamageEvent(bool);
};

class ExternalInteractiveView : public ExternalDisplayView {
    alignas(8) unsigned char storage[GPT_VIEW_SIZE];
public:
    ExternalInteractiveView(DisplayView *, const QString &, bool);
    ~ExternalInteractiveView();
};
static_assert(sizeof(ExternalInteractiveView) == GPT_VIEW_SIZE, "Unexpected ExternalInteractiveView size");

// Entry point resolved by QtCar AppManager when opening the GamePlay app-bar icon.
// Returns a standard side-panel ExternalInteractiveView container (1180x1020 by default);
// system top/bottom bars remain owned by QtCar.
extern "C" __attribute__((visibility("default")))
DisplayView *LoadPlugin(void *, DisplayView *parent) noexcept {
    gameplay::HostLibraries libs{};
    if (!parent || !dl_iterate_phdr(gameplay::check_host_build, &libs)) {
        std::fprintf(stderr, "%s: missing parent or incompatible host library Build IDs\n",
                     GPT_VIEW_WINDOW_NAME);
        return nullptr;
    }
    try {
        // Dedicated layer so raster QPainter can composite external Vulkan/X11 surfaces.
        auto view = std::make_unique<ExternalInteractiveView>(
            parent, QString::fromAscii(GPT_VIEW_WINDOW_NAME, -1), true);
        view->setCompositeMode(static_cast<ExternalDisplayView::CompositeMode>(1));
        view->forceListenXDamageEvent(true);
        view->setAlwaysUpdateTexture(false);
        view->setTextureCoordinates(ViewBuffer::TopLeft);

        // Hide only this app's title header so the 48px GamePlay toolbar sits cleanly inside 1020px.
        static_cast<AppWindow *>(parent)->showControls(false);
        view->autoResizeToParent(QRectF(0.0, 0.0, 100.0, 100.0));

        // Forward QtCar touch signals to gameplay-host via _GAMEPLAY_TOUCH_V1 ClientMessage.
        auto *obj = reinterpret_cast<QObject *>(view.get());
        auto *bridge = new gameplay::TouchBridge(obj, obj);
        bridge->setObjectName(QString::fromLatin1("GamePlayTouchBridge"));
        bridge->bind();

        std::fprintf(stderr, "%s: initialized side-panel container (%dx%d)\n",
                     GPT_VIEW_WINDOW_NAME, GPT_SIDE_WIDTH, GPT_SIDE_HEIGHT);
        return view.release();
    } catch (...) {
        std::fprintf(stderr, "%s: failed to create view\n", GPT_VIEW_WINDOW_NAME);
        return nullptr;
    }
}
