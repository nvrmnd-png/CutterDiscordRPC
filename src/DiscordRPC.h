#pragma once

#include "CutterState.h"

#include <QByteArray>
#include <QElapsedTimer>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QThread>

class QLocalSocket;
class QTimer;

struct Config;

class DiscordRpcWorker : public QObject
{
    Q_OBJECT

public:
    explicit DiscordRpcWorker(QObject *parent = nullptr);

public slots:
    void initialize(int updateIntervalSeconds, qint64 sessionStart);
    void setUpdateInterval(int seconds);
    void submit(const PresenceText &text);
    void clearPresence();
    void shutdown();

signals:
    void connectionStateChanged(bool connected, const QString &detail);

private slots:
    void attemptConnection();
    void onConnected();
    void onDisconnected();
    void onReadyRead();
    void onSocketError();
    void flushPending();

private:
    void scheduleReconnect();
    void sendHandshake();
    void sendActivity(const PresenceText &text);
    void writeFrame(quint32 opcode, const QByteArray &payload);
    void processFrames();
    void handleFrame(quint32 opcode, const QByteArray &payload);
    QStringList candidateSocketPaths() const;

    QLocalSocket *m_socket = nullptr;
    QTimer *m_reconnectTimer = nullptr;
    QTimer *m_throttleTimer = nullptr;

    int m_updateInterval = 15;
    qint64 m_sessionStart = 0;

    QByteArray m_rx;
    bool m_handshakeDone = false;
    int m_reconnectDelayMs = 5000;

    PresenceText m_pending;
    bool m_hasPending = false;
    PresenceText m_lastSent;
    bool m_hasLastSent = false;
    QElapsedTimer m_sinceLastSend;
};

class DiscordRPC : public QObject
{
    Q_OBJECT

public:
    explicit DiscordRPC(QObject *parent = nullptr);
    ~DiscordRPC() override;

    void start(const Config &config, qint64 sessionStart);
    void applyConfig(const Config &config);
    void stop();

    void update(const PresenceText &text);
    void clear();

    bool isRunning() const { return m_worker != nullptr; }
    bool isConnected() const { return m_connected; }
    QString statusDetail() const { return m_detail; }

signals:
    void connectionStateChanged(bool connected, const QString &detail);

private:
    QThread m_thread;
    DiscordRpcWorker *m_worker = nullptr;
    bool m_connected = false;
    QString m_detail;
};
