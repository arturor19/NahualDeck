#include "mixer/mixeroptions.h"

#include "control/controlpushbutton.h"
#include "moc_mixeroptions.cpp"

namespace {
const QString kGroup = QStringLiteral("[NdMixer]");
} // namespace

MixerOptions::MixerOptions(UserSettingsPointer pConfig, QObject* pParent)
        : QObject(pParent),
          m_pConfig(std::move(pConfig)),
          m_pBigEq(create(QStringLiteral("big_eq"))),
          m_pWide(create(QStringLiteral("wide"))) {
}

MixerOptions::~MixerOptions() = default;

std::unique_ptr<ControlPushButton> MixerOptions::create(const QString& item) {
    const ConfigKey key(kGroup, item);
    auto pControl = std::make_unique<ControlPushButton>(key);
    pControl->setButtonMode(mixxx::control::ButtonMode::Toggle);
    pControl->set(m_pConfig->getValue(key, 0) > 0 ? 1 : 0);
    connect(pControl.get(),
            &ControlObject::valueChanged,
            this,
            [this, key](double value) {
                m_pConfig->setValue(key, value > 0 ? 1 : 0);
                m_pConfig->save();
            });
    return pControl;
}
