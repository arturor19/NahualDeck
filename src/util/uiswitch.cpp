#include "util/uiswitch.h"

#include <QCoreApplication>
#include <optional>
// iOS has no QProcess: there the program cannot start itself again, and the buttons
// that ask for it are not shown
#if QT_CONFIG(process)
#include <QProcess>
#include <QProcessEnvironment>
#endif

namespace {
std::optional<bool> s_touchRequested;
#if QT_CONFIG(process)
const QString kScale = QStringLiteral("QT_SCALE_FACTOR");
// set when the scale factor was chosen by NahualDeck and not by the user
const QString kOwnScale = QStringLiteral("NAHUAL_OWN_SCALE");
#endif
} // namespace

namespace mixxx::uiswitch {

void request(bool touch) {
    s_touchRequested = touch;
}

void cancel() {
    s_touchRequested.reset();
}

void relaunchIfRequested() {
#if QT_CONFIG(process)
    if (!s_touchRequested) {
        return;
    }
    QStringList arguments = QCoreApplication::arguments().mid(1);
    arguments.removeAll(QStringLiteral("--new-ui"));
    arguments.removeAll(QStringLiteral("--qml"));
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    if (*s_touchRequested) {
        arguments.prepend(QStringLiteral("--new-ui"));
        // everything a bit bigger for the fingers
        if (!environment.contains(kScale)) {
            environment.insert(kScale, QStringLiteral("1.26"));
            environment.insert(kOwnScale, QStringLiteral("1"));
        }
    } else if (environment.contains(kOwnScale)) {
        environment.remove(kScale);
        environment.remove(kOwnScale);
    }
    QProcess process;
    process.setProgram(QCoreApplication::applicationFilePath());
    process.setArguments(arguments);
    process.setProcessEnvironment(environment);
    process.startDetached();
#endif
}

} // namespace mixxx::uiswitch
