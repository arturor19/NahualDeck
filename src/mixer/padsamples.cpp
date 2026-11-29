#include "mixer/padsamples.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QtDebug>

#include "control/controlobject.h"
#include "control/controlpotmeter.h"
#include "mixer/playerinfo.h"
#include "moc_padsamples.cpp"

namespace {

const QString kGroup = QStringLiteral("[NdSamples]");
constexpr int kSaveDelayMillis = 500;

QString samplerGroup(int pad) {
    return QStringLiteral("[Sampler%1]").arg(pad);
}

QByteArray digestOf(const QString& path) {
    QFile file(path);
    QCryptographicHash hash(QCryptographicHash::Sha1);
    if (!file.open(QIODevice::ReadOnly) || !hash.addData(&file)) {
        return QByteArray();
    }
    return hash.result();
}

bool sameContent(const QString& first, const QString& second) {
    if (QFileInfo(first).size() != QFileInfo(second).size()) {
        return false;
    }
    const QByteArray digest = digestOf(first);
    return !digest.isEmpty() && digest == digestOf(second);
}

} // namespace

const QString PadSamples::kFolderName = QStringLiteral("nahual_samples");

PadSamples::PadSamples(std::function<void()> saveBank, QObject* pParent)
        : QObject(pParent),
          m_saveBank(std::move(saveBank)),
          m_pVolume(std::make_unique<ControlPotmeter>(
                  ConfigKey(kGroup, QStringLiteral("volume")),
                  0.0,
                  1.0,
                  false, // out of bounds
                  true,  // ignore no-ops
                  false, // track
                  true,  // persist
                  1.0)),
          // writing the same number twice has to be noticed both times
          m_pPick(std::make_unique<ControlObject>(
                  ConfigKey(kGroup, QStringLiteral("pick")), false)) {
    connect(m_pVolume.get(),
            &ControlObject::valueChanged,
            this,
            &PadSamples::applyVolume);
    applyVolume(m_pVolume->get());

    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(kSaveDelayMillis);
    connect(&m_saveTimer, &QTimer::timeout, this, [this]() {
        if (m_saveBank) {
            m_saveBank();
        }
    });
    connect(&PlayerInfo::instance(),
            &PlayerInfo::trackChanged,
            this,
            [this](const QString& group, const TrackPointer&, const TrackPointer&) {
                if (group.startsWith(QLatin1String("[Sampler"))) {
                    m_saveTimer.start();
                }
            });
}

PadSamples::~PadSamples() = default;

void PadSamples::applyVolume(double volume) {
    for (int pad = 1; pad <= kNumPads; ++pad) {
        ControlObject::set(ConfigKey(samplerGroup(pad), QStringLiteral("volume")), volume);
    }
}

// static
QString PadSamples::importFile(const QString& settingsPath, const QString& source) {
    const QFileInfo sourceInfo(source);
    if (!sourceInfo.isFile()) {
        qWarning() << "PadSamples: not a file:" << source;
        return QString();
    }
    const QDir folder(QDir(settingsPath).filePath(kFolderName));
    if (!folder.mkpath(QStringLiteral("."))) {
        qWarning() << "PadSamples: cannot create" << folder.path();
        return QString();
    }
    if (sourceInfo.canonicalPath() == folder.canonicalPath()) {
        return sourceInfo.canonicalFilePath(); // already one of the copies
    }
    const QString suffix = sourceInfo.suffix().isEmpty()
            ? QString()
            : QStringLiteral(".") + sourceInfo.suffix();
    for (int number = 1; number < 1000; ++number) {
        const QString name = sourceInfo.completeBaseName() +
                (number > 1 ? QStringLiteral(" (%1)").arg(number) : QString()) + suffix;
        const QString target = folder.filePath(name);
        if (!QFileInfo::exists(target)) {
            // under another name until it is complete
            const QString partial = target + QStringLiteral(".part");
            QFile::remove(partial);
            if (!QFile::copy(source, partial) || !QFile::rename(partial, target)) {
                qWarning() << "PadSamples: cannot copy" << source;
                QFile::remove(partial);
                return QString();
            }
            return QFileInfo(target).canonicalFilePath();
        }
        if (sameContent(source, target)) {
            return QFileInfo(target).canonicalFilePath();
        }
    }
    return QString();
}
