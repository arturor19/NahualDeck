#include "widget/dlgbeateditor.h"

#include <QCheckBox>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QStyle>
#include <QVBoxLayout>
#include <cmath>

#include "control/controlproxy.h"
#include "mixer/playerinfo.h"
#include "moc_dlgbeateditor.cpp"
#include "track/track.h"

namespace {
constexpr int kSaveDelayMillis = 700;
constexpr int kConfirmMillis = 3000;

// The look of NahualDeck (dark, rounded, one accent per deck: blue the first, orange the second)
QString styleFor(const QString& accent) {
    QString css = QStringLiteral(R"(
QDialog#BeatEditor { background: #0f1317; }
QDialog#BeatEditor QLabel { color: #e8edf2; font-size: 13px; }
QDialog#BeatEditor QLabel#bpm { color: #f2f5f7; }
QDialog#BeatEditor QLabel#zoomLabel { color: #8b96a3; }
QDialog#BeatEditor QLabel#warning {
    color: #f0b84a; background: #2a2112; border: 1px solid #6b5420;
    border-radius: 9px; padding: 7px 10px; font-size: 12px; font-weight: 600;
}
QDialog#BeatEditor QGroupBox {
    background: #141a20; border: 1px solid #232b34; border-radius: 12px;
    margin-top: 12px; padding: 16px 10px 10px 10px;
}
QDialog#BeatEditor QGroupBox::title {
    subcontrol-origin: margin; subcontrol-position: top left;
    left: 14px; padding: 0 6px; color: #8b96a3; font-size: 11px; font-weight: 700;
    background: #0f1317; border-radius: 4px;
}
QDialog#BeatEditor QPushButton {
    background: #1b222a; color: #e8edf2; border: 1px solid #2d3743;
    border-radius: 9px; padding: 0 10px; min-height: 34px; font-size: 13px; font-weight: 600;
}
QDialog#BeatEditor QPushButton:hover { background: #232c36; border-color: ACCENT; }
QDialog#BeatEditor QPushButton:pressed { background: ACCENT; color: #0b0d10; border-color: ACCENT; }
QDialog#BeatEditor QPushButton:checked { background: ACCENT; color: #0b0d10; border-color: ACCENT; }
QDialog#BeatEditor QPushButton:disabled { background: #12171c; color: #566170; border-color: #1f2730; }
QDialog#BeatEditor QPushButton#zoom_out, QDialog#BeatEditor QPushButton#zoom_in {
    min-width: 40px; max-width: 40px; font-size: 16px;
}
QDialog#BeatEditor QPushButton#fit { border-color: ACCENT; color: ACCENT; }
QDialog#BeatEditor QPushButton#fit:pressed { color: #0b0d10; }
QDialog#BeatEditor QPushButton#verify { border-color: ACCENT; color: ACCENT; }
QDialog#BeatEditor QPushButton#verify:pressed { color: #0b0d10; }
QDialog#BeatEditor QPushButton#verify[verified="true"] {
    background: #1d3a30; border-color: #62bfa9; color: #8fe3cd;
}
QDialog#BeatEditor QPushButton#lock { background: #2a2112; border-color: #6b5420; color: #f0b84a; }
QDialog#BeatEditor QCheckBox { color: #e8edf2; font-size: 13px; spacing: 9px; }
QDialog#BeatEditor QCheckBox::indicator {
    width: 18px; height: 18px; border-radius: 5px; border: 2px solid #4a5561; background: #0f1317;
}
QDialog#BeatEditor QCheckBox::indicator:checked { background: ACCENT; border-color: ACCENT; }
)");
    return css.replace(QStringLiteral("ACCENT"), accent);
}
} // namespace

DlgBeatEditor::DlgBeatEditor(
        const QString& group, UserSettingsPointer pConfig, QWidget* pParent)
        : QDialog(pParent),
          m_group(group),
          m_deckNumber(group == QStringLiteral("[Channel2]") ? 2 : 1) {
    // English, like the rest of NahualDeck. Spanish when it is chosen for Mixxx
    const QString locale = pConfig
            ? pConfig->getValueString(ConfigKey("[Config]", "Locale"))
            : QString();
    m_spanish = locale.startsWith(QLatin1String("es"));

    // over the main window, without blocking it
    setWindowFlag(Qt::Tool);
    setModal(false);
    const TrackPointer pTrack = PlayerInfo::instance().getTrackInfo(m_group);
    setWindowTitle(text("Beat grid · Deck %1", "Rejilla de beats · Deck %1").arg(m_deckNumber) +
            (pTrack ? QStringLiteral(" · ") + pTrack->getTitle() : QString()));

    setObjectName(QStringLiteral("BeatEditor"));
    setStyleSheet(styleFor(m_deckNumber == 2 ? QStringLiteral("#d49a6e")
                                             : QStringLiteral("#6a9fd8")));
    setMinimumWidth(780);

    auto* pMain = new QVBoxLayout(this);
    pMain->setContentsMargins(18, 16, 18, 18);
    pMain->setSpacing(8);
    const auto row = [pMain](const QString& title = QString()) {
        QWidget* pBox = title.isEmpty() ? new QWidget() : new QGroupBox(title.toUpper());
        auto* pLayout = new QHBoxLayout(pBox);
        pLayout->setSpacing(8);
        if (title.isEmpty()) {
            pLayout->setContentsMargins(0, 0, 0, 0);
        }
        pMain->addWidget(pBox);
        return pLayout;
    };

    auto* pHeader = row();
    m_pBpm = new QLabel(this);
    m_pBpm->setObjectName(QStringLiteral("bpm"));
    m_pBpm->setTextFormat(Qt::RichText);
    pHeader->addWidget(m_pBpm);
    pHeader->addStretch();
    m_pLock = button("lock", text("BPM locked · unlock", "BPM bloqueado · liberar"));
    pHeader->addWidget(m_pLock);
    m_pVerify = button("verify", QString());
    pHeader->addWidget(m_pVerify);
    m_pUndo = pulseButton("undo", text("Undo", "Deshacer"), "beats_undo_adjustment", true);
    pHeader->addWidget(m_pUndo);

    auto* pView = row();
    m_pDrag = new QCheckBox(text("Dragging the waveform moves the grid",
                                    "Arrastrar la onda mueve la rejilla"),
            this);
    m_pDrag->setObjectName(QStringLiteral("drag"));
    m_pDrag->setFocusPolicy(Qt::NoFocus);
    pView->addWidget(m_pDrag);
    pView->addStretch();
    auto* pZoomLabel = new QLabel(text("Zoom", "Zoom"), this);
    pZoomLabel->setObjectName(QStringLiteral("zoomLabel"));
    pView->addWidget(pZoomLabel);
    pView->addWidget(pulseButton("zoom_out", QStringLiteral("−"), "waveform_zoom_down", false));
    pView->addWidget(pulseButton("zoom_in", QStringLiteral("+"), "waveform_zoom_up", false));

    auto* pListen = row(text("Listen and move around", "Escuchar y moverse"));
    pListen->addWidget(pulseButton("bar_back",
            text("« 1 bar", "« 1 compás"),
            "beatjump_4_backward",
            false));
    pListen->addWidget(pulseButton("beat_back", "‹ 1 beat", "beatjump_1_backward", false));
    m_pPlay = button("play", QString());
    pListen->addWidget(m_pPlay);
    pListen->addWidget(pulseButton("beat_forward", "1 beat ›", "beatjump_1_forward", false));
    pListen->addWidget(pulseButton("bar_forward",
            text("1 bar »", "1 compás »"),
            "beatjump_4_forward",
            false));
    m_pLoop = button("loop", text("Loop 1 bar", "Loop 1 compás"));
    m_pLoop->setCheckable(true);
    pListen->addWidget(m_pLoop);
    m_pMetronome = button("metronome", text("Metronome", "Metrónomo"));
    m_pMetronome->setCheckable(true);
    pListen->addWidget(m_pMetronome);

    m_pWarning = new QLabel(
            text("⚠ The click goes to the MAIN output, even with the fader down. It uses "
                 "effect unit %1.",
                    "⚠ El clic sale por la salida PRINCIPAL, aun con el fader abajo. Usa la "
                    "unidad de efectos %1.")
                    .arg(m_deckNumber + 2),
            this);
    m_pWarning->setObjectName(QStringLiteral("warning"));
    m_pWarning->setWordWrap(true);
    pMain->addWidget(m_pWarning);

    auto* pBar = row(text("Bar: where the 1 is", "Compás: dónde va el 1"));
    pBar->addWidget(pulseButton("one_back", "‹ beat", "beats_bar_shift_earlier", true));
    pBar->addWidget(pulseButton(
            "one_here", text("1 here", "1 aquí"), "beats_bar_set_here", true));
    pBar->addWidget(pulseButton("one_forward", "beat ›", "beats_bar_shift_later", true));

    auto* pMove = row(text("Move the grid", "Mover la rejilla"));
    auto* pTempo = row(text("Grid tempo (tap 4 times or more)",
            "Tempo de la rejilla (tap 4 veces o más)"));
    auto* pAuto = row(text("Automatic", "Automático"));
    // the buttons a locked grid refuses
    const auto add = [this](QHBoxLayout* pRow,
                             const char* name,
                             const QString& label,
                             const QString& item) {
        QPushButton* pButton = pulseButton(name, label, item, true);
        m_gridButtons.append(pButton);
        pRow->addWidget(pButton);
    };
    add(pMove, "half_back", "‹ ½", "beats_translate_half_earlier");
    add(pMove, "fine_back", text("‹ fine", "‹ fino"), "beats_translate_earlier");
    add(pMove, "beat_here", text("Beat here", "Beat aquí"), "beats_translate_curpos");
    add(pMove, "fine_forward", text("fine ›", "fino ›"), "beats_translate_later");
    add(pMove, "half_forward", "½ ›", "beats_translate_half_later");
    add(pTempo, "slower", "BPM −", "beats_adjust_slower");
    add(pTempo, "faster", "BPM +", "beats_adjust_faster");
    add(pTempo, "halve", text("Half", "Mitad"), "beats_set_halve");
    add(pTempo, "double", text("Double", "Doble"), "beats_set_double");
    add(pTempo, "tap", "Tap", "bpm_tap");
    add(pAuto, "fit", text("Fit to hits", "Ajustar a golpes"), "beats_fit_to_detected");

    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(kSaveDelayMillis);
    connect(&m_saveTimer, &QTimer::timeout, this, [this]() {
        deckProxy("beatedit_save")->set(1);
    });
    m_confirmTimer.setSingleShot(true);
    m_confirmTimer.setInterval(kConfirmMillis);
    connect(&m_confirmTimer, &QTimer::timeout, this, [this]() {
        m_confirming = false;
        updateVerified();
    });

    connect(m_pLock, &QPushButton::clicked, this, [this]() {
        // the engine toggles the lock whatever is written
        deckProxy("bpmlock")->set(0);
    });
    connect(m_pPlay, &QPushButton::clicked, this, [this]() {
        ControlProxy* pPlay = deckProxy("play");
        pPlay->set(pPlay->toBool() ? 0 : 1);
    });
    connect(m_pLoop, &QPushButton::clicked, this, [this]() {
        m_startedLoop = !deckProxy("loop_enabled")->toBool();
        deckProxy("beatloop_4_toggle")->set(1);
        deckProxy("beatloop_4_toggle")->set(0);
        updateState();
    });
    const QString slot = QStringLiteral("[EffectRack1_EffectUnit%1_Effect2]")
                                 .arg(m_deckNumber + 2);
    connect(m_pMetronome, &QPushButton::clicked, this, [this, slot]() {
        deckProxy("beatedit_metronome")
                ->set(proxy(slot, "enabled")->toBool() ? 0 : 1);
        updateState();
    });
    connect(m_pDrag, &QCheckBox::toggled, this, [this](bool on) {
        deckProxy("beatedit_drag")->set(on ? 1 : 0);
    });
    // "I checked this grid and it is right". Two clicks, never by accident
    connect(m_pVerify, &QPushButton::clicked, this, [this]() {
        if (!m_confirming) {
            m_confirming = true;
            m_confirmTimer.start();
            updateVerified();
            return;
        }
        m_confirming = false;
        m_confirmTimer.stop();
        const bool verified = deckProxy("beatedit_verified")->get() == 1;
        deckProxy("beatedit_verify")->set(verified ? -1 : 1);
        updateVerified();
        changed(); // the track itself is stored too
    });

    // what changes on its own: the engine, the controller, the effect pads
    const QList<ControlProxy*> watched{deckProxy("file_bpm"),
            deckProxy("bpmlock"),
            deckProxy("beats_undo_possible"),
            deckProxy("play"),
            deckProxy("loop_enabled"),
            proxy(slot, "enabled")};
    for (ControlProxy* pProxy : watched) {
        pProxy->connectValueChanged(this, [this](double) { updateState(); });
    }
    deckProxy("beatedit_verified")->connectValueChanged(this, [this](double) {
        m_confirming = false;
        updateVerified();
    });
    proxy("[NdBeatEdit]", "verified_count")->connectValueChanged(this, [this](double) {
        updateVerified();
    });
    // another song: this window was for the previous one
    connect(&PlayerInfo::instance(),
            &PlayerInfo::trackChanged,
            this,
            [this](const QString& changedGroup, const TrackPointer&, const TrackPointer&) {
                if (changedGroup == m_group) {
                    reject();
                }
            });

    m_zoomBefore = deckProxy("waveform_zoom")->get();
    deckProxy("beatedit_numbers")->set(1);
    m_pDrag->setChecked(true);
    updateState();
    updateVerified();
}

DlgBeatEditor::~DlgBeatEditor() {
    leave();
}

void DlgBeatEditor::done(int result) {
    leave();
    QDialog::done(result);
}

QString DlgBeatEditor::text(const char* english, const char* spanish) const {
    return QString::fromUtf8(m_spanish ? spanish : english);
}

ControlProxy* DlgBeatEditor::proxy(const QString& group, const QString& item) {
    const QString name = group + QLatin1Char(',') + item;
    auto* pExisting = findChild<ControlProxy*>(name, Qt::FindDirectChildrenOnly);
    if (pExisting) {
        return pExisting;
    }
    auto* pProxy = new ControlProxy(group, item, this, ControlFlag::AllowMissingOrInvalid);
    pProxy->setObjectName(name);
    return pProxy;
}

ControlProxy* DlgBeatEditor::deckProxy(const QString& item) {
    return proxy(m_group, item);
}

QPushButton* DlgBeatEditor::button(const char* name, const QString& label) {
    auto* pButton = new QPushButton(label, this);
    pButton->setObjectName(QString::fromLatin1(name));
    // the space bar and the keyboard shortcuts must not press whatever was clicked last
    pButton->setFocusPolicy(Qt::NoFocus);
    pButton->setAutoDefault(false);
    return pButton;
}

QPushButton* DlgBeatEditor::pulseButton(const char* name,
        const QString& label,
        const QString& item,
        bool changesTrack) {
    QPushButton* pButton = button(name, label);
    ControlProxy* pControl = deckProxy(item);
    connect(pButton, &QPushButton::pressed, this, [pControl]() { pControl->set(1); });
    connect(pButton, &QPushButton::released, this, [this, pControl, changesTrack]() {
        pControl->set(0);
        if (changesTrack) {
            changed();
        }
    });
    return pButton;
}

void DlgBeatEditor::changed() {
    m_saveTimer.start();
}

void DlgBeatEditor::updateState() {
    const bool locked = deckProxy("bpmlock")->toBool();
    m_pBpm->setText(QStringLiteral("<span style='font-size:30px; font-weight:700;'>%1</span>"
                                   " <span style='font-size:13px; color:#8b96a3; "
                                   "font-weight:600;'>BPM</span>")
                            .arg(deckProxy("file_bpm")->get(), 0, 'f', 2));
    m_pLock->setVisible(locked);
    for (QPushButton* pButton : std::as_const(m_gridButtons)) {
        pButton->setEnabled(!locked);
    }
    m_pUndo->setEnabled(deckProxy("beats_undo_possible")->toBool());
    m_pPlay->setText(deckProxy("play")->toBool() ? text("Pause", "Pausa") : QStringLiteral("▶ Play"));
    m_pLoop->setChecked(deckProxy("loop_enabled")->toBool());
    const bool clicking = proxy(QStringLiteral("[EffectRack1_EffectUnit%1_Effect2]")
                                        .arg(m_deckNumber + 2),
            "enabled")
                                  ->toBool();
    m_pMetronome->setChecked(clicking);
    m_pWarning->setVisible(clicking);
}

void DlgBeatEditor::updateVerified() {
    // VerifiedGrids::Status
    const int status = static_cast<int>(std::lround(deckProxy("beatedit_verified")->get()));
    const QString count = QStringLiteral(" (%1)").arg(
            static_cast<int>(proxy("[NdBeatEdit]", "verified_count")->get()));
    QString label;
    if (m_confirming) {
        label = status == 1 ? text("Click again to remove", "Otro clic para quitar")
                            : text("Sure? Click again", "¿Seguro? Otro clic");
    } else if (status < 0) {
        label = text("Could not save", "No se pudo guardar");
    } else if (status == 1) {
        label = text("✓ Verified", "✓ Verificada") + count;
    } else if (status == 2) {
        label = text("Changed · verify", "Cambió · verificar") + count;
    } else {
        label = text("Mark verified", "Marcar verificada") + count;
    }
    m_pVerify->setText(label);
    m_pVerify->setProperty("verified", !m_confirming && status == 1);
    m_pVerify->style()->unpolish(m_pVerify);
    m_pVerify->style()->polish(m_pVerify);
}

void DlgBeatEditor::leave() {
    if (m_left) {
        return;
    }
    m_left = true;
    m_saveTimer.stop();
    deckProxy("beatedit_drag")->set(0);
    deckProxy("beatedit_preview")->set(0);
    deckProxy("beatedit_numbers")->set(0);
    if (m_pMetronome->isChecked()) {
        deckProxy("beatedit_metronome")->set(0);
    }
    if (m_startedLoop && deckProxy("loop_enabled")->toBool()) {
        deckProxy("beatloop_4_toggle")->set(1);
        deckProxy("beatloop_4_toggle")->set(0);
    }
    if (m_zoomBefore > 0) {
        deckProxy("waveform_zoom")->set(m_zoomBefore);
    }
    deckProxy("beatedit_save")->set(1);
}
