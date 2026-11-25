#include "controllers/midi/androidmidicontroller.h"

#include <android/log.h>
#include <jni.h>

#include <QHash>
#include <QJniEnvironment>
#include <QJniObject>
#include <QMutex>
#include <QPointer>
#include <QtCore/private/qandroidextras_p.h>

#include "controllers/midi/midiutils.h"
#include "moc_androidmidicontroller.cpp"
#include "util/time.h"

namespace {
QMutex s_registryMutex;
QHash<QString, AndroidMidiController*> s_registry;

constexpr const char* kJavaClass = "org/mixxx/MixxxMidi";
} // namespace

void androidMidiDispatchBytes(const QString& deviceName, const QByteArray& bytes) {
    QMutexLocker lock(&s_registryMutex);
    AndroidMidiController* pController = s_registry.value(deviceName, nullptr);
    if (pController) {
        pController->handleIncomingBytes(bytes);
    }
}

extern "C" JNIEXPORT void JNICALL
Java_org_mixxx_MixxxMidi_onMidiBytes(JNIEnv* env, jclass, jstring name, jbyteArray data) {
    if (!name || !data) {
        return;
    }
    const char* chars = env->GetStringUTFChars(name, nullptr);
    const QString deviceName = QString::fromUtf8(chars);
    env->ReleaseStringUTFChars(name, chars);

    const jsize len = env->GetArrayLength(data);
    QByteArray bytes(len, Qt::Uninitialized);
    env->GetByteArrayRegion(data, 0, len, reinterpret_cast<jbyte*>(bytes.data()));
    androidMidiDispatchBytes(deviceName, bytes);
}

AndroidMidiController::AndroidMidiController(const QString& deviceName)
        : MidiController(deviceName),
          m_parser(
                  [this](uint8_t status, uint8_t d1, uint8_t d2) {
                      // buttons only (note on/off): knobs and jog wheels would flood the log
                      if ((status & 0xE0) == 0x80) {
                          __android_log_print(ANDROID_LOG_INFO,
                                  "MixxxMidi",
                                  "button %02x %02x %02x",
                                  status,
                                  d1,
                                  d2);
                      }
                      emit incomingShortMessage(
                              status, d1, d2, mixxx::Time::elapsed());
                  },
                  [this](const std::vector<uint8_t>& msg) {
                      emit incomingSysex(
                              QByteArray(reinterpret_cast<const char*>(msg.data()),
                                      static_cast<int>(msg.size())),
                              mixxx::Time::elapsed());
                  }) {
    setInputDevice(true);
    setOutputDevice(true);
}

AndroidMidiController::~AndroidMidiController() {
    if (isOpen()) {
        close();
    }
}

void AndroidMidiController::handleIncomingBytes(const QByteArray& bytes) {
    qCDebug(m_logInput) << "raw bytes from Android:" << bytes.size();
    m_parser.process(reinterpret_cast<const uint8_t*>(bytes.constData()),
            static_cast<size_t>(bytes.size()));
}

int AndroidMidiController::open(const QString& resourcePath) {
    if (isOpen()) {
        qCWarning(m_logBase) << "Android MIDI device" << getName() << "already open";
        return -1;
    }
    qCInfo(m_logBase) << "AndroidMidiController: opening" << getName();

    m_parser.reset();
    {
        QMutexLocker lock(&s_registryMutex);
        s_registry.insert(getName(), this);
    }

    connect(this,
            &AndroidMidiController::incomingShortMessage,
            this,
            &AndroidMidiController::receivedShortMessage);
    connect(this, &AndroidMidiController::incomingSysex, this, &AndroidMidiController::receive);

    QJniObject context = QNativeInterface::QAndroidApplication::context();
    const jboolean ok = QJniObject::callStaticMethod<jboolean>(kJavaClass,
            "open",
            "(Landroid/content/Context;Ljava/lang/String;)Z",
            context.object<jobject>(),
            QJniObject::fromString(getName()).object<jstring>());
    if (!ok) {
        qCWarning(m_logBase) << "Could not open Android MIDI device" << getName();
        QMutexLocker lock(&s_registryMutex);
        s_registry.remove(getName());
        return -1;
    }

    startEngine();
    applyMapping(resourcePath);
    setOpen(true);
    return 0;
}

int AndroidMidiController::close() {
    if (!isOpen()) {
        qCWarning(m_logBase) << "Android MIDI device" << getName() << "already closed";
        return -1;
    }
    disconnect(this,
            &AndroidMidiController::incomingShortMessage,
            this,
            &AndroidMidiController::receivedShortMessage);
    disconnect(this, &AndroidMidiController::incomingSysex, this, &AndroidMidiController::receive);

    stopEngine();
    MidiController::close();

    {
        QMutexLocker lock(&s_registryMutex);
        s_registry.remove(getName());
    }
    QJniObject::callStaticMethod<void>(kJavaClass,
            "close",
            "(Ljava/lang/String;)V",
            QJniObject::fromString(getName()).object<jstring>());
    setOpen(false);
    return 0;
}

bool AndroidMidiController::writeToDevice(const QByteArray& data) {
    QJniEnvironment env;
    jbyteArray array = env->NewByteArray(data.size());
    if (!array) {
        return false;
    }
    env->SetByteArrayRegion(array,
            0,
            data.size(),
            reinterpret_cast<const jbyte*>(data.constData()));
    const jboolean ok = QJniObject::callStaticMethod<jboolean>(kJavaClass,
            "send",
            "(Ljava/lang/String;[B)Z",
            QJniObject::fromString(getName()).object<jstring>(),
            array);
    env->DeleteLocalRef(array);
    return ok;
}

void AndroidMidiController::sendShortMsg(
        unsigned char status, unsigned char byte1, unsigned char byte2) {
    QByteArray msg;
    msg.append(static_cast<char>(status));
    msg.append(static_cast<char>(byte1));
    // Program change (0xC0) and channel pressure (0xD0) only have one data byte.
    const unsigned char type = status & 0xF0;
    if (type != 0xC0 && type != 0xD0) {
        msg.append(static_cast<char>(byte2));
    }
    if (writeToDevice(msg)) {
        qCDebug(m_logOutput) << "outgoing:"
                             << MidiUtils::formatMidiOpCode(getName(),
                                        status,
                                        byte1,
                                        byte2,
                                        MidiUtils::channelFromStatus(status),
                                        MidiUtils::opCodeFromStatus(status));
    } else {
        qCWarning(m_logOutput) << "Error sending short message to" << getName();
    }
}

bool AndroidMidiController::sendBytes(const QByteArray& data) {
    if (!data.endsWith(MidiUtils::opCodeValue(MidiOpCode::EndOfExclusive))) {
        qCDebug(m_logOutput) << "SysEx message does not end with 0xF7 -- ignoring.";
        return false;
    }
    const bool ok = writeToDevice(data);
    if (ok) {
        qCDebug(m_logOutput) << "outgoing:" << MidiUtils::formatSysexMessage(getName(), data);
    } else {
        qCWarning(m_logOutput) << "Error sending SysEx message to" << getName();
    }
    return ok;
}
