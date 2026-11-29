#pragma once

#include <QObject>
#include <QString>
#include <QTimer>
#include <functional>
#include <memory>

class ControlObject;
class ControlPotmeter;

/// The bank of eight samples shared by the SAMPLER pads of both decks. It uses the
/// samplers [Sampler1] to [Sampler8] and adds what the pads need:
///
///  - the audio chosen for a pad is copied into the settings folder, so the bank does
///    not depend on a USB stick staying plugged in;
///  - the bank is saved as soon as it changes (Android may end the app without a
///    clean shutdown, which is when Mixxx would otherwise save it);
///  - `[NdSamples],volume` sets the level of the whole bank, and is remembered;
///  - `[NdSamples],pick` = n asks the screen to choose the audio of pad n, which is
///    how a controller loads an empty pad.
class PadSamples : public QObject {
    Q_OBJECT
  public:
    static constexpr int kNumPads = 8;
    /// Part of the path of every copy, used to keep them out of the library lists
    static const QString kFolderName;

    explicit PadSamples(std::function<void()> saveBank, QObject* pParent = nullptr);
    ~PadSamples() override;

    /// Copies `source` into the samples folder under `settingsPath` and returns the
    /// path of the copy, or an empty string if it could not be copied. The same audio
    /// is only stored once; another one with the same name gets a numbered name.
    static QString importFile(const QString& settingsPath, const QString& source);

  private:
    void applyVolume(double volume);

    std::function<void()> m_saveBank;
    std::unique_ptr<ControlPotmeter> m_pVolume;
    std::unique_ptr<ControlObject> m_pPick;
    QTimer m_saveTimer;
};
