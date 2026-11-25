#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

/// Turns a raw MIDI byte stream (as given by the Android AMidi API, which delivers
/// bytes and not parsed events) into complete MIDI messages.
///
/// Handles running status, system real-time bytes (clock, active sensing...)
/// that can be interleaved anywhere, and SysEx messages split in several reads.
/// It has no dependency on Android or on Mixxx, so it can be tested on the PC.
class MidiStreamParser {
  public:
    /// A message of 1 to 3 bytes: status, data1, data2 (unused data is 0)
    using ShortMessageHandler = std::function<void(uint8_t status, uint8_t data1, uint8_t data2)>;
    /// A complete SysEx message including the leading 0xF0 and the trailing 0xF7
    using SysexHandler = std::function<void(const std::vector<uint8_t>& message)>;

    MidiStreamParser(ShortMessageHandler onShort, SysexHandler onSysex);

    /// Feed bytes as they arrive. Can be called with any chunking.
    void process(const uint8_t* data, size_t length);

    /// Forget any partial message (for instance after a reconnection)
    void reset();

    /// If true, system real-time messages (0xF8..0xFF, such as clock) are dropped.
    /// Controllers do not need them and they can be sent very often.
    void setIgnoreRealtime(bool ignore) {
        m_ignoreRealtime = ignore;
    }

  private:
    static int dataBytesFor(uint8_t status);

    ShortMessageHandler m_onShort;
    SysexHandler m_onSysex;
    bool m_ignoreRealtime = true;

    uint8_t m_runningStatus = 0;  // status of the message being built or repeated
    uint8_t m_data[2] = {0, 0};
    int m_dataCount = 0;
    bool m_inSysex = false;
    std::vector<uint8_t> m_sysex;
};
