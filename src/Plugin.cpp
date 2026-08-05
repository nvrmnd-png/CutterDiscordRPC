#include "Plugin.h"

#include "OptionsDialog.h"

#if __has_include(<core/Cutter.h>)
#    include <core/Cutter.h>
#else
#    include <Cutter.h>
#endif

#if __has_include(<core/MainWindow.h>)
#    include <core/MainWindow.h>
#else
#    include <MainWindow.h>
#endif

#include <QAction>
#include <QDateTime>
#include <QMenu>
#include <QMessageBox>
#include <QSignalBlocker>
#include <QTimer>

namespace {

constexpr int kDebounceMs = 750;
constexpr int kPollMs = 2000;

}

DiscordRPCPlugin::~DiscordRPCPlugin()
{
    if (m_rpc != nullptr) {
        m_rpc->stop();
    }
}

QString DiscordRPCPlugin::getName() const
{
    return QStringLiteral("Discord Rich Presence");
}

QString DiscordRPCPlugin::getAuthor() const
{
    return QStringLiteral("CutterDiscordRPC contributors");
}

QString DiscordRPCPlugin::getDescription() const
{
    return QStringLiteral("Shows the binary, function and address you are working on "
                          "as a Discord Rich Presence status.");
}

QString DiscordRPCPlugin::getVersion() const
{
#ifdef CUTTER_DISCORD_RPC_VERSION
    return QStringLiteral(CUTTER_DISCORD_RPC_VERSION);
#else
    return QStringLiteral("1.0.0");
#endif
}

void DiscordRPCPlugin::setupPlugin()
{
    m_sessionStart = QDateTime::currentSecsSinceEpoch();

    m_configStore = new ConfigStore(this);
    m_configStore->load();
    connect(m_configStore, &ConfigStore::configChanged, this, &DiscordRPCPlugin::onConfigChanged);

    m_rpc = new DiscordRPC(this);

    m_debounce = new QTimer(this);
    m_debounce->setSingleShot(true);
    m_debounce->setInterval(kDebounceMs);
    connect(m_debounce, &QTimer::timeout, this, &DiscordRPCPlugin::refreshPresence);

    m_poll = new QTimer(this);
    m_poll->setInterval(kPollMs);
    connect(m_poll, &QTimer::timeout, this, &DiscordRPCPlugin::markDirty);

    CutterCore *core = Core();
    connect(core, &CutterCore::seekChanged, this, &DiscordRPCPlugin::markDirty);
    connect(core, &CutterCore::refreshAll, this, &DiscordRPCPlugin::markDirty);
    connect(core, &CutterCore::functionsChanged, this, &DiscordRPCPlugin::markDirty);
    connect(core, &CutterCore::functionRenamed, this, &DiscordRPCPlugin::markDirty);
    connect(core, &CutterCore::debugTaskStateChanged, this, &DiscordRPCPlugin::markDirty);
    connect(core, &CutterCore::debugProcessFinished, this, &DiscordRPCPlugin::markDirty);

    RPC_INFO(QStringLiteral("Discord Rich Presence %1 starting, configuration at %2")
                     .arg(getVersion(), ConfigStore::filePath()));

    applyEnabledState();
}

void DiscordRPCPlugin::setupInterface(MainWindow *main)
{
    m_mainWindow = main;
    if (main == nullptr) {
        return;
    }

    QMenu *plugins = main->getMenuByType(MainWindow::MenuType::Plugins);
    if (plugins == nullptr) {
        RPC_WARN(QStringLiteral("No Plugins menu available, the plugin runs without a menu"));
        return;
    }

    QMenu *menu = plugins->addMenu(QStringLiteral("Discord Rich Presence"));

    m_enabledAction = menu->addAction(QStringLiteral("Enabled"));
    m_enabledAction->setCheckable(true);
    m_enabledAction->setChecked(m_configStore->config().enabled);
    connect(m_enabledAction, &QAction::toggled, this, &DiscordRPCPlugin::onToggleEnabled);

    connect(menu->addAction(QStringLiteral("Options…")), &QAction::triggered, this,
            &DiscordRPCPlugin::onShowOptions);
}

void DiscordRPCPlugin::markDirty()
{
    if (m_debounce != nullptr && !m_debounce->isActive()) {
        m_debounce->start();
    }
}

void DiscordRPCPlugin::refreshPresence()
{
    const Config &config = m_configStore->config();
    if (!config.enabled || !m_rpc->isRunning()) {
        return;
    }

    const PresenceText text = CutterState::render(CutterState::capture(), config);
    if (text == m_lastRendered) {
        return;
    }
    m_lastRendered = text;
    m_rpc->update(text);
}

void DiscordRPCPlugin::applyEnabledState()
{
    const Config &config = m_configStore->config();

    if (!config.enabled) {
        m_rpc->stop();
        m_poll->stop();
        m_debounce->stop();
        return;
    }

    if (m_rpc->isRunning()) {
        m_rpc->applyConfig(config);
    } else {
        m_rpc->start(config, m_sessionStart);
    }
    m_lastRendered = PresenceText();
    m_poll->start();
    markDirty();
}

void DiscordRPCPlugin::onConfigChanged(const Config &config)
{
    RPC_INFO(QStringLiteral("Configuration reloaded (enabled=%1, interval=%2s)")
                     .arg(config.enabled ? QStringLiteral("true") : QStringLiteral("false"))
                     .arg(config.updateInterval));

    if (m_enabledAction != nullptr && m_enabledAction->isChecked() != config.enabled) {
        QSignalBlocker blocker(m_enabledAction);
        m_enabledAction->setChecked(config.enabled);
    }
    applyEnabledState();
}

void DiscordRPCPlugin::onToggleEnabled(bool enabled)
{
    Config config = m_configStore->config();
    config.enabled = enabled;
    m_configStore->save(config);
    m_configStore->load();
}

void DiscordRPCPlugin::onShowOptions()
{
    OptionsDialog dialog(m_configStore->config(), m_rpc->statusDetail(), m_mainWindow);
    connect(m_rpc, &DiscordRPC::connectionStateChanged, &dialog,
            [&dialog](bool, const QString &detail) { dialog.setStatus(detail); });

    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    if (!m_configStore->save(dialog.result())) {
        QMessageBox::warning(m_mainWindow, getName(),
                             QStringLiteral("Could not write the configuration to:\n%1")
                                     .arg(ConfigStore::filePath()));
        return;
    }
    m_configStore->load();
}
