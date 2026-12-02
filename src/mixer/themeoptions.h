#pragma once

#include <QObject>
#include <memory>
#include <vector>

#include "preferences/usersettings.h"

class ControlObject;

/// The colours of the touch screens of NahualDeck: `[NdTheme],accent1` (deck 1),
/// `[NdTheme],accent2` (deck 2) and `[NdTheme],brand`. Each one is a number 0xRRGGBB.
/// They are saved as soon as they change: Android may end the app without the clean
/// shutdown that saves ordinary persistent controls.
class ThemeOptions : public QObject {
    Q_OBJECT
  public:
    static constexpr int kDefaultAccent1 = 0x6a9fd8;
    static constexpr int kDefaultAccent2 = 0xd49a6e;
    static constexpr int kDefaultBrand = 0x62bfa9;

    explicit ThemeOptions(UserSettingsPointer pConfig, QObject* pParent = nullptr);
    ~ThemeOptions() override;

    /// keeps the colour inside 0x000000 to 0xFFFFFF; anything else becomes `fallback`
    static int sanitize(double value, int fallback);

  private:
    void create(const QString& item, int fallback);

    UserSettingsPointer m_pConfig;
    std::vector<std::unique_ptr<ControlObject>> m_controls;
};
