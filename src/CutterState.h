#pragma once

#include <QMetaType>
#include <QString>

struct Config;

struct PresenceState
{
    QString binaryName;
    QString functionName;
    QString flagName;
    quint64 address = 0;
    quint64 functionStart = 0;
    bool insideFunction = false;
    QString arch;
    int bits = 0;
    QString binFormat;
    bool debugging = false;
    bool emulating = false;
    int functionCount = 0;
    bool fileOpen = false;
};

struct PresenceText
{
    QString details;
    QString state;
    QString largeText;
    QString smallImage;
    QString smallText;
    bool showElapsed = true;

    bool operator==(const PresenceText &other) const;
    bool operator!=(const PresenceText &other) const { return !(*this == other); }
};

Q_DECLARE_METATYPE(PresenceText)

namespace CutterState {

PresenceState capture();

PresenceText render(const PresenceState &state, const Config &config);

QString architectureLabel(const QString &arch, int bits);

QString architectureAssetKey(const QString &arch, int bits);

}
