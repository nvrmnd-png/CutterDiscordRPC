#include "Config.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTimer>

Q_LOGGING_CATEGORY(rpcLog, "cutter.discordrpc")

namespace {

constexpr const char *kFileName = "discord_rpc.json";
constexpr int kWatcherDebounceMs = 300;

QString addressTypeToString(AddressType type)
{
    return type == AddressType::FunctionStart ? QStringLiteral("function_start")
                                              : QStringLiteral("cursor");
}

AddressType addressTypeFromString(const QString &value, AddressType fallback)
{
    if (value == QLatin1String("function_start")) {
        return AddressType::FunctionStart;
    }
    if (value == QLatin1String("cursor")) {
        return AddressType::Cursor;
    }
    return fallback;
}

QJsonObject toJson(const Config &config)
{
    QJsonObject obj;
    obj.insert(QStringLiteral("update_interval"), config.updateInterval);
    obj.insert(QStringLiteral("enabled"), config.enabled);
    obj.insert(QStringLiteral("show_filename"), config.showFilename);
    obj.insert(QStringLiteral("show_function"), config.showFunction);
    obj.insert(QStringLiteral("show_address"), config.showAddress);
    obj.insert(QStringLiteral("show_time"), config.showTime);
    obj.insert(QStringLiteral("show_arch"), config.showArch);
    obj.insert(QStringLiteral("address_type"), addressTypeToString(config.addressType));
    return obj;
}

}

bool Config::operator==(const Config &other) const
{
    return updateInterval == other.updateInterval && enabled == other.enabled
            && showFilename == other.showFilename && showFunction == other.showFunction
            && showAddress == other.showAddress && showTime == other.showTime
            && showArch == other.showArch && addressType == other.addressType;
}

ConfigStore::ConfigStore(QObject *parent) : QObject(parent)
{
    m_debounce = new QTimer(this);
    m_debounce->setSingleShot(true);
    m_debounce->setInterval(kWatcherDebounceMs);
    connect(m_debounce, &QTimer::timeout, this, &ConfigStore::load);

    m_watcher = new QFileSystemWatcher(this);
    connect(m_watcher, &QFileSystemWatcher::fileChanged, m_debounce,
            QOverload<>::of(&QTimer::start));
    connect(m_watcher, &QFileSystemWatcher::directoryChanged, m_debounce,
            QOverload<>::of(&QTimer::start));
}

QString ConfigStore::directoryPath()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    return dir.isEmpty() ? QDir::homePath() + QStringLiteral("/.cutter") : dir;
}

QString ConfigStore::filePath()
{
    return directoryPath() + QLatin1Char('/') + QLatin1String(kFileName);
}

void ConfigStore::rewatch()
{
    const QStringList watched = m_watcher->files() + m_watcher->directories();
    if (!watched.isEmpty()) {
        m_watcher->removePaths(watched);
    }
    if (QFileInfo::exists(directoryPath())) {
        m_watcher->addPath(directoryPath());
    }
    if (QFileInfo::exists(filePath())) {
        m_watcher->addPath(filePath());
    }
}

void ConfigStore::load()
{
    const Config previous = m_config;
    Config loaded;

    QFile file(filePath());
    if (!file.exists()) {
        save(loaded);
    } else if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        RPC_WARN(QStringLiteral("Cannot read %1 (%2), using defaults")
                         .arg(filePath(), file.errorString()));
    } else {
        QJsonParseError error {};
        const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &error);
        if (error.error != QJsonParseError::NoError || !doc.isObject()) {
            RPC_WARN(QStringLiteral("Invalid JSON in %1 at offset %2 (%3), using defaults")
                             .arg(filePath())
                             .arg(error.offset)
                             .arg(error.errorString()));
        } else {
            const QJsonObject obj = doc.object();
            loaded.updateInterval =
                    obj.value(QStringLiteral("update_interval")).toInt(loaded.updateInterval);
            loaded.enabled = obj.value(QStringLiteral("enabled")).toBool(loaded.enabled);
            loaded.showFilename =
                    obj.value(QStringLiteral("show_filename")).toBool(loaded.showFilename);
            loaded.showFunction =
                    obj.value(QStringLiteral("show_function")).toBool(loaded.showFunction);
            loaded.showAddress =
                    obj.value(QStringLiteral("show_address")).toBool(loaded.showAddress);
            loaded.showTime = obj.value(QStringLiteral("show_time")).toBool(loaded.showTime);
            loaded.showArch = obj.value(QStringLiteral("show_arch")).toBool(loaded.showArch);
            loaded.addressType = addressTypeFromString(
                    obj.value(QStringLiteral("address_type")).toString(), loaded.addressType);
        }
    }

    loaded.updateInterval =
            qBound(Config::kMinUpdateInterval, loaded.updateInterval, Config::kMaxUpdateInterval);

    m_config = loaded;
    rewatch();

    if (m_config != previous) {
        emit configChanged(m_config);
    }
}

bool ConfigStore::save(const Config &config)
{
    if (!QDir().mkpath(directoryPath())) {
        RPC_WARN(QStringLiteral("Cannot create %1").arg(directoryPath()));
        return false;
    }

    QSaveFile out(filePath());
    if (!out.open(QIODevice::WriteOnly | QIODevice::Text)) {
        RPC_WARN(QStringLiteral("Cannot write %1: %2").arg(filePath(), out.errorString()));
        return false;
    }
    out.write(QJsonDocument(toJson(config)).toJson(QJsonDocument::Indented));
    if (!out.commit()) {
        RPC_WARN(QStringLiteral("Cannot commit %1: %2").arg(filePath(), out.errorString()));
        return false;
    }
    return true;
}
