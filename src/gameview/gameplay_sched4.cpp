// Schedule GamePlay app-bar registration onto the host Qt event loop.
// Registers an independent GamePlayView icon in tmpfs without modifying rootfs.
#include "gameplay_sched4.h"
#include "gameplay_protocol.h"
#include <QList>
#include <QSharedPointer>
#include <QString>
#include <QTimer>
#include <cstdarg>
#include <cstdio>

class AppWidget;
class AppView;
class AppWindow;
class AppInfo;
class AppLauncherInfo;

class CenterDisplay {
public:
    enum DismissBehavior : int { Standard = 7 };
    void discoverApps(bool);
    void addAppView(AppWindow *, AppWidget *);
    void addLauncherToBars(QSharedPointer<AppLauncherInfo>);
};

class AppManager {
public:
    int getAppCount();
    AppInfo *getApp(const QString &);
    AppWindow *getAppWindow(const QString &, bool);
};

class AppViewManagerCoriander {
public:
    AppView *appByName(const QString &);
};

class AppLauncherInfo {
public:
    static QSharedPointer<AppLauncherInfo> makeApp(AppView *, CenterDisplay::DismissBehavior);
    void setIconFilepath(const QString &);
};

class AppLauncher {
public:
    void addLauncher(QSharedPointer<AppLauncherInfo>, bool);
    QSharedPointer<const AppLauncherInfo> getLauncherInfo(const QString &);
    void setLauncherAvailable(const QString &);
    void updateVisibleIcons();
};

extern CenterDisplay *theCenterDisplay;
extern AppManager *theAppManager;
extern AppViewManagerCoriander *theAppViewManager;

static void logf(const char *fmt, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    std::fprintf(stderr, "gameplay-sched4: %s\n", buf);
    std::fflush(stderr);
}

static int s_attempts = 0;
static bool s_done = false;

void GamePlayWaker4::attempt() {
    if (s_done) return;
    ++s_attempts;
    if (s_attempts > 30) {
        logf("giving up after %d attempts", s_attempts);
        return;
    }
    if (!theCenterDisplay || !theAppManager || !theAppViewManager) {
        logf("attempt %d: host globals not ready", s_attempts);
        QTimer::singleShot(1000, this, SLOT(attempt()));
        return;
    }

    const QString name = QString::fromLatin1(GPT_APP_NAME);
    int count = theAppManager->getAppCount();
    AppInfo *ai = theAppManager->getApp(name);
    logf("attempt %d: count=%d ai=%p", s_attempts, count, static_cast<void *>(ai));
    if (!ai) {
        theCenterDisplay->discoverApps(false);
        ai = theAppManager->getApp(name);
        if (!ai) {
            // AppManager skips re-scanning once initialized; rescan with force=true.
            theCenterDisplay->discoverApps(true);
            ai = theAppManager->getApp(name);
        }
        count = theAppManager->getAppCount();
        logf("after discoverApps count=%d ai=%p", count, static_cast<void *>(ai));
    }
    if (!ai) {
        QTimer::singleShot(2000, this, SLOT(attempt()));
        return;
    }

    AppWindow *win = theAppManager->getAppWindow(name, true);
    if (!win) {
        QTimer::singleShot(2000, this, SLOT(attempt()));
        return;
    }
    theCenterDisplay->addAppView(win, static_cast<AppWidget *>(0));
    AppView *view = theAppViewManager->appByName(name);
    if (!view) {
        QTimer::singleShot(2000, this, SLOT(attempt()));
        return;
    }

    QSharedPointer<AppLauncherInfo> info = AppLauncherInfo::makeApp(view, CenterDisplay::Standard);
    if (info.isNull()) {
        QTimer::singleShot(2000, this, SLOT(attempt()));
        return;
    }
#ifndef GPT_QTCAR_NO_SET_ICON_PATH
    info->setIconFilepath(QString::fromLatin1("/usr/tesla/UI/apps/GamePlayView/gameplay.png"));
#endif

    AppLauncher *launcher = 0;
    QObject *centerObj = reinterpret_cast<QObject *>(theCenterDisplay);
    const QList<QObject *> children = centerObj->children();
    for (int i = 0; i < children.size(); ++i) {
        if (children.at(i)->inherits("AppLauncher")) {
            launcher = reinterpret_cast<AppLauncher *>(children.at(i));
            break;
        }
    }
    if (!launcher) {
        QTimer::singleShot(2000, this, SLOT(attempt()));
        return;
    }

    if (launcher->getLauncherInfo(name).isNull()) {
        theCenterDisplay->addLauncherToBars(info);
    }
    launcher->setLauncherAvailable(name);
    launcher->updateVisibleIcons();
    s_done = true;
    logf("registered %s icon (present=%d)", GPT_APP_NAME,
         launcher->getLauncherInfo(name).isNull() ? 0 : 1);
}

extern "C" __attribute__((visibility("default"))) int gameplay_schedule() {
    static GamePlayWaker4 *waker = 0;
    if (!waker) waker = new GamePlayWaker4();
    QTimer::singleShot(0, waker, SLOT(attempt()));
    return 1;
}

#include "moc_gameplay_sched4.cpp"
