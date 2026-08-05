#include "DiscordRPC.h"

#include "Config.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QLocalSocket>
#include <QMetaObject>
#include <QTimer>
#include <QUuid>
#include <QtEndian>

namespace {

constexpr quint32 kOpHandshake = 0;
constexpr quint32 kOpFrame = 1;
constexpr quint32 kOpClose = 2;
constexpr quint32 kOpPing = 3;
constexpr quint32 kOpPong = 4;

constexpr int kFrameHeaderBytes = 8;
constexpr quint32 kMaxFrameBytes = 64 * 1024;

constexpr int kSocketCandidates = 10;
constexpr int kConnectTimeoutMs = 150;
constexpr int kInitialReconnectMs = 5000;
constexpr int kMaxReconnectMs = 60000;

QString newNonce()
{
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}

}

DiscordRpcWorker::DiscordRpcWorker(QObject *parent) : QObject(parent) { }

void DiscordRpcWorker::initialize(int updateIntervalSeconds, qint64 sessionStart)
{
    m_updateInterval = updateIntervalSeconds;
    m_sessionStart = sessionStart;
    m_reconnectDelayMs = kInitialReconnectMs;

    m_socket = new QLocalSocket(this);
    connect(m_socket, &QLocalSocket::connected, this, &DiscordRpcWorker::onConnected);
    connect(m_socket, &QLocalSocket::disconnected, this, &DiscordRpcWorker::onDisconnected);
    connect(m_socket, &QLocalSocket::readyRead, this, &DiscordRpcWorker::onReadyRead);
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
    connect(m_socket, &QLocalSocket::errorOccurred, this, &DiscordRpcWorker::onSocketError);
#else
    connect(m_socket, QOverload<QLocalSocket::LocalSocketError>::of(&QLocalSocket::error), this,
            &DiscordRpcWorker::onSocketError);
#endif

    m_reconnectTimer = new QTimer(this);
    m_reconnectTimer->setSingleShot(true);
    connect(m_reconnectTimer, &QTimer::timeout, this, &DiscordRpcWorker::attemptConnection);

    m_throttleTimer = new QTimer(this);
    m_throttleTimer->setSingleShot(true);
    connect(m_throttleTimer, &QTimer::timeout, this, &DiscordRpcWorker::flushPending);

    attemptConnection();
}

void DiscordRpcWorker::setUpdateInterval(int seconds)
{
    m_updateInterval = seconds;
}

QStringList DiscordRpcWorker::candidateSocketPaths() const
{
    QStringList candidates;

#ifdef Q_OS_WIN
    for (int i = 0; i < kSocketCandidates; ++i) {
        candidates << QStringLiteral("discord-ipc-%1").arg(i);
    }
#else
    QStringList bases;
    const QByteArray runtimeDir = qgetenv("XDG_RUNTIME_DIR");
    if (!runtimeDir.isEmpty()) {
        const QString base = QString::fromLocal8Bit(runtimeDir);
        bases << base;
        bases << base + QStringLiteral("/app/com.discordapp.Discord");
        bases << base + QStringLiteral("/app/com.discordapp.DiscordCanary");
        bases << base + QStringLiteral("/snap.discord");
        bases << base + QStringLiteral("/snap.discord-canary");
    }
    for (const char *var : { "TMPDIR", "TMP", "TEMP" }) {
        const QByteArray value = qgetenv(var);
        if (!value.isEmpty()) {
            bases << QString::fromLocal8Bit(value);
        }
    }
    bases << QStringLiteral("/tmp");
    bases.removeDuplicates();

    for (const QString &base : bases) {
        for (int i = 0; i < kSocketCandidates; ++i) {
            const QString path = QDir(base).filePath(QStringLiteral("discord-ipc-%1").arg(i));
            if (QFile::exists(path)) {
                candidates << path;
            }
        }
    }
#endif

    return candidates;
}

void DiscordRpcWorker::attemptConnection()
{
    if (m_socket == nullptr || m_socket->state() != QLocalSocket::UnconnectedState) {
        return;
    }

    const QStringList candidates = candidateSocketPaths();
    if (candidates.isEmpty()) {
        RPC_DEBUG(QStringLiteral("No Discord IPC socket found, is Discord running?"));
        scheduleReconnect();
        return;
    }

    for (const QString &candidate : candidates) {
        m_socket->connectToServer(candidate);
        if (m_socket->waitForConnected(kConnectTimeoutMs)) {
            RPC_DEBUG(QStringLiteral("Connected to Discord IPC socket %1").arg(candidate));
            return;
        }
        m_socket->abort();
    }

    RPC_DEBUG(QStringLiteral("None of the %1 Discord IPC candidates accepted a connection")
                      .arg(candidates.size()));
    scheduleReconnect();
}

void DiscordRpcWorker::scheduleReconnect()
{
    if (m_reconnectTimer == nullptr) {
        return;
    }
    m_reconnectTimer->start(m_reconnectDelayMs);
    RPC_DEBUG(QStringLiteral("Retrying the Discord connection in %1 ms").arg(m_reconnectDelayMs));
    m_reconnectDelayMs = qMin(m_reconnectDelayMs * 2, kMaxReconnectMs);
}

void DiscordRpcWorker::onConnected()
{
    m_rx.clear();
    m_handshakeDone = false;
    sendHandshake();
}

void DiscordRpcWorker::onDisconnected()
{
    m_handshakeDone = false;
    m_hasLastSent = false;
    m_rx.clear();
    emit connectionStateChanged(false, QStringLiteral("Disconnected from Discord"));
    scheduleReconnect();
}

void DiscordRpcWorker::onSocketError()
{
    if (m_socket == nullptr) {
        return;
    }
    RPC_DEBUG(QStringLiteral("Discord socket error: %1").arg(m_socket->errorString()));
    if (m_socket->state() == QLocalSocket::UnconnectedState && m_reconnectTimer != nullptr
        && !m_reconnectTimer->isActive()) {
        scheduleReconnect();
    }
}

void DiscordRpcWorker::sendHandshake()
{
    QJsonObject payload;
    payload.insert(QStringLiteral("v"), 1);
    payload.insert(QStringLiteral("client_id"), QLatin1String(DiscordApp::kClientId));
    writeFrame(kOpHandshake, QJsonDocument(payload).toJson(QJsonDocument::Compact));
}

void DiscordRpcWorker::writeFrame(quint32 opcode, const QByteArray &payload)
{
    if (m_socket == nullptr || m_socket->state() != QLocalSocket::ConnectedState) {
        return;
    }

    QByteArray header(kFrameHeaderBytes, '\0');
    qToLittleEndian<quint32>(opcode, header.data());
    qToLittleEndian<quint32>(static_cast<quint32>(payload.size()), header.data() + 4);

    m_socket->write(header);
    m_socket->write(payload);
    m_socket->flush();
}

void DiscordRpcWorker::onReadyRead()
{
    if (m_socket == nullptr) {
        return;
    }
    m_rx.append(m_socket->readAll());
    processFrames();
}

void DiscordRpcWorker::processFrames()
{
    while (m_rx.size() >= kFrameHeaderBytes) {
        const uchar *raw = reinterpret_cast<const uchar *>(m_rx.constData());
        const quint32 opcode = qFromLittleEndian<quint32>(raw);
        const quint32 length = qFromLittleEndian<quint32>(raw + 4);

        if (length > kMaxFrameBytes) {
            RPC_WARN(QStringLiteral("Discarding an oversized Discord frame (%1 bytes)").arg(length));
            m_socket->abort();
            return;
        }
        if (static_cast<quint32>(m_rx.size()) < static_cast<quint32>(kFrameHeaderBytes) + length) {
            return;
        }

        const QByteArray payload = m_rx.mid(kFrameHeaderBytes, static_cast<int>(length));
        m_rx.remove(0, kFrameHeaderBytes + static_cast<int>(length));
        handleFrame(opcode, payload);
    }
}

void DiscordRpcWorker::handleFrame(quint32 opcode, const QByteArray &payload)
{
    switch (opcode) {
    case kOpPing:
        writeFrame(kOpPong, payload);
        return;

    case kOpPong:
        return;

    case kOpClose: {
        const QJsonObject obj = QJsonDocument::fromJson(payload).object();
        RPC_WARN(QStringLiteral("Discord closed the connection: %1 (code %2)")
                         .arg(obj.value(QStringLiteral("message"))
                                      .toString(QStringLiteral("no reason given")))
                         .arg(obj.value(QStringLiteral("code")).toInt()));
        if (m_socket != nullptr) {
            m_socket->abort();
        }
        return;
    }

    case kOpFrame:
        break;

    default:
        RPC_DEBUG(QStringLiteral("Ignoring unknown Discord opcode %1").arg(opcode));
        return;
    }

    const QJsonObject obj = QJsonDocument::fromJson(payload).object();
    const QString event = obj.value(QStringLiteral("evt")).toString();

    if (event == QLatin1String("READY")) {
        m_handshakeDone = true;
        m_reconnectDelayMs = kInitialReconnectMs;

        const QString user = obj.value(QStringLiteral("data"))
                                     .toObject()
                                     .value(QStringLiteral("user"))
                                     .toObject()
                                     .value(QStringLiteral("username"))
                                     .toString();
        emit connectionStateChanged(true,
                                    user.isEmpty() ? QStringLiteral("Connected to Discord")
                                                   : QStringLiteral("Connected as %1").arg(user));

        m_hasLastSent = false;
        m_sinceLastSend.invalidate();
        flushPending();
        return;
    }

    if (event == QLatin1String("ERROR")) {
        const QJsonObject data = obj.value(QStringLiteral("data")).toObject();
        RPC_WARN(QStringLiteral("Discord rejected a request: %1 (code %2)")
                         .arg(data.value(QStringLiteral("message")).toString())
                         .arg(data.value(QStringLiteral("code")).toInt()));
    }
}

void DiscordRpcWorker::submit(const PresenceText &text)
{
    if (m_hasLastSent && text == m_lastSent) {
        return;
    }
    m_pending = text;
    m_hasPending = true;
    flushPending();
}

void DiscordRpcWorker::flushPending()
{
    if (!m_hasPending || !m_handshakeDone) {
        return;
    }

    const qint64 intervalMs = static_cast<qint64>(m_updateInterval) * 1000;
    if (m_sinceLastSend.isValid()) {
        const qint64 elapsed = m_sinceLastSend.elapsed();
        if (elapsed < intervalMs) {
            if (!m_throttleTimer->isActive()) {
                m_throttleTimer->start(static_cast<int>(intervalMs - elapsed));
            }
            return;
        }
    }

    m_throttleTimer->stop();
    sendActivity(m_pending);

    m_lastSent = m_pending;
    m_hasLastSent = true;
    m_hasPending = false;
    m_sinceLastSend.restart();
}

void DiscordRpcWorker::sendActivity(const PresenceText &text)
{
    QJsonObject activity;
    if (!text.details.isEmpty()) {
        activity.insert(QStringLiteral("details"), text.details);
    }
    if (!text.state.isEmpty()) {
        activity.insert(QStringLiteral("state"), text.state);
    }

    if (text.showElapsed) {
        QJsonObject timestamps;
        timestamps.insert(QStringLiteral("start"), m_sessionStart);
        activity.insert(QStringLiteral("timestamps"), timestamps);
    }

    QJsonObject assets;
    assets.insert(QStringLiteral("large_image"), QLatin1String(DiscordApp::kLargeImage));
    if (!text.largeText.isEmpty()) {
        assets.insert(QStringLiteral("large_text"), text.largeText);
    }
    if (!text.smallImage.isEmpty()) {
        assets.insert(QStringLiteral("small_image"), text.smallImage);
    }
    if (!text.smallText.isEmpty()) {
        assets.insert(QStringLiteral("small_text"), text.smallText);
    }
    activity.insert(QStringLiteral("assets"), assets);

    QJsonObject args;
    args.insert(QStringLiteral("pid"), static_cast<qint64>(QCoreApplication::applicationPid()));
    args.insert(QStringLiteral("activity"), activity);

    QJsonObject command;
    command.insert(QStringLiteral("cmd"), QStringLiteral("SET_ACTIVITY"));
    command.insert(QStringLiteral("nonce"), newNonce());
    command.insert(QStringLiteral("args"), args);

    writeFrame(kOpFrame, QJsonDocument(command).toJson(QJsonDocument::Compact));
    RPC_DEBUG(QStringLiteral("Presence sent: \"%1\" / \"%2\"").arg(text.details, text.state));
}

void DiscordRpcWorker::clearPresence()
{
    m_hasPending = false;
    m_hasLastSent = false;
    if (m_throttleTimer != nullptr) {
        m_throttleTimer->stop();
    }
    if (!m_handshakeDone) {
        return;
    }

    QJsonObject args;
    args.insert(QStringLiteral("pid"), static_cast<qint64>(QCoreApplication::applicationPid()));
    args.insert(QStringLiteral("activity"), QJsonValue::Null);

    QJsonObject command;
    command.insert(QStringLiteral("cmd"), QStringLiteral("SET_ACTIVITY"));
    command.insert(QStringLiteral("nonce"), newNonce());
    command.insert(QStringLiteral("args"), args);

    writeFrame(kOpFrame, QJsonDocument(command).toJson(QJsonDocument::Compact));
    RPC_DEBUG(QStringLiteral("Presence cleared"));
}

void DiscordRpcWorker::shutdown()
{
    if (m_reconnectTimer != nullptr) {
        m_reconnectTimer->stop();
    }
    if (m_throttleTimer != nullptr) {
        m_throttleTimer->stop();
    }
    if (m_socket == nullptr) {
        return;
    }

    if (m_socket->state() == QLocalSocket::ConnectedState) {
        clearPresence();
        writeFrame(kOpClose, QByteArray("{}"));
        m_socket->flush();
        m_socket->disconnectFromServer();
        if (m_socket->state() != QLocalSocket::UnconnectedState) {
            m_socket->waitForDisconnected(500);
        }
    }
    m_socket->abort();
    m_handshakeDone = false;
}

DiscordRPC::DiscordRPC(QObject *parent) : QObject(parent)
{
    qRegisterMetaType<PresenceText>("PresenceText");
    m_detail = QStringLiteral("Not started");
}

DiscordRPC::~DiscordRPC()
{
    stop();
}

void DiscordRPC::start(const Config &config, qint64 sessionStart)
{
    if (m_worker != nullptr) {
        return;
    }

    m_worker = new DiscordRpcWorker;
    m_worker->moveToThread(&m_thread);
    connect(&m_thread, &QThread::finished, m_worker, &QObject::deleteLater);
    connect(
            m_worker, &DiscordRpcWorker::connectionStateChanged, this,
            [this](bool connected, const QString &detail) {
                m_connected = connected;
                m_detail = detail;
                if (connected) {
                    RPC_INFO(detail);
                } else {
                    RPC_DEBUG(detail);
                }
                emit connectionStateChanged(connected, detail);
            },
            Qt::QueuedConnection);

    m_thread.setObjectName(QStringLiteral("CutterDiscordRPC"));
    m_thread.start();

    QMetaObject::invokeMethod(m_worker, "initialize", Qt::QueuedConnection,
                              Q_ARG(int, config.updateInterval), Q_ARG(qint64, sessionStart));
    m_detail = QStringLiteral("Connecting…");
}

void DiscordRPC::applyConfig(const Config &config)
{
    if (m_worker == nullptr) {
        return;
    }
    QMetaObject::invokeMethod(m_worker, "setUpdateInterval", Qt::QueuedConnection,
                              Q_ARG(int, config.updateInterval));
}

void DiscordRPC::update(const PresenceText &text)
{
    if (m_worker == nullptr) {
        return;
    }
    QMetaObject::invokeMethod(m_worker, "submit", Qt::QueuedConnection, Q_ARG(PresenceText, text));
}

void DiscordRPC::clear()
{
    if (m_worker == nullptr) {
        return;
    }
    QMetaObject::invokeMethod(m_worker, "clearPresence", Qt::QueuedConnection);
}

void DiscordRPC::stop()
{
    if (m_worker == nullptr) {
        return;
    }

    if (m_thread.isRunning()) {
        QMetaObject::invokeMethod(m_worker, "shutdown", Qt::BlockingQueuedConnection);
    }

    m_thread.quit();
    if (!m_thread.wait(2000)) {
        RPC_WARN(QStringLiteral("The Discord RPC thread did not stop in time, terminating it"));
        m_thread.terminate();
        m_thread.wait(500);
    }

    m_worker = nullptr;
    m_connected = false;
    m_detail = QStringLiteral("Stopped");
}
