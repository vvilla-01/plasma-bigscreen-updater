// SPDX-License-Identifier: GPL-3.0-or-later

#include "updater.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QDBusConnection>
#include <QIcon>
#include <QKeyEvent>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTimer>

namespace
{
constexpr auto desktopId = "io.github.vvilla_01.PlasmaBigscreenUpdater";

class UpdaterApplication : public QApplication
{
public:
    using QApplication::QApplication;

    bool notify(QObject *receiver, QEvent *event) override
    {
        if (event->type() == QEvent::KeyPress || event->type() == QEvent::KeyRelease) {
            const auto key = static_cast<QKeyEvent *>(event);
            // MCE remotes can emit XF86OK, which Qt's XKB key map does not translate.
            constexpr quint32 xf86Ok = 0x10081160;
            constexpr quint32 xkbOkScanCode = 360; // Linux KEY_OK (352) plus XKB's offset.
            const bool unmapped = key->key() == 0 || key->key() == Qt::Key_unknown;
            if (key->nativeVirtualKey() == xf86Ok || (unmapped && key->nativeScanCode() == xkbOkScanCode)) {
                QKeyEvent select(key->type(), Qt::Key_Select, key->modifiers(), key->nativeScanCode(),
                                 key->nativeVirtualKey(), key->nativeModifiers(), key->text(),
                                 key->isAutoRepeat(), key->count(), key->device());
                select.setTimestamp(key->timestamp());
                const bool delivered = QApplication::notify(receiver, &select);
                event->setAccepted(select.isAccepted());
                return delivered;
            }
        }
        return QApplication::notify(receiver, event);
    }
};

bool isBigscreenSession()
{
    return qEnvironmentVariable("PLASMA_PLATFORM") == QStringLiteral("mediacenter")
        || qEnvironmentVariable("PLASMA_DEFAULT_SHELL") == QStringLiteral("org.kde.plasma.bigscreen");
}
}

int main(int argc, char **argv)
{
    UpdaterApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("plasma-bigscreen-updater"));
    QApplication::setApplicationDisplayName(QObject::tr("System Updates"));
    QApplication::setApplicationVersion(QStringLiteral(UPDATER_VERSION));
    QApplication::setDesktopFileName(QString::fromLatin1(desktopId));
    QApplication::setWindowIcon(QIcon::fromTheme(QStringLiteral("system-software-update")));

    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addVersionOption();
    const QCommandLineOption fullscreen(QStringLiteral("fullscreen"), QObject::tr("Open in fullscreen."));
    parser.addOption(fullscreen);
    parser.process(app);

    if (qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_STYLE")) {
        QQuickStyle::setStyle(QStringLiteral("org.kde.desktop"));
    }

    // Keep a second launch from starting a competing PackageKit transaction.
    auto sessionBus = QDBusConnection::sessionBus();
    if (sessionBus.isConnected() && !sessionBus.registerService(QString::fromLatin1(desktopId))) {
        return 0;
    }

    Updater updater;
    QQmlApplicationEngine engine;
    qmlRegisterUncreatableType<Updater>("org.kde.bigscreen.updater", 1, 0, "Updater", QStringLiteral("Use the updater instance."));
    engine.rootContext()->setContextProperty(QStringLiteral("updater"), &updater);
    engine.load(QUrl(QStringLiteral("qrc:/updater/Main.qml")));
    if (engine.rootObjects().isEmpty()) {
        return 1;
    }

    if (parser.isSet(fullscreen) || isBigscreenSession()) {
        if (auto window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst())) {
            window->showFullScreen();
        }
    }

    QTimer::singleShot(0, &updater, &Updater::checkForUpdates);
    return app.exec();
}
