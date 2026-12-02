#include "mixer/themeoptions.h"

#include <cmath>

#include "control/controlobject.h"
#include "moc_themeoptions.cpp"
#include "util/fpclassify.h"

namespace {
const QString kGroup = QStringLiteral("[NdTheme]");
} // namespace

ThemeOptions::ThemeOptions(UserSettingsPointer pConfig, QObject* pParent)
        : QObject(pParent),
          m_pConfig(std::move(pConfig)) {
    create(QStringLiteral("accent1"), kDefaultAccent1);
    create(QStringLiteral("accent2"), kDefaultAccent2);
    create(QStringLiteral("brand"), kDefaultBrand);
}

ThemeOptions::~ThemeOptions() = default;

int ThemeOptions::sanitize(double value, int fallback) {
    if (!util_isfinite(value) || value < 0 || value > 0xFFFFFF) {
        return fallback;
    }
    return static_cast<int>(std::lround(value));
}

void ThemeOptions::create(const QString& item, int fallback) {
    const ConfigKey key(kGroup, item);
    auto pControl = std::make_unique<ControlObject>(key);
    pControl->set(sanitize(m_pConfig->getValue(key, fallback), fallback));
    connect(pControl.get(),
            &ControlObject::valueChanged,
            this,
            [this, key, fallback](double value) {
                m_pConfig->setValue(key, sanitize(value, fallback));
                m_pConfig->save();
            });
    m_controls.push_back(std::move(pControl));
}
