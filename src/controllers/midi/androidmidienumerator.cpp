#include "controllers/midi/androidmidienumerator.h"

#include <QJniObject>
#include <QtCore/private/qandroidextras_p.h>

#include "controllers/midi/androidmidicontroller.h"
#include "moc_androidmidienumerator.cpp"

AndroidMidiEnumerator::AndroidMidiEnumerator()
        : MidiEnumerator() {
}

AndroidMidiEnumerator::~AndroidMidiEnumerator() {
    qDebug() << "Deleting Android MIDI devices...";
    qDeleteAll(m_devices);
}

QList<Controller*> AndroidMidiEnumerator::queryDevices() {
    qDebug() << "Scanning Android MIDI devices";
    QJniObject context = QNativeInterface::QAndroidApplication::context();
    QJniObject result = QJniObject::callStaticObjectMethod("org/mixxx/MixxxMidi",
            "listDevices",
            "(Landroid/content/Context;)Ljava/lang/String;",
            context.object<jobject>());
    const QStringList names = result.isValid()
            ? result.toString().split('\n', Qt::SkipEmptyParts)
            : QStringList();
    qDebug() << "Android MIDI devices found:" << names;

    for (const QString& name : names) {
        bool known = false;
        for (Controller* pExisting : std::as_const(m_devices)) {
            if (pExisting->getName() == name) {
                known = true;
                break;
            }
        }
        if (!known) {
            m_devices.push_back(new AndroidMidiController(name));
        }
    }
    return m_devices;
}
