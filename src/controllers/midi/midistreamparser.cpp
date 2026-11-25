#include "controllers/midi/midistreamparser.h"

MidiStreamParser::MidiStreamParser(ShortMessageHandler onShort, SysexHandler onSysex)
        : m_onShort(std::move(onShort)),
          m_onSysex(std::move(onSysex)) {
}

// static
int MidiStreamParser::dataBytesFor(uint8_t status) {
    switch (status & 0xF0) {
    case 0x80: // note off
    case 0x90: // note on
    case 0xA0: // polyphonic aftertouch
    case 0xB0: // control change
    case 0xE0: // pitch bend
        return 2;
    case 0xC0: // program change
    case 0xD0: // channel aftertouch
        return 1;
    default:
        break;
    }
    switch (status) {
    case 0xF1: // time code quarter frame
    case 0xF3: // song select
        return 1;
    case 0xF2: // song position
        return 2;
    default: // 0xF6 tune request and real-time have no data
        return 0;
    }
}

void MidiStreamParser::reset() {
    m_runningStatus = 0;
    m_dataCount = 0;
    m_inSysex = false;
    m_sysex.clear();
}

void MidiStreamParser::process(const uint8_t* data, size_t length) {
    for (size_t i = 0; i < length; ++i) {
        const uint8_t byte = data[i];

        // System real-time messages can appear anywhere, even inside other messages
        if (byte >= 0xF8) {
            if (!m_ignoreRealtime && m_onShort) {
                m_onShort(byte, 0, 0);
            }
            continue;
        }

        if (byte & 0x80) { // a status byte
            if (byte == 0xF0) {
                m_inSysex = true;
                m_sysex.assign(1, byte);
                m_runningStatus = 0; // SysEx cancels running status
                m_dataCount = 0;
                continue;
            }
            if (byte == 0xF7) {
                if (m_inSysex) {
                    m_sysex.push_back(byte);
                    if (m_onSysex) {
                        m_onSysex(m_sysex);
                    }
                }
                m_inSysex = false;
                m_sysex.clear();
                continue;
            }
            // Any other status byte ends an unfinished SysEx
            m_inSysex = false;
            m_sysex.clear();
            m_dataCount = 0;
            if (byte >= 0xF0) {
                // system common: no running status
                m_runningStatus = 0;
                if (dataBytesFor(byte) == 0 && m_onShort) {
                    m_onShort(byte, 0, 0); // tune request
                } else {
                    m_runningStatus = byte; // wait for its data bytes
                }
                continue;
            }
            m_runningStatus = byte;
            continue;
        }

        // a data byte
        if (m_inSysex) {
            m_sysex.push_back(byte);
            continue;
        }
        if (m_runningStatus == 0) {
            continue; // data without a status: garbage, drop it
        }
        m_data[m_dataCount++] = byte;
        if (m_dataCount >= dataBytesFor(m_runningStatus)) {
            if (m_onShort) {
                m_onShort(m_runningStatus, m_data[0], m_dataCount > 1 ? m_data[1] : 0);
            }
            m_dataCount = 0;
            // channel messages keep their status (running status); system common do not
            if (m_runningStatus >= 0xF0) {
                m_runningStatus = 0;
            }
        }
    }
}
