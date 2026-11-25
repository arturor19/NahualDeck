#pragma once

#include "controllers/midi/midienumerator.h"

/// Discovers USB MIDI controllers through android.media.midi.MidiManager.
class AndroidMidiEnumerator : public MidiEnumerator {
    Q_OBJECT
  public:
    AndroidMidiEnumerator();
    ~AndroidMidiEnumerator() override;

    QList<Controller*> queryDevices() override;

  private:
    QList<Controller*> m_devices;
};
