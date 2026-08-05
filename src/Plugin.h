#pragma once

#if __has_include(<plugins/CutterPlugin.h>)
#    include <plugins/CutterPlugin.h>
#else
#    include <CutterPlugin.h>
#endif

#include "Config.h"
#include "CutterState.h"
#include "DiscordRPC.h"

#include <QObject>
#include <QString>

class QAction;
class QTimer;

class DiscordRPCPlugin : public QObject, public CutterPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "re.rizin.cutter.plugins.CutterPlugin")
    Q_INTERFACES(CutterPlugin)

public:
    ~DiscordRPCPlugin() override;

    void setupPlugin() override;
    void setupInterface(MainWindow *main) override;

    QString getName() const override;
    QString getAuthor() const override;
    QString getDescription() const override;
    QString getVersion() const override;

private slots:
    void markDirty();
    void refreshPresence();

    void onConfigChanged(const Config &config);
    void onToggleEnabled(bool enabled);
    void onShowOptions();

private:
    void applyEnabledState();

    ConfigStore *m_configStore = nullptr;
    DiscordRPC *m_rpc = nullptr;
    QTimer *m_debounce = nullptr;
    QTimer *m_poll = nullptr;
    QAction *m_enabledAction = nullptr;
    MainWindow *m_mainWindow = nullptr;

    qint64 m_sessionStart = 0;
    PresenceText m_lastRendered;
};
