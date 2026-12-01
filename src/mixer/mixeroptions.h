#pragma once

#include <QObject>
#include <memory>

#include "preferences/usersettings.h"

class ControlPushButton;

/// The options of the touch mixer of NahualDeck, `[NdMixer],big_eq` and
/// `[NdMixer],wide` (0 or 1). They are saved as soon as they change: Android may end the
/// app without the clean shutdown that saves ordinary persistent controls.
class MixerOptions : public QObject {
    Q_OBJECT
  public:
    explicit MixerOptions(UserSettingsPointer pConfig, QObject* pParent = nullptr);
    ~MixerOptions() override;

  private:
    std::unique_ptr<ControlPushButton> create(const QString& item);

    UserSettingsPointer m_pConfig;
    std::unique_ptr<ControlPushButton> m_pBigEq;
    std::unique_ptr<ControlPushButton> m_pWide;
};
