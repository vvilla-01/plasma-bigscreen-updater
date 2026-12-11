// SPDX-License-Identifier: GPL-3.0-or-later

#include "updater.h"

#include <QDBusError>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QFileInfo>
#include <QSet>

#include <utility>

namespace
{
const auto packageKit = QStringLiteral("org.freedesktop.PackageKit");
const auto packageKitPath = QStringLiteral("/org/freedesktop/PackageKit");
const auto offlineInterface = QStringLiteral("org.freedesktop.PackageKit.Offline");
const auto transactionInterface = QStringLiteral("org.freedesktop.PackageKit.Transaction");
const auto propertiesInterface = QStringLiteral("org.freedesktop.DBus.Properties");
const auto loginManager = QStringLiteral("org.freedesktop.login1.Manager");

// PackageKit enums carried over the D-Bus wire. Bitfields use enum values as bit positions.
constexpr qulonglong noPackageFilter = 1ULL << 1; // PK_FILTER_ENUM_NONE
constexpr qulonglong trustedDownload = (1ULL << 1) | (1ULL << 3); // ONLY_TRUSTED | ONLY_DOWNLOAD
constexpr uint packageBlocked = 9; // PK_INFO_ENUM_BLOCKED
constexpr uint updatePackagesRole = 22; // PK_ROLE_ENUM_UPDATE_PACKAGES
constexpr uint succeeded = 1; // PK_EXIT_ENUM_SUCCESS

QDBusMessage method(const QString &service,
                    const QString &path,
                    const QString &interface,
                    const QString &name,
                    const QVariantList &arguments = {})
{
    auto message = QDBusMessage::createMethodCall(service, path, interface, name);
    message.setArguments(arguments);
    return message;
}

QDBusMessage offlineMethod(const QString &name, const QVariantList &arguments = {})
{
    return method(packageKit, packageKitPath, offlineInterface, name, arguments);
}

QDBusMessage loginMethod(const QString &name, const QVariantList &arguments = {})
{
    return method(QStringLiteral("org.freedesktop.login1"),
                  QStringLiteral("/org/freedesktop/login1"),
                  loginManager, name, arguments);
}

QString describeError(const QDBusError &error)
{
    return error.message().trimmed().isEmpty() ? error.name() : error.message().simplified();
}

bool markerExists(const QString &path)
{
    const QFileInfo marker(path);
    return marker.isSymLink() || marker.exists();
}

bool samePackages(const QStringList &first, const QStringList &second)
{
    return QSet<QString>(first.begin(), first.end()) == QSet<QString>(second.begin(), second.end());
}
}

Updater::Updater(QObject *parent)
    : Updater(QDBusConnection::systemBus(), parent)
{
}

Updater::Updater(const QDBusConnection &connection, QObject *parent)
    : QObject(parent)
    , m_connection(connection)
{
    auto *watcher = new QDBusServiceWatcher(packageKit, m_connection, QDBusServiceWatcher::WatchForUnregistration, this);
    connect(watcher, &QDBusServiceWatcher::serviceUnregistered, this, [this] {
        if (!m_transactionPath.isEmpty()) {
            fail(tr("The system update service stopped. Try again."));
        }
    });
}

Updater::State Updater::state() const
{
    return m_state;
}

int Updater::updateCount() const
{
    return int(m_packageIds.size());
}

int Updater::progress() const
{
    return m_progress;
}

QStringList Updater::packages() const
{
    return m_packageNames;
}

QString Updater::operation() const
{
    return m_operation;
}

QString Updater::error() const
{
    return m_error;
}

bool Updater::busy() const
{
    return m_state == Checking || m_state == Downloading || m_state == Restarting;
}

void Updater::setState(State state)
{
    if (m_state != state) {
        m_state = state;
        Q_EMIT stateChanged();
    }
}

void Updater::setOperation(const QString &operation)
{
    if (m_operation != operation) {
        m_operation = operation;
        Q_EMIT operationChanged();
    }
}

void Updater::setProgress(int progress)
{
    if (m_progress != progress) {
        m_progress = progress;
        Q_EMIT progressChanged();
    }
}

void Updater::setPackages(QStringList ids)
{
    ids.sort();
    ids.removeDuplicates();
    if (ids == m_packageIds) {
        return;
    }

    m_packageIds = std::move(ids);
    m_packageNames.clear();
    for (const auto &id : std::as_const(m_packageIds)) {
        m_packageNames.append(id.section(u';', 0, 0));
    }
    m_packageNames.removeDuplicates();
    Q_EMIT packagesChanged();
}

void Updater::begin(Request request, State state, const QString &operation)
{
    ++m_requestId;
    m_request = request;
    if (!m_error.isEmpty()) {
        m_error.clear();
        Q_EMIT errorChanged();
    }
    setProgress(-1);
    setOperation(operation);
    setState(state);
}

void Updater::fail(const QString &message)
{
    ++m_requestId;
    disconnectTransaction();
    m_error = message;
    Q_EMIT errorChanged();
    setProgress(-1);
    setOperation({});
    setState(Error);
}

void Updater::call(QDBusMessage message, ReplyHandler handler, bool interactive)
{
    message.setInteractiveAuthorizationAllowed(interactive);
    constexpr int replyTimeoutMs = 120000;
    auto *watcher = new QDBusPendingCallWatcher(m_connection.asyncCall(message, replyTimeoutMs), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, handler = std::move(handler), requestId = m_requestId](
                                                                QDBusPendingCallWatcher *completed) {
        const auto reply = completed->reply();
        completed->deleteLater();
        if (requestId == m_requestId) {
            handler(reply);
        }
    });
}

void Updater::checkForUpdates()
{
    if (busy()) {
        return;
    }

    begin(Request::Check, Checking, tr("Checking for updates"));
    setPackages({});
    if (m_checkedOfflineResult) {
        checkPreparedUpdates();
        return;
    }
    checkOfflineResult();
}

void Updater::checkOfflineResult()
{
    m_checkedOfflineResult = true;
    call(offlineMethod(QStringLiteral("GetResults")), [this](const QDBusMessage &message) {
        const QDBusPendingReply<bool, QStringList, uint, qulonglong, uint, QString> reply = message;
        if (!reply.isError() && !reply.value() && reply.argumentAt<2>() == updatePackagesRole) {
            const QString details = reply.argumentAt<5>().simplified();
            m_refreshAfterFailure = true;
            fail(details.isEmpty() ? tr("The last offline update did not finish.")
                                   : tr("The last offline update failed. %1").arg(details));
            return;
        }
        checkPreparedUpdates();
    });
}

void Updater::offlineProperties(OfflineHandler handler)
{
    call(method(packageKit, packageKitPath, propertiesInterface, QStringLiteral("GetAll"), {offlineInterface}),
         [this, handler = std::move(handler)](const QDBusMessage &message) {
             const QDBusPendingReply<QVariantMap> reply = message;
             if (reply.isError()) {
                 fail(tr("The system update service is unavailable. %1").arg(describeError(reply.error())));
                 return;
             }
             handler(reply.value());
         });
}

void Updater::preparedPackages(PreparedHandler handler)
{
    call(offlineMethod(QStringLiteral("GetPrepared")), [this, handler = std::move(handler)](const QDBusMessage &message) {
        const QDBusPendingReply<QStringList> reply = message;
        if (reply.isError()) {
            fail(tr("Could not read the downloaded updates. %1").arg(describeError(reply.error())));
            return;
        }
        handler(reply.value());
    });
}

bool Updater::hasConflictingUpdate(const QVariantMap &properties)
{
    // RefreshCache can discard prepared PackageKit upgrades. Other tools also use the systemd marker.
    const bool otherMarker = markerExists(QStringLiteral("/etc/system-update"))
        || (markerExists(QStringLiteral("/system-update")) && !properties.value(QStringLiteral("UpdateTriggered")).toBool());
    if (!otherMarker && !properties.value(QStringLiteral("UpgradeTriggered")).toBool()
        && !properties.value(QStringLiteral("UpgradePrepared")).toBool()) {
        return false;
    }

    fail(tr("A system upgrade or another offline update is pending. Finish it before checking for updates here."));
    return true;
}

void Updater::checkPreparedUpdates()
{
    offlineProperties([this](const QVariantMap &properties) {
        if (hasConflictingUpdate(properties)) {
            return;
        }
        if (properties.value(QStringLiteral("UpdatePrepared")).toBool()
            && (!m_refreshAfterFailure || properties.value(QStringLiteral("UpdateTriggered")).toBool())) {
            verifyPreparedUpdates();
            return;
        }
        m_refreshAfterFailure = false;
        setOperation(tr("Refreshing software sources"));
        startTransaction(Transaction::Refresh, QStringLiteral("RefreshCache"), {false});
    });
}

void Updater::downloadUpdates()
{
    if ((m_state != UpdatesAvailable && (m_state != Error || m_request != Request::Download))
        || m_packageIds.isEmpty()) {
        return;
    }

    begin(Request::Download, Downloading, tr("Downloading updates"));
    offlineProperties([this](const QVariantMap &properties) {
        if (hasConflictingUpdate(properties)) {
            return;
        }
        if (properties.value(QStringLiteral("UpdatePrepared")).toBool()) {
            verifyPreparedUpdates();
            return;
        }
        startTransaction(Transaction::Download, QStringLiteral("UpdatePackages"),
                         {QVariant::fromValue(trustedDownload), m_packageIds});
    });
}

void Updater::verifyPreparedUpdates()
{
    preparedPackages([this](const QStringList &ids) {
        if (ids.isEmpty()) {
            m_request = Request::Check;
            fail(tr("PackageKit has no downloaded updates ready to install. Check for updates again."));
            return;
        }
        setPackages(ids);
        setProgress(-1);
        setOperation({});
        setState(ReadyToRestart);
    });
}

void Updater::restartAndInstall()
{
    if (m_state != ReadyToRestart) {
        return;
    }

    begin(Request::Restart, Restarting, tr("Preparing to restart"));
    call(loginMethod(QStringLiteral("CanReboot")), [this](const QDBusMessage &message) {
        const QDBusPendingReply<QString> reply = message;
        if (reply.isError()) {
            fail(tr("Could not check whether the system can restart. %1").arg(describeError(reply.error())));
            return;
        }
        if (reply.value() != QStringLiteral("yes") && reply.value() != QStringLiteral("challenge")) {
            fail(tr("The system cannot restart from this session right now."));
            return;
        }
        prepareRestart();
    });
}

void Updater::prepareRestart()
{
    offlineProperties([this](const QVariantMap &properties) {
        if (hasConflictingUpdate(properties)) {
            return;
        }
        const bool alreadyScheduled = properties.value(QStringLiteral("UpdateTriggered")).toBool()
            && properties.value(QStringLiteral("TriggerAction")).toString() == QStringLiteral("reboot");
        preparedPackages([this, alreadyScheduled](const QStringList &ids) {
            if (ids.isEmpty()) {
                fail(tr("The downloaded updates are no longer available. Check for updates again."));
                return;
            }
            if (!samePackages(ids, m_packageIds)) {
                setPackages(ids);
                setOperation({});
                setState(ReadyToRestart);
                return;
            }
            if (alreadyScheduled) {
                reboot();
                return;
            }
            call(offlineMethod(QStringLiteral("Trigger"), {QStringLiteral("reboot")}), [this](const QDBusMessage &message) {
                const QDBusPendingReply<> reply = message;
                if (reply.isError()) {
                    fail(tr("Could not schedule the updates for the next restart. %1").arg(describeError(reply.error())));
                    return;
                }
                reboot();
            }, true);
        });
    });
}

void Updater::reboot()
{
    setOperation(tr("Restarting"));
    call(loginMethod(QStringLiteral("Reboot"), {true}), [this](const QDBusMessage &message) {
        const QDBusPendingReply<> reply = message;
        if (reply.isError()) {
            fail(tr("The system could not restart. The updates are scheduled for the next restart. %1")
                     .arg(describeError(reply.error())));
        }
    }, true);
}

void Updater::retry()
{
    if (m_state != Error) {
        return;
    }

    switch (m_request) {
    case Request::Check:
    case Request::Restart:
        checkForUpdates();
        break;
    case Request::Download:
        downloadUpdates();
        break;
    }
}

void Updater::startTransaction(Transaction transaction, const QString &name, const QVariantList &arguments)
{
    setProgress(-1);
    m_transaction = transaction;
    m_transactionError.clear();
    call(method(packageKit, packageKitPath, packageKit, QStringLiteral("CreateTransaction")),
         [this, name, arguments](const QDBusMessage &message) {
             const QDBusPendingReply<QDBusObjectPath> reply = message;
             if (reply.isError()) {
                 fail(tr("Could not start the system update service. %1").arg(describeError(reply.error())));
                 return;
             }

             const auto path = reply.value().path();
             m_transactionPath = path;
             const bool subscribed =
                 m_connection.connect(packageKit, path, transactionInterface, QStringLiteral("Package"), this,
                                      SLOT(transactionPackage(uint,QString,QString,QDBusMessage)))
                 && m_connection.connect(packageKit, path, transactionInterface, QStringLiteral("ErrorCode"), this,
                                         SLOT(transactionError(uint,QString,QDBusMessage)))
                 && m_connection.connect(packageKit, path, transactionInterface, QStringLiteral("Finished"), this,
                                         SLOT(transactionFinished(uint,uint,QDBusMessage)))
                 && m_connection.connect(packageKit, path, propertiesInterface, QStringLiteral("PropertiesChanged"), this,
                                         SLOT(transactionPropertiesChanged(QString,QVariantMap,QStringList,QDBusMessage)));
             if (!subscribed) {
                 fail(tr("Could not follow the system update service."));
                 return;
             }

             const QStringList hints{QStringLiteral("interactive=true")};
             call(method(packageKit, path, transactionInterface, QStringLiteral("SetHints"), {hints}),
                  [this, path, name, arguments](const QDBusMessage &hintMessage) {
                      const QDBusPendingReply<> hintReply = hintMessage;
                      if (hintReply.isError()) {
                          fail(tr("Could not configure the update request. %1").arg(describeError(hintReply.error())));
                          return;
                      }
                      call(method(packageKit, path, transactionInterface, name, arguments), [this, path](const QDBusMessage &result) {
                          const QDBusPendingReply<> transactionReply = result;
                          if (m_transactionPath == path && transactionReply.isError()) {
                              fail(tr("PackageKit could not continue. %1").arg(describeError(transactionReply.error())));
                          }
                      });
                  });
         });
}

void Updater::disconnectTransaction()
{
    const auto path = std::exchange(m_transactionPath, {});
    m_transaction = Transaction::None;
    if (path.isEmpty()) {
        return;
    }

    m_connection.disconnect(packageKit, path, transactionInterface, QStringLiteral("Package"), this,
                            SLOT(transactionPackage(uint,QString,QString,QDBusMessage)));
    m_connection.disconnect(packageKit, path, transactionInterface, QStringLiteral("ErrorCode"), this,
                            SLOT(transactionError(uint,QString,QDBusMessage)));
    m_connection.disconnect(packageKit, path, transactionInterface, QStringLiteral("Finished"), this,
                            SLOT(transactionFinished(uint,uint,QDBusMessage)));
    m_connection.disconnect(packageKit, path, propertiesInterface, QStringLiteral("PropertiesChanged"), this,
                            SLOT(transactionPropertiesChanged(QString,QVariantMap,QStringList,QDBusMessage)));
}

void Updater::transactionPackage(uint info, const QString &id, const QString &, const QDBusMessage &message)
{
    if (message.path() != m_transactionPath || m_transaction != Transaction::List) {
        return;
    }
    if (info == packageBlocked) {
        m_blockedUpdates = true;
    } else {
        m_updates.append(id);
    }
}

void Updater::transactionError(uint, const QString &details, const QDBusMessage &message)
{
    if (message.path() == m_transactionPath) {
        m_transactionError = details.simplified();
    }
}

void Updater::transactionPropertiesChanged(const QString &interface, const QVariantMap &changed,
                                           const QStringList &, const QDBusMessage &message)
{
    if (message.path() != m_transactionPath || interface != transactionInterface) {
        return;
    }
    const auto percentage = changed.constFind(QStringLiteral("Percentage"));
    if (percentage != changed.constEnd()) {
        const uint value = percentage->toUInt();
        setProgress(value <= 100 ? int(value) : -1);
    }
}

QString Updater::transactionFailure(uint exitCode) const
{
    if (!m_transactionError.isEmpty()) {
        return m_transactionError;
    }
    switch (exitCode) {
    case 3: // PK_EXIT_ENUM_CANCELLED
        return tr("The update request was canceled.");
    case 4: // PK_EXIT_ENUM_KEY_REQUIRED
    case 8: // PK_EXIT_ENUM_NEED_UNTRUSTED
        return tr("The update needs a trusted software signing key before it can continue.");
    case 5: // PK_EXIT_ENUM_EULA_REQUIRED
        return tr("The update needs a software license agreement before it can continue.");
    default:
        return tr("The system update service could not complete the request.");
    }
}

void Updater::transactionFinished(uint exitCode, uint, const QDBusMessage &message)
{
    if (message.path() != m_transactionPath) {
        return;
    }

    const auto transaction = m_transaction;
    disconnectTransaction();
    if (exitCode != succeeded) {
        fail(transactionFailure(exitCode));
        return;
    }

    switch (transaction) {
    case Transaction::Refresh:
        m_updates.clear();
        m_blockedUpdates = false;
        setOperation(tr("Checking installed packages"));
        startTransaction(Transaction::List, QStringLiteral("GetUpdates"), {QVariant::fromValue(noPackageFilter)});
        break;
    case Transaction::List:
        if (m_updates.isEmpty() && m_blockedUpdates) {
            fail(tr("PackageKit reports that the available updates are blocked."));
            break;
        }
        setPackages(std::exchange(m_updates, {}));
        setProgress(-1);
        setOperation({});
        setState(m_packageIds.isEmpty() ? UpToDate : UpdatesAvailable);
        break;
    case Transaction::Download:
        verifyPreparedUpdates();
        break;
    case Transaction::None:
        break;
    }
}
