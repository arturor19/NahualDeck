#include "widget/firstloopcuerequest.h"

#include <QCoreApplication>
#include <QMessageBox>
#include <QWidget>

#include "control/controlobject.h"

namespace firstloopcue {

void request(const QString& group, int hotcueIndex, int beats, QWidget* pParent, bool second) {
    ControlObject::set(ConfigKey(group, QStringLiteral("steady_loop_cue_status")), 0.0);
    ControlObject::set(ConfigKey(group, QStringLiteral("steady_loop_cue_slot")), hotcueIndex);
    const ConfigKey button(group,
            second ? QStringLiteral("steady_loop_cue_set_%1_second").arg(beats)
                   : QStringLiteral("steady_loop_cue_set_%1").arg(beats));
    // The controls run synchronously, so the result is ready right after
    ControlObject::set(button, 1.0);
    ControlObject::set(button, 0.0);

    const int status = static_cast<int>(
            ControlObject::get(ConfigKey(group, QStringLiteral("steady_loop_cue_status"))));
    QString message;
    switch (status) {
    case 1: // found
        return;
    case 2:
        message = second
                ? QCoreApplication::translate("firstloopcue",
                          "No second section that repeats cleanly was found in this "
                          "track, so the loop cue was not set.")
                : QCoreApplication::translate("firstloopcue",
                          "No section that repeats cleanly was found in this track, so "
                          "the loop cue was not set.\n\nA good loop starts at a bar "
                          "start, has a steady rhythm, sounds the same in the next 16 "
                          "beats and does not end in a fill. Check that the red bar line "
                          "is on the right beat, or set the loop by hand.");
        break;
    case 3:
        message = QCoreApplication::translate("firstloopcue",
                "The waveform of this track is not ready yet.\n\nWait for the "
                "analysis to finish and try again.");
        break;
    case 4:
        message = QCoreApplication::translate("firstloopcue",
                "This track has no beatgrid, so the loop cue could not be set.");
        break;
    default:
        message = QCoreApplication::translate("firstloopcue",
                "The loop cue could not be set.");
        break;
    }
    QMessageBox::information(pParent,
            QCoreApplication::translate("firstloopcue", "Loop cue"),
            message);
}

} // namespace firstloopcue
