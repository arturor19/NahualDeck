#include "control/controlobject.h"
#include "qmlsoundmanagerproxy.h"

#include <qqmlengine.h>

#include <QVariantMap>
#include <memory>

#include "moc_qmlsoundmanagerproxy.cpp"
#include "qml_owned_ptr.h"
#include "soundio/soundmanager.h"
#include "soundio/soundmanagerutil.h"
#include "util/assert.h"
#include "util/scopedoverridecursor.h"

namespace mixxx {
namespace qml {

namespace {
const QString kAppGroup = QStringLiteral("[App]");
const ConfigKey kKeylockEngineCfgkey =
        ConfigKey(kAppGroup, QStringLiteral("keylock_engine"));
const ConfigKey kSplitCableKey(QStringLiteral("[Master]"), QStringLiteral("splitCable"));

} // namespace

uint QmlSoundInputDeviceProxy::getChannelCount() const {
    return m_pInternal->getNumInputChannels();
}
uint QmlSoundOutputDeviceProxy::getChannelCount() const {
    return m_pInternal->getNumOutputChannels();
}
SoundDeviceId QmlSoundDeviceProxy::getDeviceId() const {
    return m_pInternal->getDeviceId();
}

QmlSoundDeviceConnectionList QmlSoundInputDeviceProxy::connections(
        mixxx::qml::QmlSoundManagerProxy* manager) {
    DEBUG_ASSERT(qml_owned_ptr<mixxx::qml::QmlSoundManagerProxy>(manager));
    QmlSoundDeviceConnectionList connections;

    auto pManager = manager->internal();
    auto config = pManager->getConfig();

    const auto inputDeviceMap = config.getInputs();
    for (auto it = inputDeviceMap.cbegin(); it != inputDeviceMap.cend(); ++it) {
        if (it.key() == getDeviceId()) {
            connections.push_back(make_qml_owned<QmlSoundDeviceConnection>(
                    std::make_unique<AudioInput>(it.value()), this));
        }
    }
    return connections;
}

QmlSoundDeviceConnectionList QmlSoundOutputDeviceProxy::connections(
        mixxx::qml::QmlSoundManagerProxy* manager) {
    DEBUG_ASSERT(qml_owned_ptr<mixxx::qml::QmlSoundManagerProxy>(manager));
    QmlSoundDeviceConnectionList connections;

    auto pManager = manager->internal();
    auto config = pManager->getConfig();
    const auto ouputDeviceMap = config.getOutputs();
    for (auto it = ouputDeviceMap.cbegin(); it != ouputDeviceMap.cend(); ++it) {
        if (it.key() == getDeviceId()) {
            connections.push_back(make_qml_owned<QmlSoundDeviceConnection>(
                    std::make_unique<AudioOutput>(it.value()), this));
        }
    }
    return connections;
}

int QmlSoundDeviceConnection::getType() const {
    return static_cast<int>(m_audioPath->getType());
}

uchar QmlSoundDeviceConnection::getChannelGroup() const {
    auto group = m_audioPath->getChannelGroup();
    return group.getChannelBase();
}
uchar QmlSoundDeviceConnection::getIndex() const {
    return m_audioPath->getIndex();
}

QmlSoundManagerProxy::QmlSoundManagerProxy(
        std::shared_ptr<SoundManager> pSoundManager,
        QObject* parent)
        : QObject(parent),
          m_pSoundManager(pSoundManager),
          m_keylockEngine(kKeylockEngineCfgkey),
          m_config(m_pSoundManager->getConfig()) {
    connect(m_pSoundManager.get(), &SoundManager::routingChanged, this, [this]() {
        m_config = m_pSoundManager->getConfig();
        emit routingChanged();
    });
    connect(m_pSoundManager.get(), &SoundManager::devicesClosed, this, [this]() {
        SoundDeviceStatus status = SoundDeviceStatus::Ok;
        {
            ScopedWaitCursor cursor;

            if (m_commitInProgress.fetchAndStoreRelease(0) != 1) {
                return;
            }

            status = m_pSoundManager->setConfig(m_config);
        }
        if (status != SoundDeviceStatus::Ok) {
            emit committed(m_pSoundManager->getLastErrorMessage(status));
        } else {
            emit committed();
        }
        m_config = m_pSoundManager->getConfig();
        // The routing may have been changed from the UI (manual selection): let it refresh.
        emit routingChanged();
    });
}

// static
QmlSoundManagerProxy* QmlSoundManagerProxy::create(
        QQmlEngine* pQmlEngine,
        QJSEngine*) {
    // The instance has to exist before it is used. We cannot replace it.
    VERIFY_OR_DEBUG_ASSERT(s_pSoundManager) {
        qWarning() << "SoundManager hasn't been registered yet";
        return nullptr;
    }
    return make_qml_owned<QmlSoundManagerProxy>(s_pSoundManager, pQmlEngine);
}

QList<QString> QmlSoundManagerProxy::getHostAPIList() const {
    return m_pSoundManager->getHostAPIList();
}

QmlSoundDeviceProxyList QmlSoundManagerProxy::availableInputDevices(const QString& filterAPI) {
    QmlSoundDeviceProxyList devicesQml;
    const QList<SoundDevicePointer> devices =
            m_pSoundManager->getDeviceList(filterAPI, false, true);
    for (const auto& device : devices) {
        devicesQml.push_back(make_qml_owned<QmlSoundInputDeviceProxy>(device, this));
    }
    return devicesQml;
}

QmlSoundDeviceProxyList QmlSoundManagerProxy::availableOutputDevices(const QString& filterAPI) {
    QmlSoundDeviceProxyList devicesQml;
    const QList<SoundDevicePointer> devices =
            m_pSoundManager->getDeviceList(filterAPI, true, false);
    for (const auto& device : devices) {
        devicesQml.push_back(make_qml_owned<QmlSoundOutputDeviceProxy>(device, this));
    }
    return devicesQml;
}

QList<EngineBuffer::KeylockEngine> QmlSoundManagerProxy::getKeylockEngines() const {
    QList<EngineBuffer::KeylockEngine> list;
    for (const auto engine : EngineBuffer::kKeylockEngines) {
        if (EngineBuffer::isKeylockEngineAvailable(engine)) {
            list.append(engine);
        }
    }
    return list;
}

void QmlSoundManagerProxy::setKeylockEngine(EngineBuffer::KeylockEngine keylockEngine) {
    m_keylockEngine.set(static_cast<double>(keylockEngine));
    m_pSoundManager->userSettings()->setValue(kKeylockEngineCfgkey, keylockEngine);
}

EngineBuffer::KeylockEngine QmlSoundManagerProxy::getKeylockEngine() const {
    return m_pSoundManager->userSettings()
            ->getValue<EngineBuffer::KeylockEngine>(
                    kKeylockEngineCfgkey, EngineBuffer::defaultKeylockEngine());
}

QString QmlSoundManagerProxy::getAPI() const {
    return m_config.getAPI();
}
void QmlSoundManagerProxy::setAPI(const QString& api) {
    m_config.setAPI(api);
}

unsigned int QmlSoundManagerProxy::getSyncBuffers() const {
    return m_config.getSyncBuffers();
}

void QmlSoundManagerProxy::setSyncBuffers(unsigned int syncBuffers) {
    m_config.setSyncBuffers(syncBuffers);
}

uint32_t QmlSoundManagerProxy::getSampleRate() const {
    return m_config.getSampleRate();
}

void QmlSoundManagerProxy::setSampleRate(uint32_t sampleRate) {
    m_config.setSampleRate(mixxx::audio::SampleRate(sampleRate));
}

QList<uint32_t> QmlSoundManagerProxy::getSampleRates(const QString& filterAPI) const {
    QList<uint32_t> sampleRatesU32;
    const QList<mixxx::audio::SampleRate> sampleRates = m_pSoundManager->getSampleRates(filterAPI);
    for (const auto& sampleRate : sampleRates) {
        if (sampleRate.isValid()) {
            sampleRatesU32.append(sampleRate);
        }
    }
    return sampleRatesU32;
}

bool QmlSoundManagerProxy::getForceNetworkClock() const {
    return m_config.getForceNetworkClock();
}

void QmlSoundManagerProxy::setForceNetworkClock(bool force) {
    m_config.setForceNetworkClock(force);
}

unsigned int QmlSoundManagerProxy::getAudioBufferSizeIndex() const {
    return m_config.getAudioBufferSizeIndex();
}

void QmlSoundManagerProxy::setAudioBufferSizeIndex(unsigned int latency) {
    m_config.setAudioBufferSizeIndex(latency);
}

void QmlSoundManagerProxy::addOutput(QmlSoundOutputDeviceProxy* device,
        int type,
        unsigned char channelGroup,
        unsigned char index) {
    VERIFY_OR_DEBUG_ASSERT(device && qml_owned_ptr<QmlSoundOutputDeviceProxy>(device)) {
        return;
    }
    m_config.addOutput(device->getDeviceId(),
            AudioOutput(static_cast<AudioPathType>(type),
                    channelGroup,
                    mixxx::audio::ChannelCount::stereo(),
                    index));
}

void QmlSoundManagerProxy::addInput(QmlSoundInputDeviceProxy* device,
        int type,
        unsigned char channelGroup,
        unsigned char index) {
    VERIFY_OR_DEBUG_ASSERT(device && qml_owned_ptr<QmlSoundInputDeviceProxy>(device)) {
        return;
    }
    m_config.addInput(device->getDeviceId(),
            AudioInput(static_cast<AudioPathType>(type),
                    channelGroup,
                    mixxx::audio::ChannelCount::stereo(),
                    index));
}

void QmlSoundManagerProxy::clearOutputs() {
    m_config.clearOutputs();
}

void QmlSoundManagerProxy::clearInputs() {
    m_config.clearInputs();
}

bool QmlSoundManagerProxy::hasMicInputs() {
    return m_config.hasMicInputs();
}

std::shared_ptr<SoundManager> QmlSoundManagerProxy::internal() const {
    return m_pSoundManager;
}

void QmlSoundManagerProxy::commit() {
    m_commitInProgress.storeRelease(1);
    m_pSoundManager->closeActiveConfig(true);
}

} // namespace qml
} // namespace mixxx

namespace mixxx {
namespace qml {

QVariantList QmlSoundManagerProxy::simpleOutputChoices() const {
    QVariantList choices;
    const QList<SoundDevicePointer> devices =
            m_pSoundManager->getDeviceList(m_pSoundManager->getConfig().getAPI(), true, false);
    for (const auto& pDevice : devices) {
        if (pDevice->getNumOutputChannels() < 2) {
            continue;
        }
        const QString kind = SoundManager::outputKind(pDevice->getDisplayName());
        if (kind == QLatin1String("bluetooth") && !SoundManager::bluetoothOutputEnabled()) {
            continue;
        }
        QVariantMap entry;
        entry[QStringLiteral("name")] = pDevice->getDisplayName();
        entry[QStringLiteral("kind")] = kind;
        entry[QStringLiteral("channels")] = static_cast<int>(pDevice->getNumOutputChannels().value());
        choices.append(entry);
    }
    return choices;
}

namespace {
QString deviceNameForPath(const std::shared_ptr<SoundManager>& pManager, AudioPathType type) {
    const SoundManagerConfig config = pManager->getConfig();
    const auto outputs = config.getOutputs();
    const QList<SoundDevicePointer> devices = pManager->getDeviceList(config.getAPI(), true, false);
    for (const auto& pDevice : devices) {
        for (auto it = outputs.constFind(pDevice->getDeviceId());
                it != outputs.constEnd() && it.key() == pDevice->getDeviceId();
                ++it) {
            if (it.value().getType() == type) {
                return pDevice->getDisplayName();
            }
        }
    }
    return QString();
}
} // namespace

QString QmlSoundManagerProxy::simpleMainOutput() const {
    return deviceNameForPath(m_pSoundManager, AudioPathType::Main);
}

QString QmlSoundManagerProxy::simpleHeadphoneOutput() const {
    return deviceNameForPath(m_pSoundManager, AudioPathType::Headphones);
}

bool QmlSoundManagerProxy::autoRouting() const {
    return m_pSoundManager->autoRoutingEnabled();
}

bool QmlSoundManagerProxy::splitCable() const {
    return ControlObject::toBool(kSplitCableKey);
}

void QmlSoundManagerProxy::setSplitCable(bool enabled) {
    ControlObject::set(kSplitCableKey, enabled ? 1.0 : 0.0);
    // saved at once: Android may kill the app without a shutdown
    m_pSoundManager->userSettings()->setValue(kSplitCableKey, enabled ? 1 : 0);
    m_pSoundManager->userSettings()->save();
    emit routingChanged();
}

void QmlSoundManagerProxy::setAutoRouting(bool enabled) {
    if (enabled) {
        setSplitCable(false);
    }
    m_pSoundManager->setAutoRoutingEnabled(enabled);
}

void QmlSoundManagerProxy::setSimpleRouting(
        const QString& mainName, const QString& headphoneName) {
    SoundManagerConfig config = m_pSoundManager->getConfig();
    const QList<SoundDevicePointer> devices = m_pSoundManager->getDeviceList(config.getAPI(), true, false);
    SoundDevicePointer pMain;
    SoundDevicePointer pHead;
    for (const auto& pDevice : devices) {
        if (!pMain && pDevice->getDisplayName() == mainName) {
            pMain = pDevice;
        }
        if (!pHead && !headphoneName.isEmpty() && pDevice->getDisplayName() == headphoneName) {
            pHead = pDevice;
        }
    }
    if (!pMain) {
        return;
    }
    setSplitCable(false);
    config.clearOutputs();
    config.addOutput(pMain->getDeviceId(),
            AudioOutput(AudioPathType::Main, 0, mixxx::audio::ChannelCount::stereo(), 0));
    if (pHead) {
        // The headphones are channels 3-4 when they share a 4-channel device with the main mix.
        const unsigned char base = (pHead == pMain && pHead->getNumOutputChannels() >= 4) ? 2 : 0;
        config.addOutput(pHead->getDeviceId(),
                AudioOutput(AudioPathType::Headphones,
                        base,
                        mixxx::audio::ChannelCount::stereo(),
                        0));
    }
    const auto rate = m_pSoundManager->sampleRateFor(pMain);
    if (m_pSoundManager->getSampleRates(config.getAPI()).contains(rate)) {
        config.setSampleRate(rate);
    }
    m_pSoundManager->setAutoRoutingEnabled(false);
    m_config = config;
    commit();
}

int QmlSoundManagerProxy::preferredSampleRate() const {
    return m_pSoundManager->preferredSampleRate();
}

void QmlSoundManagerProxy::setPreferredSampleRate(int hz) {
    m_pSoundManager->setPreferredSampleRate(hz);
    if (m_pSoundManager->autoRoutingEnabled()) {
        // routes again with the new rate
        m_pSoundManager->applyAutoRouting();
        m_config = m_pSoundManager->getConfig();
        emit routingChanged();
        return;
    }
    SoundManagerConfig config = m_pSoundManager->getConfig();
    const mixxx::audio::SampleRate rate(hz);
    if (hz > 0 && m_pSoundManager->getSampleRates(config.getAPI()).contains(rate)) {
        config.setSampleRate(rate);
        m_config = config;
        commit();
    }
}

unsigned int QmlSoundManagerProxy::audioBuffer() const {
    return m_pSoundManager->getConfig().getAudioBufferSizeIndex();
}

void QmlSoundManagerProxy::setAudioBuffer(unsigned int sizeIndex) {
    // from now on the automatic routing leaves the buffer size alone
    m_pSoundManager->userSettings()->setValue(
            ConfigKey(QStringLiteral("[Android]"), QStringLiteral("AudioBufferChosen")), true);
    SoundManagerConfig config = m_pSoundManager->getConfig();
    config.setAudioBufferSizeIndex(sizeIndex);
    m_config = config;
    commit();
}

void QmlSoundManagerProxy::applyAutoRouting() {
    setSplitCable(false);
    m_pSoundManager->setAutoRoutingEnabled(true);
    m_pSoundManager->applyAutoRouting();
    m_config = m_pSoundManager->getConfig();
    emit routingChanged();
}

} // namespace qml
} // namespace mixxx
