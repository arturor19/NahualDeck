#pragma once

#include <qglobal.h>
#include <qtmetamacros.h>

#include <QDialog>
#include <QObject>
#include <QVariantList>
#include <QQmlEngine>
#include <memory>

#include "control/pollingcontrolproxy.h"
#include "engine/enginebuffer.h"
#include "qml_owned_ptr.h"
#include "soundio/sounddevice.h"
#include "soundio/soundmanagerconfig.h"

class SoundManager;

namespace mixxx {
namespace qml {

class QmlSoundManagerProxy;
class QmlSoundDeviceConnection;
class QmlSoundDeviceProxy;

using QmlSoundDeviceConnectionList = QList<QmlSoundDeviceConnection*>;
using QmlSoundDeviceProxyList = QList<QmlSoundDeviceProxy*>;

class QmlSoundDeviceProxy : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString displayName READ getDisplayName CONSTANT)
    Q_PROPERTY(uint channelCount READ getChannelCount CONSTANT)
    QML_ANONYMOUS
  public:
    explicit QmlSoundDeviceProxy(SoundDevicePointer pInternal, QObject* parent)
            : QObject(parent),
              m_pInternal(std::move(pInternal)) {
    }

    QString getDisplayName() const {
        return m_pInternal->getDisplayName();
    }

    virtual uint getChannelCount() const = 0;
    SoundDeviceId getDeviceId() const;

    Q_INVOKABLE virtual mixxx::qml::QmlSoundDeviceConnectionList connections(
            mixxx::qml::QmlSoundManagerProxy* manager) = 0;

  protected:
    SoundDevicePointer m_pInternal;
};

class QmlSoundInputDeviceProxy : public QmlSoundDeviceProxy {
    Q_OBJECT
    QML_NAMED_ELEMENT(InputDevice)
    QML_UNCREATABLE("Use Mixxx.SoundManager to get devices")
  public:
    explicit QmlSoundInputDeviceProxy(SoundDevicePointer pInternal, QObject* parent)
            : QmlSoundDeviceProxy(std::move(pInternal), parent) {
    }
    uint getChannelCount() const override;
    Q_INVOKABLE mixxx::qml::QmlSoundDeviceConnectionList connections(
            mixxx::qml::QmlSoundManagerProxy* manager) override;
};

class QmlSoundOutputDeviceProxy : public QmlSoundDeviceProxy {
    Q_OBJECT
    QML_NAMED_ELEMENT(OutputDevice)
    QML_UNCREATABLE("Use Mixxx.SoundManager to get devices")
  public:
    explicit QmlSoundOutputDeviceProxy(SoundDevicePointer pInternal, QObject* parent)
            : QmlSoundDeviceProxy(std::move(pInternal), parent) {
    }
    uint getChannelCount() const override;
    Q_INVOKABLE mixxx::qml::QmlSoundDeviceConnectionList connections(
            mixxx::qml::QmlSoundManagerProxy* manager) override;
};

class QmlSoundDeviceConnection : public QObject {
    Q_OBJECT
    Q_PROPERTY(int type READ getType CONSTANT)
    Q_PROPERTY(uchar channelGroup READ getChannelGroup CONSTANT)
    Q_PROPERTY(uchar index READ getIndex CONSTANT)
    QML_ANONYMOUS
  public:
    QmlSoundDeviceConnection(std::unique_ptr<AudioPath> path, QObject* parent = nullptr)
            : QObject(parent),
              m_audioPath(std::move(path)) {
    }

    int getType() const;
    uchar getChannelGroup() const;
    uchar getIndex() const;

  private:
    std::unique_ptr<AudioPath> m_audioPath;
};

class QmlSoundDeviceInputConnection : public QmlSoundDeviceConnection {
    Q_OBJECT
    QML_NAMED_ELEMENT(InputConnection)
    QML_UNCREATABLE("Use Mixxx.SoundDevice to get connections")
  public:
    QmlSoundDeviceInputConnection(std::unique_ptr<AudioPath> path, QObject* parent = nullptr)
            : QmlSoundDeviceConnection(std::move(path), parent) {
    }
};

class QmlSoundDeviceOutputConnection : public QmlSoundDeviceConnection {
    Q_OBJECT
    QML_NAMED_ELEMENT(OutputConnection)
    QML_UNCREATABLE("Use Mixxx.SoundDevice to get connections")
  public:
    QmlSoundDeviceOutputConnection(std::unique_ptr<AudioPath> path, QObject* parent = nullptr)
            : QmlSoundDeviceConnection(std::move(path), parent) {
    }
};

class QmlSoundManagerProxy : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(SoundManager)
    QML_SINGLETON
  public:
    explicit QmlSoundManagerProxy(
            std::shared_ptr<SoundManager> pSoundManager,
            QObject* parent = nullptr);

    Q_INVOKABLE QList<QString> getHostAPIList() const;
    Q_INVOKABLE mixxx::qml::QmlSoundDeviceProxyList availableInputDevices(const QString& filterAPI);
    Q_INVOKABLE mixxx::qml::QmlSoundDeviceProxyList availableOutputDevices(
            const QString& filterAPI);

    Q_INVOKABLE QList<EngineBuffer::KeylockEngine> getKeylockEngines() const;
    Q_INVOKABLE EngineBuffer::KeylockEngine getKeylockEngine() const;
    Q_INVOKABLE void setKeylockEngine(EngineBuffer::KeylockEngine);
    Q_INVOKABLE QString getAPI() const;
    Q_INVOKABLE void setAPI(const QString& api);
    Q_INVOKABLE unsigned int getSyncBuffers() const;
    Q_INVOKABLE void setSyncBuffers(unsigned int syncBuffers);
    Q_INVOKABLE uint32_t getSampleRate() const;
    Q_INVOKABLE void setSampleRate(uint32_t sampleRate);
    Q_INVOKABLE bool getForceNetworkClock() const;
    Q_INVOKABLE void setForceNetworkClock(bool force);
    Q_INVOKABLE unsigned int getAudioBufferSizeIndex() const;
    Q_INVOKABLE void setAudioBufferSizeIndex(unsigned int latency);
    Q_INVOKABLE QList<uint32_t> getSampleRates(const QString& filterAPI) const;
    Q_INVOKABLE void addOutput(mixxx::qml::QmlSoundOutputDeviceProxy* device,
            int type,
            unsigned char channelGroup,
            unsigned char index);
    Q_INVOKABLE void addInput(mixxx::qml::QmlSoundInputDeviceProxy* device,
            int type,
            unsigned char channelGroup,
            unsigned char index);
    Q_INVOKABLE void clearOutputs();
    Q_INVOKABLE void clearInputs();
    Q_INVOKABLE bool hasMicInputs();

    // Simple routing for phones/tablets: one output for the main mix and one (optional) for
    // the headphones, picked by name, plus an automatic mode that follows the connected
    // devices. See res/qml/AudioSheet.qml.
    // Each entry: {name, kind ("usb"|"jack"|"bluetooth"|"speaker"|"hdmi"|"other"), channels}.
    Q_INVOKABLE QVariantList simpleOutputChoices() const;
    Q_INVOKABLE QString simpleMainOutput() const;
    Q_INVOKABLE QString simpleHeadphoneOutput() const;
    Q_INVOKABLE bool autoRouting() const;
    // Only switches the mode (a manual setup keeps the current devices).
    Q_INVOKABLE void setAutoRouting(bool enabled);
    // Picks the devices (empty headphones name = no monitor) and switches to manual mode.
    Q_INVOKABLE void setSimpleRouting(const QString& mainName, const QString& headphoneName);
    // One stereo output for both: main on the left, headphones on the right. Any other
    // routing choice turns it off.
    Q_INVOKABLE bool splitCable() const;
    Q_INVOKABLE void setSplitCable(bool enabled);
    // Back to automatic mode: routes right now according to what is connected.
    Q_INVOKABLE void applyAutoRouting();
    // Sample rate chosen in the Audio panel (Hz, 0 = the device's own) and the audio buffer
    // size index (5 / 6 / 7 = 1024 / 2048 / 4096 frames). Both reopen the audio devices.
    Q_INVOKABLE int preferredSampleRate() const;
    Q_INVOKABLE void setPreferredSampleRate(int hz);
    Q_INVOKABLE unsigned int audioBuffer() const;
    Q_INVOKABLE void setAudioBuffer(unsigned int sizeIndex);

    std::shared_ptr<SoundManager> internal() const;
    Q_INVOKABLE void commit();

    static QmlSoundManagerProxy* create(QQmlEngine* pQmlEngine, QJSEngine* pJsEngine);
    static void registerManager(std::shared_ptr<SoundManager> pManager) {
        s_pSoundManager = std::move(pManager);
    }

  signals:
    void committed(const QString& error = {});
    void routingChanged();

  private:
    static inline std::shared_ptr<SoundManager> s_pSoundManager;

    PollingControlProxy m_keylockEngine;

    std::shared_ptr<SoundManager> m_pSoundManager;
    SoundManagerConfig m_config;
    QAtomicInt m_commitInProgress;
};

} // namespace qml
} // namespace mixxx
