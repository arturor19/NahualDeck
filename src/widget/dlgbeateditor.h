#pragma once

#include <QDialog>
#include <QString>
#include <QTimer>
#include <functional>

#include "preferences/usersettings.h"

class ControlProxy;
class QCheckBox;
class QGridLayout;
class QHBoxLayout;
class QLabel;
class QPushButton;

/// The beat grid editor of the desktop application, for deck 1 or 2: a tool window over
/// the main one. While it is open the waveform of its deck numbers every beat 1 to 4,
/// marks the low hits, and dragging it with the mouse moves the grid. It drives the same
/// controls as the phone screen (res/qml/Nahual/NBeatEditorPanel.qml), see
/// src/mixer/beateditor.h.
///
/// It closes when another track is loaded. On closing, the click and the loop it
/// started are switched off, the zoom is put back and the track is saved.
class DlgBeatEditor : public QDialog {
    Q_OBJECT
  public:
    DlgBeatEditor(const QString& group, UserSettingsPointer pConfig, QWidget* pParent = nullptr);
    ~DlgBeatEditor() override;

    const QString& group() const {
        return m_group;
    }

    void done(int result) override;

  private:
    QString text(const char* english, const char* spanish) const;
    ControlProxy* proxy(const QString& group, const QString& item);
    ControlProxy* deckProxy(const QString& item);
    /// A button that presses one of the engine's buttons
    QPushButton* pulseButton(const char* name,
            const QString& label,
            const QString& item,
            bool changesTrack);
    QPushButton* button(const char* name, const QString& label);
    void changed();
    void updateState();
    void updateVerified();
    void leave();

    const QString m_group;
    const int m_deckNumber;
    bool m_spanish;
    bool m_left{false};
    bool m_startedLoop{false};
    bool m_confirming{false};
    double m_zoomBefore{0};
    QTimer m_saveTimer;
    QTimer m_confirmTimer;
    QLabel* m_pBpm{nullptr};
    QLabel* m_pWarning{nullptr};
    QPushButton* m_pLock{nullptr};
    QPushButton* m_pUndo{nullptr};
    QPushButton* m_pPlay{nullptr};
    QPushButton* m_pLoop{nullptr};
    QPushButton* m_pMetronome{nullptr};
    QPushButton* m_pVerify{nullptr};
    QCheckBox* m_pDrag{nullptr};
    QList<QPushButton*> m_gridButtons;
};
