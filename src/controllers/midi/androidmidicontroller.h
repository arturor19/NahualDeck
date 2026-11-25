#pragma once

#include <QByteArray>
#include <QString>
#include <memory>

#include "controllers/midi/midicontroller.h"
#include "controllers/midi/midistreamparser.h"
#include "util/duration.h"

/// MIDI controller backend for Android, based on android.media.midi through the
/// Java bridge org.mixxx.MixxxMidi. Receives a raw byte stream and parses it with
/// MidiStreamParser.
class AndroidMidiController : public MidiController {
    Q_OBJECT
  public:
    explicit AndroidMidiController(const QString& deviceName);
    ~AndroidMidiController() override;

    PhysicalTransportProtocol getPhysicalTransportProtocol() const override {
        return PhysicalTransportProtocol::USB;
    }
    QString getVendorString() const override {
        return QString();
    }
    QString getProductString() const override {
        return getName();
    }
    std::optional<uint16_t> getVendorId() const override {
        return std::nullopt;
    }
    std::optional<uint16_t> getProductId() const override {
        return std::nullopt;
    }
    QString getSerialNumber() const override {
        return QString();
    }
    std::optional<uint8_t> getUsbInterfaceNumber() const override {
        return std::nullopt;
    }

    /// Called from the Java MIDI thread with raw bytes. Thread safe with respect
    /// to the controller thread because it only emits queued signals.
    void handleIncomingBytes(const QByteArray& bytes);

  signals:
    void incomingShortMessage(unsigned char status,
            unsigned char data1,
            unsigned char data2,
            mixxx::Duration timestamp);
    void incomingSysex(const QByteArray& data, mixxx::Duration timestamp);

  private slots:
    int open(const QString& resourcePath) override;
    int close() override;

  protected:
    void sendShortMsg(unsigned char status, unsigned char byte1, unsigned char byte2) override;

  private:
    bool sendBytes(const QByteArray& data) override;
    bool writeToDevice(const QByteArray& data);

    MidiStreamParser m_parser;
};

/// Delivers bytes coming from Java to the controller registered under that name.
void androidMidiDispatchBytes(const QString& deviceName, const QByteArray& bytes);
