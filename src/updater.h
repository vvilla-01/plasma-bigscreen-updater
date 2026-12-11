// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QDBusConnection>
#include <QObject>
#include <QStringList>
#include <QVariantMap>

#include <functional>

class QDBusMessage;

class Updater : public QObject
{
    Q_OBJECT
    Q_PROPERTY(State state READ state NOTIFY stateChanged)
    Q_PROPERTY(int updateCount READ updateCount NOTIFY packagesChanged)
    Q_PROPERTY(int progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(QStringList packages READ packages NOTIFY packagesChanged)
    Q_PROPERTY(QString operation READ operation NOTIFY operationChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)

public:
    enum State {
        Idle,
        Checking,
        UpToDate,
        UpdatesAvailable,
        Downloading,
        ReadyToRestart,
        Restarting,
        Error,
    };
    Q_ENUM(State)

    explicit Updater(QObject *parent = nullptr);
    explicit Updater(const QDBusConnection &connection, QObject *parent = nullptr);

    State state() const;
    int updateCount() const;
    int progress() const;
    QStringList packages() const;
    QString operation() const;
    QString error() const;

    Q_INVOKABLE void checkForUpdates();
    Q_INVOKABLE void downloadUpdates();
    Q_INVOKABLE void restartAndInstall();
    Q_INVOKABLE void retry();

Q_SIGNALS:
    void stateChanged();
    void progressChanged();
    void packagesChanged();
    void operationChanged();
    void errorChanged();

private Q_SLOTS:
    void transactionPackage(uint info, const QString &id, const QString &summary, const QDBusMessage &message);
    void transactionError(uint code, const QString &details, const QDBusMessage &message);
    void transactionFinished(uint exitCode, uint runtime, const QDBusMessage &message);
    void transactionPropertiesChanged(const QString &interface,
                                      const QVariantMap &changed,
                                      const QStringList &invalidated,
                                      const QDBusMessage &message);

private:
    enum class Request { Check, Download, Restart };
    enum class Transaction { None, Refresh, List, Download };
    using ReplyHandler = std::function<void(const QDBusMessage &)>;
    using OfflineHandler = std::function<void(const QVariantMap &)>;
    using PreparedHandler = std::function<void(const QStringList &)>;

    bool busy() const;
    void begin(Request request, State state, const QString &operation);
    void fail(const QString &message);
    void setState(State state);
    void setOperation(const QString &operation);
    void setProgress(int progress);
    void setPackages(QStringList ids);

    void call(QDBusMessage message, ReplyHandler handler, bool interactive = false);
    void offlineProperties(OfflineHandler handler);
    void preparedPackages(PreparedHandler handler);
    void checkOfflineResult();
    void checkPreparedUpdates();
    void verifyPreparedUpdates();
    bool hasConflictingUpdate(const QVariantMap &properties);
    void prepareRestart();
    void reboot();

    void startTransaction(Transaction transaction, const QString &method, const QVariantList &arguments);
    void disconnectTransaction();
    QString transactionFailure(uint exitCode) const;

    QDBusConnection m_connection;
    State m_state = Idle;
    Request m_request = Request::Check;
    Transaction m_transaction = Transaction::None;
    int m_progress = -1;
    quint64 m_requestId = 0;
    QString m_operation;
    QString m_error;
    QString m_transactionPath;
    QString m_transactionError;
    QStringList m_packageIds;
    QStringList m_packageNames;
    QStringList m_updates;
    bool m_checkedOfflineResult = false;
    bool m_refreshAfterFailure = false;
    bool m_blockedUpdates = false;
};
