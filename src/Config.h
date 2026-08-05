#pragma once

#include <QLoggingCategory>
#include <QObject>
#include <QString>

class QFileSystemWatcher;
class QTimer;

Q_DECLARE_LOGGING_CATEGORY(rpcLog)

#define RPC_DEBUG(message) qCDebug(rpcLog, "%s", qUtf8Printable(message))
#define RPC_INFO(message) qCInfo(rpcLog, "%s", qUtf8Printable(message))
#define RPC_WARN(message) qCWarning(rpcLog, "%s", qUtf8Printable(message))

namespace DiscordApp {
constexpr const char *kClientId = "1534220417135280200";
constexpr const char *kLargeImage = "https://cutter.re/assets/images/favicon.png";
}

enum class AddressType { Cursor, FunctionStart };

struct Config
{
    int updateInterval = 15;
    bool enabled = true;
    bool showFilename = true;
    bool showFunction = true;
    bool showAddress = true;
    bool showTime = true;
    bool showArch = true;
    AddressType addressType = AddressType::Cursor;

    static constexpr int kMinUpdateInterval = 15;
    static constexpr int kMaxUpdateInterval = 3600;

    bool operator==(const Config &other) const;
    bool operator!=(const Config &other) const { return !(*this == other); }
};

class ConfigStore : public QObject
{
    Q_OBJECT

public:
    explicit ConfigStore(QObject *parent = nullptr);

    static QString directoryPath();
    static QString filePath();

    const Config &config() const { return m_config; }

    void load();
    bool save(const Config &config);

signals:
    void configChanged(const Config &config);

private:
    void rewatch();

    Config m_config;
    QFileSystemWatcher *m_watcher = nullptr;
    QTimer *m_debounce = nullptr;
};
