#include "soundio/soundmanager.h"

#include <qlogging.h>

#include <QLibrary>
#include <QStringList>
#include <QTimer>
#ifdef Q_OS_ANDROID
#include <android/log.h>

#include <QJniObject>
#include <QtCore/private/qandroidextras_p.h>
#endif
#include <QThread>
#include <QtGlobal>
#include <cstring> // for memcpy and strcmp
#include <memory>

#include "audio/types.h"
#include "control/controlobject.h"
#include "engine/enginemixer.h"
#include "moc_soundmanager.cpp"
#include "preferences/configobject.h"
#include "soundio/portaudioenumerator.h"
#include "soundio/sounddevice.h"
#include "soundio/sounddeviceenumerator.h"
#include "soundio/sounddevicenetwork.h"
#include "soundio/sounddevicenotfound.h"
#include "soundio/sounddeviceportaudio.h"
#include "soundio/soundmanagerconfig.h"
#include "soundio/soundmanagerutil.h"
#include "util/cmdlineargs.h"
#include "util/defs.h"
#include "util/sample.h"
#include "vinylcontrol/defs_vinylcontrol.h"

#ifdef __PIPEWIRE__
#include "soundio/pipewireenumerator.h"
#endif

namespace {

const QString kAppGroup = QStringLiteral("[App]");

#define CPU_OVERLOAD_DURATION 500 // in ms

struct DeviceMode {
    SoundDevicePointer pDevice;
    bool isInput;
    bool isOutput;
};

#ifdef __LINUX__
constexpr unsigned int kSleepSecondsAfterClosingDevice = 5;
#endif

QString describeRouting(const AudioPath& path, const SoundDevicePointer& pDevice) {
    const ChannelGroup channelGroup = path.getChannelGroup();
    const int firstChannel = channelGroup.getChannelBase() + 1;
    const int channelCount = channelGroup.getChannelCount().value();

    if (channelCount == 0) {
        return QStringLiteral("%1 -> %2 no channels")
                .arg(path.getString(), pDevice->getDisplayName());
    }

    if (channelCount == 1) {
        return QStringLiteral("%1 -> %2 channel %3")
                .arg(path.getString(),
                        pDevice->getDisplayName(),
                        QString::number(firstChannel));
    }

    const int lastChannel = firstChannel + channelCount - 1;
    return QStringLiteral("%1 -> %2 channels %3-%4")
            .arg(path.getString(),
                    pDevice->getDisplayName(),
                    QString::number(firstChannel),
                    QString::number(lastChannel));
}
} // anonymous namespace

SoundManager::SoundManager(
        UserSettingsPointer pConfig, EngineMixer* pEngineMixer)
        : m_pEngineMixer(pEngineMixer),
          m_pConfig(pConfig),
          m_config(this),
          m_pErrorDevice(nullptr),
          m_underflowHappened(0),
          m_underflowUpdateCount(0),
          m_audioLatencyOverloadCount(
                  kAppGroup, QStringLiteral("audio_latency_overload_count")),
          m_audioLatencyOverload(
                  kAppGroup, QStringLiteral("audio_latency_overload")),
          m_pNetworkStream(QSharedPointer<EngineNetworkStream>::create(2, 0)),
          m_pNetworkDevice(QSharedPointer<SoundDeviceNetwork>::create(
                  pConfig, this, m_pNetworkStream)),
          m_pipewireEnabled(m_pConfig->getValue(
                  ConfigKey(kAppGroup, QStringLiteral("pipewire")), false)) {
    // TODO(xxx) some of these ControlObject are not needed by soundmanager, or are unused here.
    // It is possible to take them out?
    m_pControlObjectSoundStatusCO = new ControlObject(
            ConfigKey("[SoundManager]", "status"));
    m_pControlObjectSoundStatusCO->set(SOUNDMANAGER_DISCONNECTED);

    m_pControlObjectVinylControlGainCO = new ControlObject(
            ConfigKey(VINYL_PREF_KEY, "gain"));

#ifdef __PIPEWIRE__
    if (isPipewireSelected()) {
        m_pEnumerator = std::make_unique<PipewireEnumerator>(m_pConfig, this);
    } else
#endif
    {
        m_pEnumerator = std::make_unique<PortAudioEnumerator>(m_pConfig, this);
    }

    queryDevices();

    if (!m_config.readFromDisk()) {
        m_config.loadDefaults(this, SoundManagerConfig::API | SoundManagerConfig::OTHER);
    }

#ifdef Q_OS_ANDROID
    {
        // One-time bump for configs saved with the old 20 ms default (see
        // SoundManagerConfig::kDefaultAudioBufferSizeIndex). Done once so that a
        // value the user chooses later in the preferences is respected.
        const ConfigKey tunedKey(QStringLiteral("[Android]"),
                QStringLiteral("AudioBufferTuned40ms"));
        if (!m_pConfig->getValue<bool>(tunedKey, false)) {
            const auto target = static_cast<unsigned int>(
                    SoundManagerConfig::AudioBufferSizeIndex::Size40xms);
            if (m_config.getAudioBufferSizeIndex() < target) {
                qInfo() << "Android audio: raising the audio buffer to 40 ms";
                m_config.setAudioBufferSizeIndex(target);
            }
            m_pConfig->setValue(tunedKey, true);
        }
    }
#endif

    if (!isPipewireSelected()) {
        devicesEnumerated();
    }

    checkConfig();
    if (autoRoutingEnabled()) {
        autoConfigureControllerAudio();
    }
#ifdef Q_OS_ANDROID
    startDeviceWatch();
#endif

    // Don't write config to disk, yet -- it may be reset to defaults in case
    // previously configured devices were not found.
    // Write new config after MixxxMainWindow::noOutputDlg where the user has
    // a chance to keep the previous sound config (exit).
}

SoundManager::~SoundManager() {
    // Clean up devices.
    const bool sleepAfterClosing = false;
    clearDeviceList(sleepAfterClosing);

    // vinyl control proxies and input buffers are freed in closeDevices, called
    // by clearDeviceList -- bkgood

    delete m_pControlObjectSoundStatusCO;
    delete m_pControlObjectVinylControlGainCO;

    const QList<CSAMPLE*> buffers = m_inputBuffers.values();
    for (CSAMPLE* pBuffer : buffers) {
        if (pBuffer != nullptr) {
            SampleUtil::free(pBuffer);
        }
    }

    m_inputBuffers.clear();
}

QList<SoundDevicePointer> SoundManager::getDeviceList(
        const QString& filterAPI, bool bOutputDevices, bool bInputDevices) const {
    //qDebug() << "SoundManager::getDeviceList";

    if (filterAPI == SoundManagerConfig::kAPINone) {
        return QList<SoundDevicePointer>();
    }

    // Create a list of sound devices filtered to match given API and
    // input/output.
    QList<SoundDevicePointer> filteredDeviceList;

    for (const auto& pDevice : m_pEnumerator->queryDevices()) {
        // Skip devices that don't match the API, don't have input channels when
        // we want input devices, or don't have output channels when we want
        // output devices. If searching for both input and output devices,
        // make sure to include any devices that have >0 channels.
        const bool hasOutputs = pDevice->getNumOutputChannels().isValid();
        const bool hasInputs = pDevice->getNumInputChannels().isValid();
        qDebug() << "SoundManager::getDeviceList" << pDevice->getHostAPI()
                 << pDevice->getDeviceId().debugName() << filterAPI
                 << pDevice->getNumOutputChannels()
                 << pDevice->getNumInputChannels();
        if (pDevice->getHostAPI() != filterAPI ||
                (bOutputDevices && !bInputDevices && !hasOutputs) ||
                (bInputDevices && !bOutputDevices && !hasInputs) ||
                (!hasInputs && !hasOutputs)) {
            continue;
        }

        filteredDeviceList.push_back(pDevice);
    }

    return filteredDeviceList;
}

QList<QString> SoundManager::getHostAPIList() const {
    return m_pEnumerator->getAPIs();
}

void SoundManager::closeDevices(
        [[maybe_unused]] bool sleepAfterClosing, [[maybe_unused]] bool async) {
    // sleepAfterClosing and async maybe unused depending on platform support
    // qDebug() << "SoundManager::closeDevices()";

#ifdef __LINUX__
    bool closed = false;
#endif
    if (m_pNetworkDevice->isOpen()) {
        m_pNetworkDevice->close();
    }

    for (const auto& pDevice : m_pEnumerator->queryDevices()) {
        if (pDevice->isOpen()) {
            // NOTE(rryan): As of 2009 (?) it has been safe to close() a SoundDevice
            // while callbacks are active.
            pDevice->close();
#ifdef __LINUX__
            closed = true;
#endif
        }
    }

#ifdef __LINUX__
    if (closed && sleepAfterClosing) {
        // Sleep for 5 sec to allow asynchronously sound APIs like "pulse" to free
        // its resources as well
        if (async) {
            // Async mode - the caller will wait for `devicesClosed` before
            // trying to reconfigure or reopen audio devices
            QTimer::singleShot(
                    std::chrono::seconds(kSleepSecondsAfterClosingDevice),
                    this,
                    &SoundManager::completeDevicesClosing);
            return;
        }
        // Sync mode, legacy - we sleep the current thread for 5 seconds
        QThread::sleep(kSleepSecondsAfterClosingDevice);
    } else if (!closed)
#endif
    {
        completeDevicesClosing();
    }
}

void SoundManager::completeDevicesClosing() {
    // TODO(rryan): Should we do this before SoundDevice::close()? No! Because
    // then the callback may be running when we call
    // onInputDisconnected/onOutputDisconnected.
    std::vector<SoundDevicePointer> devices = m_pEnumerator->queryDevices();
    devices.push_back(m_pNetworkDevice);

    for (const auto& pDevice : devices) {
        for (const auto& in : pDevice->inputs()) {
            // Need to tell all registered AudioDestinations for this AudioInput
            // that the input was disconnected.
            if (!isPipewireSelected()) {
                // PipeWire manages input/output configuration itself
                unconfigureInput(in);
            }
        }
        for (const auto& out: pDevice->outputs()) {
            // Need to tell all registered AudioSources for this AudioOutput
            // that the output was disconnected.
            if (!isPipewireSelected()) {
                // PipeWire manages input/output configuration itself
                unconfigureOutput(out);
            }
        }
    }

    // Indicate to the rest of Mixxx that sound is disconnected.
    m_pControlObjectSoundStatusCO->set(SOUNDMANAGER_DISCONNECTED);
    emit devicesClosed();
}

void SoundManager::clearDeviceList(bool sleepAfterClosing) {
    //qDebug() << "SoundManager::clearDeviceList()";

    // Close the devices first.
    closeDevices(sleepAfterClosing);

    // Empty out the list of devices we currently have.
    m_pErrorDevice.clear();

    // deinitialize in case of PortAudio so the devices are updated
    if (isPipewireSelected()) {
        m_pEnumerator->deinitialize();
    }
}

QList<mixxx::audio::SampleRate> SoundManager::getSampleRates(const QString& api) const {
    QList<mixxx::audio::SampleRate> samplerates =
            m_pEnumerator->getSampleRates(api == SoundManagerConfig::kAPIJack);
    if (!samplerates.empty()) {
        return samplerates;
    }

    return {
            mixxx::audio::SampleRate(44100),
            mixxx::audio::SampleRate(48000),
            mixxx::audio::SampleRate(96000),
    };
}

QList<mixxx::audio::SampleRate> SoundManager::getSampleRates() const {
    return getSampleRates(m_config.getAPI());
}

void SoundManager::queryDevices() {
    qDebug() << "SoundManager::queryDevices()";
    m_pEnumerator->initialize();
    // now tell the prefs that we updated the device list -- bkgood
#ifndef __PIPEWIRE__
    emit devicesUpdated();
#endif
}

void SoundManager::clearAndQueryDevices() {
    const bool sleepAfterClosing = true;
    clearDeviceList(sleepAfterClosing);
    queryDevices();
}

SoundDeviceStatus SoundManager::setupDevices() {
    // NOTE(rryan): Big warning: This function is concurrent with calls to
    // pushBuffer and onDeviceOutputCallback until closeDevices() below.

    qDebug() << "SoundManager::setupDevices()";
    m_pControlObjectSoundStatusCO->set(SOUNDMANAGER_CONNECTING);
    SoundDeviceStatus status = SoundDeviceStatus::Ok;
    // NOTE(rryan): Do not clear m_pClkRefDevice here. If we didn't touch the
    // SoundDevice that is the clock reference, then it is safe to leave it as
    // it was. Clearing it causes the engine to stop being processed which
    // results in a stuttering noise (sometimes a loud buzz noise at low
    // latencies) when changing devices.
    //m_pClkRefDevice = NULL;
    m_pErrorDevice.clear();
    int outputDevicesOpened = 0;
    int inputDevicesOpened = 0;

    // NOTE(rryan): Documenting for future people touching this class. If you
    // would like to remove the fact that we close all the devices first and
    // then re-open them, I'm with you! The problem is that SoundDevicePortAudio
    // and SoundManager are not thread safe and the way that mutual exclusion
    // between the Qt main thread and the PortAudio callback thread is achieved
    // is that we shut off the PortAudio callbacks for all devices by closing
    // every device first. We then update all the SoundDevice settings
    // (configured AudioInputs/AudioOutputs) and then we re-open them.
    //
    // If you want to solve this issue, you should start by separating the PA
    // callback from the logic in SoundDevicePortAudio. They should communicate
    // via message passing over a request/response FIFO.

    // Instead of clearing m_pClkRefDevice and then assigning it directly,
    // compute the new one then atomically hand off below.
    SoundDevicePointer pNewMainClockRef;

    m_audioLatencyOverloadCount.set(0);

    // load with all configured devices.
    // all found devices are removed below
    QSet<SoundDeviceId> devicesNotFound = m_config.getDevices();

    // pair is isInput, isOutput
    QVector<DeviceMode> toOpen;
    bool haveOutput = false;
    // loop over all available devices

    std::vector<SoundDevicePointer> devices = m_pEnumerator->queryDevices();

    // here some network device conditions can be separated, currently simply
    // add it to the list of other devices
    devices.push_back(m_pNetworkDevice);
    for (const auto& pDevice : devices) {
        DeviceMode mode = {pDevice, false, false};
        pDevice->clearInputs();
        pDevice->clearOutputs();
        m_pErrorDevice = pDevice;
        const auto inputs = m_config.getInputs().values(pDevice->getDeviceId());
        for (const auto& in : inputs) {
            mode.isInput = true;
            // TODO(bkgood) look into allocating this with the frames per
            // buffer value from SMConfig
            status = pDevice->addInput(AudioInputBuffer{in, m_inputBuffers.value(in)});
            if (status != SoundDeviceStatus::Ok) {
                goto closeAndError;
            }

            qInfo().noquote() << "Sound hardware input:" << describeRouting(in, pDevice);

            if (!isPipewireSelected()) {
                // PipeWire manages input/output configuration itself
                configureInput(in);
            }
        }
        QList<AudioOutput> outputs =
                m_config.getOutputs().values(pDevice->getDeviceId());

        // Statically connect the Network Device to the Sidechain
        if (pDevice->getDeviceId().name == kNetworkDeviceInternalName) {
            AudioOutput out(AudioPathType::RecordBroadcast,
                    0,
                    mixxx::audio::ChannelCount::stereo(),
                    0);
            outputs.append(out);
            if (m_config.getForceNetworkClock() && !jackApiUsed()) {
                pNewMainClockRef = pDevice;
            }
        }

        for (const auto& out : std::as_const(outputs)) {
            mode.isOutput = true;
            if (pDevice->getDeviceId().name != kNetworkDeviceInternalName) {
                haveOutput = true;
            }
            // following keeps us from asking for a channel buffer EngineMixer
            // doesn't have -- bkgood
            const CSAMPLE* pBuffer = m_registeredSources.value(out)->buffer(out).data();
            if (pBuffer == nullptr) {
                qDebug() << "AudioSource returned null for" << out.getString();
                continue;
            }

            AudioOutputBuffer aob(out, pBuffer);
            status = pDevice->addOutput(aob);
            if (status != SoundDeviceStatus::Ok) {
                goto closeAndError;
            }

            if (pDevice->getDeviceId().name != kNetworkDeviceInternalName) {
                qInfo().noquote() << "Sound hardware output:" << describeRouting(out, pDevice);
            }

            if (!m_config.getForceNetworkClock() || jackApiUsed()) {
                if (out.getType() == AudioPathType::Main) {
                    pNewMainClockRef = pDevice;
                } else if ((out.getType() == AudioPathType::Deck ||
                                   out.getType() == AudioPathType::Bus) &&
                        !pNewMainClockRef) {
                    pNewMainClockRef = pDevice;
                }
            }

            if (!isPipewireSelected()) {
                // PipeWire manages input/output configuration itself
                configureOutput(out);
            }
        }

        if (mode.isInput || mode.isOutput) {
            pDevice->setSampleRate(m_config.getSampleRate());
            pDevice->setConfigFramesPerBuffer(m_config.getFramesPerBuffer());
            toOpen.append(mode);
        }
    }

    for (const auto& mode: toOpen) {
        SoundDevicePointer pDevice = mode.pDevice;
        m_pErrorDevice = pDevice;

        // Don't use network clock unless forced with PipeWire
        // as PipeWire callbacks run even without any devices configured
        const bool isNetworkDevice = pDevice->getDeviceId().name == kNetworkDeviceInternalName;
        const bool deviceAllowedClockReference = isPipewireSelected() != isNetworkDevice;

        // If we have not yet set a clock source then we use the first
        // output pDevice
        if (pNewMainClockRef.isNull() &&
                (!haveOutput || mode.isOutput) && deviceAllowedClockReference) {
            pNewMainClockRef = pDevice;
            qWarning() << "Output sound device clock reference not set! Using"
                       << pDevice->getDisplayName();
        }

        int syncBuffers = m_config.getSyncBuffers();
        // If we are in safe mode and using experimental polling support, use
        // the default of 2 sync buffers instead.
        if (CmdlineArgs::Instance().getSafeMode() && syncBuffers == 0) {
            syncBuffers = 2;
        }
        status = pDevice->open(pNewMainClockRef == pDevice, syncBuffers);
        if (status != SoundDeviceStatus::Ok) {
            goto closeAndError;
        }
        devicesNotFound.remove(pDevice->getDeviceId());
        if (mode.isOutput) {
            ++outputDevicesOpened;
        }
        if (mode.isInput) {
            ++inputDevicesOpened;
        }
    }

    if (pNewMainClockRef) {
        qDebug() << "Using" << pNewMainClockRef->getDisplayName()
                 << "as output sound device clock reference";
    } else {
        qWarning() << "No output devices opened, no clock reference device set";
    }

    qDebug() << outputDevicesOpened << "output sound devices opened";
    qDebug() << inputDevicesOpened << "input sound devices opened";
    for (const auto& device : std::as_const(devicesNotFound)) {
        qWarning() << device << "not found";
    }

    m_pControlObjectSoundStatusCO->set(
            outputDevicesOpened > 0 ?
                    SOUNDMANAGER_CONNECTED : SOUNDMANAGER_DISCONNECTED);

    // returns OK if we were able to open all the devices the user wanted
    if (devicesNotFound.isEmpty() || pipewireSkipConfig()) {
        emit devicesSetup();
        return SoundDeviceStatus::Ok;
    }
    m_pErrorDevice = SoundDevicePointer(
            new SoundDeviceNotFound(devicesNotFound.constBegin()->name));
    return SoundDeviceStatus::ErrorDeviceCount;

closeAndError:
    const bool sleepAfterClosing = false;
    closeDevices(sleepAfterClosing);
    return status;
}

SoundDevicePointer SoundManager::getErrorDevice() const {
    return m_pErrorDevice;
}

QString SoundManager::getErrorDeviceName() const {
    SoundDevicePointer pDevice = getErrorDevice();
    if (pDevice) {
        return pDevice->getDisplayName();
    }
    return tr("a device");
}

QString SoundManager::getLastErrorMessage(SoundDeviceStatus status) const {
    QString error;
    QString deviceName(tr("a device"));
    QString detailedError(tr("An unknown error occurred"));
    SoundDevicePointer pDevice = getErrorDevice();
    if (pDevice) {
        deviceName = pDevice->getDisplayName();
        detailedError = pDevice->getError();
    }
    switch (status) {
    case SoundDeviceStatus::ErrorDuplicateOutputChannel:
        error = tr("Two outputs cannot share channels on \"%1\"").arg(deviceName);
        break;
    default:
        error = tr("Error opening \"%1\"").arg(deviceName) + "\n" + detailedError;
        break;
    }
    return error;
}

SoundManagerConfig SoundManager::getConfig() const {
    return m_config;
}

void SoundManager::closeActiveConfig(bool async) {
#ifdef Q_OS_ANDROID
    // The multi-second cool-down below is a PulseAudio workaround that Android does not
    // need: close synchronously and report back right away (also to async callers).
    Q_UNUSED(async);
    closeDevices(false, false);
    completeDevicesClosing();
    return;
#endif
    // Close open devices. After this call we will not get any more
    // onDeviceOutputCallback() or pushBuffer() calls because all the
    // SoundDevices are closed. closeDevices() blocks and can take a while.
    const bool sleepAfterClosing = true;
    closeDevices(sleepAfterClosing, async);
}

SoundDeviceStatus SoundManager::setConfig(const SoundManagerConfig& config) {
    SoundDeviceStatus status = SoundDeviceStatus::Ok;
    m_config = config;
    checkConfig();

    closeActiveConfig();

    status = setupDevices();
    if (status == SoundDeviceStatus::Ok) {
        m_config.writeToDisk();
    }
    return status;
}

void SoundManager::checkConfig() {
    if (!m_config.checkAPI()) {
        m_config.setAPI(SoundManagerConfig::kAPINone);
        m_config.loadDefaults(this, SoundManagerConfig::API | SoundManagerConfig::DEVICES);
    }
    if (!m_config.checkSampleRate(*this)) {
        m_config.setSampleRate(SoundManagerConfig::kFallbackSampleRate);
        m_config.loadDefaults(this, SoundManagerConfig::OTHER);
    }

    // Even if we have a two-deck skin, if someone has configured a deck > 2
    // then the configuration needs to know about that extra deck.
    m_config.setCorrectDeckCount(getConfiguredDeckCount());
    // latency checks itself for validity on SMConfig::setLatency()
}

namespace {
// Bluetooth outputs are switched off on Android for now: with a wired output or a USB audio
// device plugged in, Android routes every stream to it and tears the Bluetooth route down
// over and over (choppy, stopping sound), and its latency makes it useless for cueing. Only
// USB and the 3.5 mm jack are offered and auto-routed. Set to true to bring it back.
constexpr bool kBluetoothOutputEnabled = false;
// set once the user picks a buffer size in the Audio panel: automatic defaults then keep out
const ConfigKey kBufferChosenKey(QStringLiteral("[Android]"), QStringLiteral("AudioBufferChosen"));
} // namespace

void SoundManager::autoConfigureControllerAudio() {
    // Known controllers that expose a class-compliant USB audio interface.
    static const QStringList kControllerNames = {QStringLiteral("DDJ-FLX4"),
            QStringLiteral("DDJ-400"),
            QStringLiteral("Kontrol S2")};

    const QList<SoundDevicePointer> outputDevices =
            getDeviceList(m_config.getAPI(), true, false);
    // Diagnostics: which outputs Mixxx sees and which ones Android reports
    // (type + name), to route master -> Bluetooth and monitor -> wired headphones.
    for (const auto& pDevice : outputDevices) {
        qInfo() << "audio output device:" << pDevice->getDisplayName()
                << "channels:" << pDevice->getNumOutputChannels().value();
#ifdef Q_OS_ANDROID
        __android_log_print(ANDROID_LOG_INFO,
                "mixxx",
                "audio output device: '%s' channels: %d",
                pDevice->getDisplayName().toUtf8().constData(),
                static_cast<int>(pDevice->getNumOutputChannels().value()));
#endif
    }
    QStringList bluetoothNames; // product names of Android Bluetooth outputs
    QStringList usbNames;       // product names of Android USB audio outputs
#ifdef Q_OS_ANDROID
    {
        QJniObject context = QNativeInterface::QAndroidApplication::context();
        QJniObject outputs = QJniObject::callStaticObjectMethod("org/mixxx/MixxxAudio",
                "listOutputs",
                "(Landroid/content/Context;)Ljava/lang/String;",
                context.object<jobject>());
        if (outputs.isValid()) {
            const QStringList lines = outputs.toString().split('\n', Qt::SkipEmptyParts);
            for (const QString& line : lines) {
                // id|type|productName|address
                const QStringList f = line.split('|');
                if (f.size() >= 3 &&
                        (f[1].startsWith(QLatin1String("bluetooth")) ||
                                f[1].startsWith(QLatin1String("ble_")))) {
                    bluetoothNames.append(f[2]);
                } else if (f.size() >= 3 &&
                        (f[1] == QLatin1String("usb_device") ||
                                f[1] == QLatin1String("usb_headset"))) {
                    usbNames.append(f[2]);
                }
            }
        }
    }
#endif
    if (!kBluetoothOutputEnabled) {
        bluetoothNames.clear();
    }

    // Android routing: master -> Bluetooth speaker, monitor (headphones) -> wired
    // headphones. Takes precedence over the controller's own audio.
    {
        SoundDevicePointer pBluetooth;
        SoundDevicePointer pWired;
        SoundDevicePointer pUsb;
        for (const auto& pDevice : outputDevices) {
            if (pDevice->getNumOutputChannels() < 2) {
                continue;
            }
            const QString name = pDevice->getDisplayName();
            if (!pUsb) {
                for (const QString& usb : std::as_const(usbNames)) {
                    if (!usb.isEmpty() && name.startsWith(usb)) {
                        pUsb = pDevice;
                        break;
                    }
                }
                if (pUsb == pDevice) {
                    continue;
                }
            }
            if (!pBluetooth) {
                for (const QString& bt : std::as_const(bluetoothNames)) {
                    if (!bt.isEmpty() && name.startsWith(bt)) {
                        pBluetooth = pDevice;
                        break;
                    }
                }
                if (pBluetooth == pDevice) {
                    continue;
                }
            }
            // a USB headset also says "headset": it is not the 3.5 mm jack
            const bool isUsb = std::any_of(usbNames.cbegin(), usbNames.cend(), [&](const QString& usb) {
                return !usb.isEmpty() && name.startsWith(usb);
            });
            if (!pWired && !isUsb &&
                    (name.contains(QLatin1String("wired"), Qt::CaseInsensitive) ||
                            name.contains(QLatin1String("headset"), Qt::CaseInsensitive))) {
                pWired = pDevice;
            }
        }
        // Android's audio policy sends ALL media to wired headphones as soon as they
        // are plugged in: a stream aimed at the Bluetooth speaker is disconnected
        // and restarted in a loop. So with wired headphones, use them for everything.
        const auto routeTo = [this](const SoundDevicePointer& pMain,
                                     const SoundDevicePointer& pHead,
                                     int headChannelBase) {
            m_config.clearOutputs();
            m_config.addOutput(pMain->getDeviceId(),
                    AudioOutput(AudioPathType::Main,
                            0,
                            mixxx::audio::ChannelCount::stereo(),
                            0));
            if (pHead) {
                m_config.addOutput(pHead->getDeviceId(),
                        AudioOutput(AudioPathType::Headphones,
                                headChannelBase,
                                mixxx::audio::ChannelCount::stereo(),
                                0));
            }
            const auto rate = sampleRateFor(pMain);
            if (getSampleRates(m_config.getAPI()).contains(rate)) {
                m_config.setSampleRate(rate);
            }
        };
        // A DJ controller with its own audio interface (e.g. DDJ-FLX4) already has a master
        // and a headphone output: use those instead of the phone's jack, unless a
        // Bluetooth speaker takes the master.
        bool controllerPresent = false;
        for (const auto& pDevice : outputDevices) {
            for (const auto& known : kControllerNames) {
                if (pDevice->getNumOutputChannels() >= 2 &&
                        pDevice->getDisplayName().contains(known, Qt::CaseInsensitive)) {
                    controllerPresent = true;
                }
            }
        }
        const char* routing = nullptr;
        if (pBluetooth && pUsb) {
            // Master on the Bluetooth speaker, monitor on a USB audio device (its own
            // headphone output). Android keeps a USB audio route separate from
            // Bluetooth; the 3.5 mm jack cannot do this (it drags Bluetooth along).
            routeTo(pBluetooth, pUsb, pUsb->getNumOutputChannels() >= 4 ? 2 : 0);
            routing = "main -> Bluetooth, monitor -> USB audio device";
        } else if (controllerPresent) {
            // Leave `routing` unset: the controller routing further below takes over.
        } else if (pBluetooth && pWired) {
            // Bluetooth speaker + wired headphones: Android couples both routes (a second
            // stream always drags the Bluetooth one to the wired output), so only the
            // master is opened, pinned to the Bluetooth speaker.
            // Tried and measured on the POCO X5 Pro: master on Bluetooth (MEDIA) + monitor on
            // the jack (ALARM) does not work. With the jack plugged, Android sends BOTH
            // streams to the jack and recreates its audio patch every ~0.45 s (choppy sound).
            routeTo(pBluetooth, SoundDevicePointer(), 0);
            routing = "main -> Bluetooth (wired headphones plugged, no separate monitor)";
        } else if (pUsb && pWired) {
            // USB audio device + 3.5 mm jack, no Bluetooth: master on USB, monitor on the
            // jack. Both can play at once only because the jack stream is opened with
            // usage ALARM (see needsAlarmUsageForJack in sounddeviceportaudio.cpp);
            // two MEDIA streams would both be sent to USB by Android's audio policy.
            routeTo(pUsb, pWired, 0);
            routing = "main -> USB audio device, monitor -> 3.5 mm jack (usage ALARM)";
        } else if (pUsb) {
            // Only a USB audio device: everything goes there. Android sends all media to it,
            // so a stream left on the speaker is disconnected and reopened without end
            // (clicks). With 4 channels it also takes the monitor.
            const bool hasHeadphones = pUsb->getNumOutputChannels() >= 4;
            routeTo(pUsb, hasHeadphones ? pUsb : SoundDevicePointer(), 2);
            routing = "USB audio device";
        } else if (pWired) {
            routeTo(pWired, SoundDevicePointer(), 0);
            routing = "wired headphones for everything";
        } else if (pBluetooth) {
            routeTo(pBluetooth, SoundDevicePointer(), 0);
            routing = "main -> Bluetooth";
        }
        if (routing) {
#ifdef Q_OS_ANDROID
            __android_log_print(ANDROID_LOG_INFO, "mixxx", "audio routing: %s", routing);
            {
                QJniObject ctx = QNativeInterface::QAndroidApplication::context();
                QJniObject::callStaticMethod<void>("org/mixxx/MixxxDiag",
                        "start",
                        "(Landroid/content/Context;)V",
                        ctx.object<jobject>());
            }
#endif
            qInfo() << "audio routing:" << routing;
            return;
        }
    }

    SoundDevicePointer pController;
    for (const auto& pDevice : outputDevices) {
        if (pDevice->getNumOutputChannels() < 2) {
            continue;
        }
        const QString name = pDevice->getDisplayName();
        for (const auto& known : kControllerNames) {
            if (name.contains(known, Qt::CaseInsensitive)) {
                pController = pDevice;
                break;
            }
        }
        if (pController) {
            break;
        }
    }

    if (!pController) {
        // No controller connected: make sure there is *some* output so that
        // the phone/PC speaker works (previous config may point to the
        // controller that was unplugged).
        if (!kBluetoothOutputEnabled) {
            // A configuration saved while Bluetooth was usable must not keep sending the audio
            // to a Bluetooth speaker.
            auto& outputs = m_config.getOutputsRef();
            for (auto it = outputs.begin(); it != outputs.end();) {
                it = outputKind(it.key().name) == QLatin1String("bluetooth") ? outputs.erase(it)
                                                                              : std::next(it);
            }
        }
        if (m_config.getOutputs().isEmpty()) {
            m_config.loadDefaults(this, SoundManagerConfig::DEVICES);
        }
        return;
    }

    const SoundDeviceId id = pController->getDeviceId();
    const bool hasHeadphones = pController->getNumOutputChannels() >= 4;

    // The controller's audio is USB, which on a phone goes through Android's shared mixer and
    // cuts out with a small buffer: use the largest one (4096 frames, 93 ms at 44.1 kHz) by default, unless the user
    // picked a size in the Audio panel.
    if (!m_pConfig->getValue<bool>(kBufferChosenKey, false) &&
            m_config.getAudioBufferSizeIndex() < SoundManagerConfig::kMaxAudioBufferSizeIndex) {
        m_config.setAudioBufferSizeIndex(SoundManagerConfig::kMaxAudioBufferSizeIndex);
    }

    // Already configured as we want it? Then leave the user's settings alone.
    bool mainOk = false;
    const auto outputs = m_config.getOutputs();
    for (auto it = outputs.constFind(id); it != outputs.constEnd() && it.key() == id; ++it) {
        if (it.value().getType() == AudioPathType::Main) {
            mainOk = true;
        }
    }
    if (mainOk) {
        return;
    }

    qDebug() << "SoundManager: controller audio detected, auto-configuring:"
             << pController->getDisplayName();
    m_config.clearOutputs();
    m_config.addOutput(id,
            AudioOutput(AudioPathType::Main, 0, mixxx::audio::ChannelCount::stereo(), 0));
    if (hasHeadphones) {
        m_config.addOutput(id,
                AudioOutput(AudioPathType::Headphones,
                        2,
                        mixxx::audio::ChannelCount::stereo(),
                        0));
    }
    const auto rate = sampleRateFor(pController);
    if (getSampleRates(m_config.getAPI()).contains(rate)) {
        m_config.setSampleRate(rate);
    }
}

namespace {
const ConfigKey kAutoRoutingKey(QStringLiteral("[Android]"), QStringLiteral("AudioRoutingAuto"));
const ConfigKey kSampleRateKey(QStringLiteral("[Android]"), QStringLiteral("AudioSampleRate"));


#ifdef Q_OS_ANDROID
// "type|productName|address" lines of the audio outputs Android currently reports.
QString androidOutputsSignature() {
    QJniObject context = QNativeInterface::QAndroidApplication::context();
    QJniObject outputs = QJniObject::callStaticObjectMethod("org/mixxx/MixxxAudio",
            "listOutputsSilent",
            "(Landroid/content/Context;)Ljava/lang/String;",
            context.object<jobject>());
    return outputs.isValid() ? outputs.toString() : QString();
}

// The same list as seen by the hot-plug watcher: with Bluetooth switched off, a Bluetooth
// speaker connecting or dropping must not re-route (and briefly cut) the audio.
QString watchedOutputsSignature() {
    QString signature = androidOutputsSignature();
    if (kBluetoothOutputEnabled) {
        return signature;
    }
    QStringList kept;
    const QStringList lines = signature.split('\n', Qt::SkipEmptyParts);
    for (const QString& line : lines) {
        if (!line.startsWith(QLatin1String("bluetooth")) && !line.startsWith(QLatin1String("ble_"))) {
            kept.append(line);
        }
    }
    return kept.join('\n');
}
#endif
} // namespace

int SoundManager::preferredSampleRate() const {
    // 44.1 kHz unless the user picked something else (the phone's own rate is 48 kHz, which
    // 'Auto' gives; it cut out more in practice).
    return m_pConfig->getValue<int>(kSampleRateKey, 44100);
}

void SoundManager::setPreferredSampleRate(int hz) {
    m_pConfig->setValue(kSampleRateKey, hz);
}

mixxx::audio::SampleRate SoundManager::sampleRateFor(const SoundDevicePointer& pDevice) const {
    const int preferred = preferredSampleRate();
    if (preferred > 0) {
        const mixxx::audio::SampleRate rate(preferred);
        if (getSampleRates(m_config.getAPI()).contains(rate)) {
            return rate;
        }
    }
    return pDevice->getDefaultSampleRate();
}

bool SoundManager::autoRoutingEnabled() const {
    return m_pConfig->getValue<bool>(kAutoRoutingKey, true);
}

void SoundManager::setAutoRoutingEnabled(bool enabled) {
    m_pConfig->setValue(kAutoRoutingKey, enabled);
}

SoundDeviceStatus SoundManager::applyAutoRouting() {
    closeDevices(false, false);
    completeDevicesClosing();
    checkConfig();
    autoConfigureControllerAudio();
    const SoundDeviceStatus status = setupDevices();
    if (status == SoundDeviceStatus::Ok) {
        m_config.writeToDisk();
    }
    emit routingChanged();
    return status;
}

bool SoundManager::bluetoothOutputEnabled() {
    return kBluetoothOutputEnabled;
}

QString SoundManager::outputKind(const QString& deviceDisplayName) {
    // PortAudioEnumerator names built-in routes "<product>: <friendly type>".
    if (deviceDisplayName.contains(QLatin1String(": Wired"), Qt::CaseInsensitive)) {
        return QStringLiteral("jack");
    }
    if (deviceDisplayName.contains(QLatin1String(": Speaker"), Qt::CaseInsensitive) ||
            deviceDisplayName.contains(QLatin1String(": Earpiece"), Qt::CaseInsensitive)) {
        return QStringLiteral("speaker");
    }
    if (deviceDisplayName.contains(QLatin1String(": HDMI"), Qt::CaseInsensitive)) {
        return QStringLiteral("hdmi");
    }
#ifdef Q_OS_ANDROID
    // USB / Bluetooth devices carry no suffix: match the product name against Android's list.
    const QStringList lines = androidOutputsSignature().split('\n', Qt::SkipEmptyParts);
    for (const QString& line : lines) {
        const QStringList f = line.split('|');
        if (f.size() < 2 || f[1].isEmpty() || !deviceDisplayName.startsWith(f[1])) {
            continue;
        }
        if (f[0].startsWith(QLatin1String("usb_"))) {
            return QStringLiteral("usb");
        }
        if (f[0].startsWith(QLatin1String("bluetooth")) || f[0].startsWith(QLatin1String("ble_"))) {
            return QStringLiteral("bluetooth");
        }
    }
#endif
    return QStringLiteral("other");
}

void SoundManager::startDeviceWatch() {
#ifdef Q_OS_ANDROID
    m_deviceSignature = watchedOutputsSignature();
    m_pendingDeviceSignature = m_deviceSignature;
    m_pDeviceWatchTimer = new QTimer(this);
    m_pDeviceWatchTimer->setInterval(1500);
    connect(m_pDeviceWatchTimer, &QTimer::timeout, this, &SoundManager::onDeviceWatchTick);
    m_pDeviceWatchTimer->start();
#endif
}

void SoundManager::onDeviceWatchTick() {
#ifdef Q_OS_ANDROID
    const QString now = watchedOutputsSignature();
    if (now == m_deviceSignature) {
        m_pendingDeviceSignature = now;
        m_pendingDeviceTicks = 0;
        return;
    }
    // A device appears in several steps (USB first, then its audio route): only act once
    // the list has stopped changing for two consecutive ticks.
    if (now != m_pendingDeviceSignature) {
        m_pendingDeviceSignature = now;
        m_pendingDeviceTicks = 0;
        return;
    }
    if (++m_pendingDeviceTicks < 2) {
        return;
    }
    m_deviceSignature = now;
    m_pendingDeviceTicks = 0;
    onAndroidAudioDevicesChanged();
#endif
}

void SoundManager::onAndroidAudioDevicesChanged() {
#ifdef Q_OS_ANDROID
    __android_log_print(ANDROID_LOG_INFO, "mixxx", "audio devices changed: re-routing");
#endif
    // Close everything, re-enumerate (PortAudio only scans at initialization), validate the
    // saved config against the new device list, route again and reopen.
    closeDevices(false, false);
    completeDevicesClosing();
    m_pEnumerator->deinitialize();
    m_pErrorDevice.clear();
    queryDevices();
    devicesEnumerated();
    checkConfig();
    if (autoRoutingEnabled()) {
        autoConfigureControllerAudio();
    }
    const SoundDeviceStatus status = setupDevices();
    if (status == SoundDeviceStatus::Ok) {
        m_config.writeToDisk();
    } else {
        qWarning() << "SoundManager: re-routing after an audio device change failed:"
                   << static_cast<int>(status);
    }
    emit routingChanged();
}

void SoundManager::onDeviceOutputCallback(const SINT iFramesPerBuffer) {
    // Produce a block of samples for output. EngineMixer expects stereo
    // samples so multiply iFramesPerBuffer by 2.
    m_pEngineMixer->process(iFramesPerBuffer * 2);
}

void SoundManager::pushInputBuffer(const AudioInput& input, const SINT iFramesPerBuffer) {
    CSAMPLE* pInputBuffer = m_inputBuffers.value(input);
    for (auto it = m_registeredDestinations.constFind(input);
            it != m_registeredDestinations.constEnd() && it.key() == input;
            ++it) {
        it.value()->receiveBuffer(input, pInputBuffer, iFramesPerBuffer);
    }
}
void SoundManager::pushInputBuffers(const QList<AudioInputBuffer>& inputs,
                                    const SINT iFramesPerBuffer) {
   for (QList<AudioInputBuffer>::ConstIterator i = inputs.begin(),
                 e = inputs.end(); i != e; ++i) {
        const AudioInputBuffer& in = *i;
        CSAMPLE* pInputBuffer = in.getBuffer();
        for (auto it = m_registeredDestinations.constFind(in);
                it != m_registeredDestinations.constEnd() && it.key() == in;
                ++it) {
            it.value()->receiveBuffer(in, pInputBuffer, iFramesPerBuffer);
        }
   }
}

void SoundManager::writeProcess(SINT framesPerBuffer) const {
    for (const auto& pDevice : m_pEnumerator->queryDevices()) {
        if (pDevice) {
            pDevice->writeProcess(framesPerBuffer);
        }
    }
    m_pNetworkDevice->writeProcess(framesPerBuffer);
}

void SoundManager::readProcess(SINT framesPerBuffer) const {
    for (const auto& pDevice : m_pEnumerator->queryDevices()) {
        if (pDevice) {
            pDevice->readProcess(framesPerBuffer);
        }
    }
    m_pNetworkDevice->readProcess(framesPerBuffer);
}

void SoundManager::registerOutput(const AudioOutput& output, AudioSource* src) {
    VERIFY_OR_DEBUG_ASSERT(!m_registeredSources.contains(output)) {
        return;
    }
    m_registeredSources.insert(output, src);
    emit outputRegistered(output, src);
}

void SoundManager::registerInput(const AudioInput& input, AudioDestination* dest) {
    // Vinyl control inputs are registered twice, once for timecode and once for
    // passthrough, each with different outputs. So unlike outputs, do not assert
    // that the input has not been registered yet.
    m_registeredDestinations.insert(input, dest);

    if (!m_inputBuffers.contains(input)) {
        m_inputBuffers.insert(input, SampleUtil::alloc(kMaxEngineSamples));
    }

    emit inputRegistered(input, dest);
}

QList<AudioOutput> SoundManager::registeredOutputs() const {
    return m_registeredSources.keys();
}

QList<AudioInput> SoundManager::registeredInputs() const {
    return m_registeredDestinations.keys();
}

void SoundManager::setConfiguredDeckCount(int count) {
    if (getConfiguredDeckCount() == count) {
        // Unchanged
        return;
    }
    m_config.setDeckCount(count);
    checkConfig();
    m_config.writeToDisk();
}

int SoundManager::getConfiguredDeckCount() const {
    return m_config.getDeckCount();
}

void SoundManager::processUnderflowHappened(SINT framesPerBuffer) {
    if (m_underflowUpdateCount == 0) {
        if (m_underflowHappened.loadRelaxed()) {
            m_audioLatencyOverload.set(1.0);
            m_audioLatencyOverloadCount.set(
                    m_audioLatencyOverloadCount.get() + 1);
            m_underflowUpdateCount = CPU_OVERLOAD_DURATION *
                    m_config.getSampleRate() / framesPerBuffer / 1000;

            m_underflowHappened = 0; // resetting here is not thread safe,
                                     // but that is OK, because we count only
                                     // 1 underflow each 500 ms
        } else {
            m_audioLatencyOverload.set(0.0);
        }
    } else {
        --m_underflowUpdateCount;
    }
}

void SoundManager::addDevice(SoundDevicePointer pDevice) {
    qDebug() << "SoundManager::addDevice" << pDevice->getDisplayName();
    emit deviceAdded(pDevice);
}

void SoundManager::removeDevice(SoundDevicePointer pDevice) {
    qDebug() << "SoundManager::removeDevice" << pDevice->getDisplayName();
    emit deviceRemoved(pDevice);
}

void SoundManager::updateDeviceChannels(SoundDevicePointer pDevice) {
    emit deviceChannelsUpdated(pDevice);
}

void SoundManager::configureInput(const AudioInput& input) {
    // Check if any AudioDestination is registered for this AudioInput
    // and call the onInputConnected method.
    qWarning() << "SoundManager::configureInput";
    auto [first, last] = m_registeredDestinations.equal_range(input);

    for (auto it = first; it != last; ++it) {
        it.value()->onInputConfigured(input);
        m_pEngineMixer->onInputConnected(input);
    }
}

void SoundManager::unconfigureInput(const AudioInput& input) {
    qWarning() << "SoundManager::unconfigureInput";
    auto [first, last] = m_registeredDestinations.equal_range(input);
    for (auto it = first; it != last; ++it) {
        it.value()->onInputUnconfigured(input);
        m_pEngineMixer->onInputDisconnected(input);
    }
}

void SoundManager::configureOutput(const AudioOutput& output) {
    // Check if any AudioSource is registered for this AudioOutput and
    // call the onOutputConnected method.
    qWarning() << "SoundManager::configureOutput";
    m_registeredSources.value(output)->onOutputConnected(output);
}

void SoundManager::unconfigureOutput(const AudioOutput& output) {
    qWarning() << "SoundManager::unconfigureOutput";
    m_registeredSources.value(output)->onOutputDisconnected(output);
}

void SoundManager::devicesEnumerated() {
    qDebug() << "SoundManager::devicesEnumerated";
    for (const auto& device : m_pEnumerator->queryDevices()) {
        qDebug() << device->getDisplayName();
    }

    // currently PipeWire has no sane default device options, we need to obtain
    // it from metadata, and select it in SoundManagerConfig::loadDefaults
    if (!m_config.validateDevices() && !isPipewireSelected()) {
        qDebug() << "!m_config.validateDevices()";
        m_config.loadDefaults(this, SoundManagerConfig::DEVICES);
    }
}

void SoundManager::invalidateConfig() {
    qDebug() << "SoundManager::invalidateConfig";
    emit configInvalidated();
}
