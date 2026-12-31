#include "CutterState.h"
#include "rz_analysis.h"

#include "Config.h"

#if __has_include(<core/Cutter.h>)
#    include <core/Cutter.h>
#else
#    include <Cutter.h>
#endif

#if __has_include(<rz_core.h>)
#    include <rz_core.h>
#endif

#include <QFileInfo>
#include <QStringList>

namespace {

constexpr int kMaxFieldChars = 128;

QString clampField(QString value)
{
    value = value.simplified();
    if (value.isEmpty()) {
        return QString();
    }
    if (value.size() > kMaxFieldChars) {
        value = value.left(kMaxFieldChars - 1) + QChar(0x2026);
    }
    if (value.size() < 2) {
        value.append(QChar(0x2002));
    }
    return value;
}

QString formatAddress(quint64 address)
{
    return QStringLiteral("0x") + QString::number(address, 16).toUpper();
}

QString binFormatLabel(const QString &rclass)
{
    const QString value = rclass.toLower();
    if (value.startsWith(QLatin1String("pe"))) {
        return QStringLiteral("PE");
    }
    if (value.startsWith(QLatin1String("elf"))) {
        return QStringLiteral("ELF");
    }
    if (value.startsWith(QLatin1String("mach"))) {
        return QStringLiteral("Mach-O");
    }
    return value.isEmpty() ? QString() : rclass.toUpper();
}

}

bool PresenceText::operator==(const PresenceText &other) const
{
    return details == other.details && state == other.state && largeText == other.largeText
            && smallImage == other.smallImage && smallText == other.smallText
            && showElapsed == other.showElapsed;
}

PresenceState CutterState::capture()
{
    PresenceState state;

    CutterCore *cutter = Core();
    if (cutter == nullptr) {
        return state;
    }

    state.address = static_cast<quint64>(cutter->getOffset());
    state.debugging = cutter->currentlyDebugging;
    state.emulating = cutter->currentlyEmulating;
    const QString configuredPath = cutter->getConfig(QStringLiteral("file.path"));

    {
        RzCoreLocked core(cutter);
        RzCore *rz = core;
        if (rz == nullptr) {
            return state;
        }

        if (rz->bin != nullptr) {
            if (RzBinFile *file = rz_bin_cur(rz->bin)) {
                if (file->file != nullptr) {
                    state.binaryName = QFileInfo(QString::fromUtf8(file->file)).fileName();
                }
            }
            if (RzBinObject *object = rz_bin_cur_object(rz->bin)) {
                if (const RzBinInfo *info = rz_bin_object_get_info(object)) {
                    if (info->arch != nullptr) {
                        state.arch = QString::fromUtf8(info->arch);
                    }
                    state.bits = info->bits;
                    if (info->rclass != nullptr) {
                        state.binFormat = QString::fromUtf8(info->rclass);
                    }
                }
            }
        }

        if (rz->analysis != nullptr) {
            if (RzAnalysisFunction *function =
                        rz_analysis_get_fcn_in(rz->analysis, state.address, 0)) {
                state.insideFunction = true;
                state.functionStart = function->addr;
                if (function->name != nullptr) {
                    state.functionName = QString::fromUtf8(function->name);
                }
            }
            RzList *fcns = rz_analysis_function_list(rz->analysis);
            if (fcns != nullptr) {
                state.functionCount = static_cast<int>(rz_list_length(fcns));
            }
        }

        if (state.functionName.isEmpty() && rz->flags != nullptr) {
            if (const RzFlagItem *flag = rz_flag_get_at(rz->flags, state.address, true)) {
                if (flag->name != nullptr) {
                    state.flagName = QString::fromUtf8(flag->name);
                }
            }
        }
    }

    if (state.binaryName.isEmpty() && !configuredPath.isEmpty()) {
        state.binaryName = QFileInfo(configuredPath).fileName();
    }
    if (state.arch.isEmpty()) {
        state.arch = cutter->getConfig(QStringLiteral("asm.arch"));
    }
    if (state.bits <= 0) {
        state.bits = cutter->getConfigi(QStringLiteral("asm.bits"));
    }

    state.fileOpen = !state.binaryName.isEmpty();
    return state;
}

QString CutterState::architectureLabel(const QString &arch, int bits)
{
    const QString id = arch.toLower();
    if (id.isEmpty()) {
        return QString();
    }
    if (id == QLatin1String("x86")) {
        if (bits == 64) {
            return QStringLiteral("x86-64");
        }
        if (bits == 16) {
            return QStringLiteral("x86-16");
        }
        return QStringLiteral("x86");
    }
    if (id == QLatin1String("arm")) {
        return bits == 64 ? QStringLiteral("AArch64") : QStringLiteral("ARM");
    }
    if (id == QLatin1String("mips")) {
        return bits == 64 ? QStringLiteral("MIPS64") : QStringLiteral("MIPS");
    }
    if (id == QLatin1String("ppc")) {
        return bits == 64 ? QStringLiteral("PowerPC64") : QStringLiteral("PowerPC");
    }
    if (id == QLatin1String("riscv")) {
        return bits > 0 ? QStringLiteral("RISC-V %1").arg(bits) : QStringLiteral("RISC-V");
    }
    if (id == QLatin1String("sparc")) {
        return QStringLiteral("SPARC");
    }
    if (id == QLatin1String("avr")) {
        return QStringLiteral("AVR");
    }
    if (id == QLatin1String("wasm")) {
        return QStringLiteral("WebAssembly");
    }
    return bits > 0 ? QStringLiteral("%1-%2").arg(arch.toUpper()).arg(bits) : arch.toUpper();
}

QString CutterState::architectureAssetKey(const QString &arch, int bits)
{
    const QString id = arch.toLower();
    if (id == QLatin1String("x86")) {
        return bits == 64 ? QStringLiteral("arch_x86_64") : QStringLiteral("arch_x86");
    }
    if (id == QLatin1String("arm")) {
        return bits == 64 ? QStringLiteral("arch_arm64") : QStringLiteral("arch_arm");
    }
    if (id == QLatin1String("mips")) {
        return QStringLiteral("arch_mips");
    }
    if (id == QLatin1String("ppc")) {
        return QStringLiteral("arch_ppc");
    }
    if (id == QLatin1String("riscv")) {
        return QStringLiteral("arch_riscv");
    }
    return QStringLiteral("arch_unknown");
}

PresenceText CutterState::render(const PresenceState &state, const Config &config)
{
    PresenceText text;
    text.showElapsed = config.showTime;

    if (!state.fileOpen) {
        text.details = clampField(QStringLiteral("Idle in Cutter"));
        text.state = clampField(QStringLiteral("No file open"));
        text.largeText = clampField(QStringLiteral("Cutter"));
        return text;
    }

    text.details = clampField(config.showFilename ? state.binaryName : QStringLiteral("a binary"));

    QString verb;
    if (state.debugging) {
        verb = QStringLiteral("Debugging");
    } else if (state.emulating) {
        verb = QStringLiteral("Emulating");
    } else if (state.functionCount == 0) {
        verb = QStringLiteral("Analyzing");
    } else {
        verb = QStringLiteral("Reversing");
    }

    QString subject;
    if (config.showFunction) {
        subject = state.functionName.isEmpty() ? state.flagName : state.functionName;
    }

    const quint64 shown = (config.addressType == AddressType::FunctionStart && state.insideFunction)
            ? state.functionStart
            : state.address;
    const QString address = config.showAddress ? formatAddress(shown) : QString();

    if (!subject.isEmpty() && !address.isEmpty()) {
        text.state = QStringLiteral("%1 %2 ( %3 )").arg(verb, subject, address);
    } else if (!subject.isEmpty()) {
        text.state = QStringLiteral("%1 %2").arg(verb, subject);
    } else if (!address.isEmpty()) {
        text.state = QStringLiteral("%1 %2").arg(verb, address);
    } else {
        text.state = verb;
    }
    text.state = clampField(text.state);

    QStringList largeParts;
    if (config.showArch) {
        const QString arch = architectureLabel(state.arch, state.bits);
        if (!arch.isEmpty()) {
            largeParts << arch;
        }
        const QString format = binFormatLabel(state.binFormat);
        if (!format.isEmpty()) {
            largeParts << format;
        }
    }
    if (state.functionCount > 0) {
        largeParts << QStringLiteral("%1 functions").arg(state.functionCount);
    }
    text.largeText = clampField(largeParts.isEmpty() ? QStringLiteral("Cutter")
                                                     : largeParts.join(QStringLiteral(" · ")));

    if (state.debugging) {
        text.smallImage = QStringLiteral("state_debugging");
        text.smallText = clampField(QStringLiteral("Debugger attached"));
    } else if (state.emulating) {
        text.smallImage = QStringLiteral("state_emulating");
        text.smallText = clampField(QStringLiteral("Emulation running"));
    } else if (config.showArch && !state.arch.isEmpty()) {
        text.smallImage = architectureAssetKey(state.arch, state.bits);
        text.smallText = clampField(architectureLabel(state.arch, state.bits));
    }

    return text;
}
