/**
 * @file	midi_process.cpp
 * @brief	MIDI processing implementation
 * @author Kazuki Saita <saita@kinoshita-lab.com>
 * Copyright (c) 2025 Kinoshita Laboratory All rights reserved.
 *
 */
#include "MIDI.h"
#include <Adafruit_TinyUSB.h>
#include <pico/unique_id.h>
#include <cstdio>
#include "midi_process.h"
#include "byte_queue.h"
#include "device_config.h"
#include "trs_output.h"
#include "user_config.h"

namespace kinoshita_lab::kinoshi_tiny_key_25::midi_process
{
namespace
{
Adafruit_USBD_MIDI usb_midi;

// USB iSerial: product prefix + 8-byte unique board ID in hex. TinyUSB keeps
// only the pointer, so the buffer must outlive initialize().
char iSerial[sizeof(device_config::kUsbSerialDescriptor) - 1 + 2 * PICO_UNIQUE_BOARD_ID_SIZE_BYTES + 1];

// Longest message in one USB MIDI event packet.
constexpr size_t kUsbMidiPacketMaxLength = 3;

// Bytes received on USB MIDI, waiting to be parsed by the MIDI Library.
ByteQueue<64> usb_receive_queue_;

// Transport for the Arduino MIDI Library: receives from usb_receive_queue_
// (filled by pumpUsbInput()) and sends to USB MIDI.
class UsbMidiPort
{
   public:
    void begin(long baud_rate)
    {
        usb_midi.begin(baud_rate);
    }
    size_t write(uint8_t value) { return usb_midi.write(value); }
    int read() { return usb_receive_queue_.empty() ? -1 : usb_receive_queue_.pop(); }
    int available() { return static_cast<int>(usb_receive_queue_.size()); }
};
UsbMidiPort usb_midi_port;
trs_output::OwnMessagePort trs_midi_port;
MIDI_CREATE_INSTANCE(UsbMidiPort, usb_midi_port, MIDI_USB);
MIDI_CREATE_INSTANCE(trs_output::OwnMessagePort, trs_midi_port, MIDI_Serial);

// Max time to wait for room in the USB MIDI TX FIFO before dropping a message.
constexpr uint32_t kUsbWriteTimeoutMs = 100;

bool isValidChannel(const uint8_t channel)
{
    return channel >= 1 && channel <= 16;
}

// Number of MIDI bytes in a USB MIDI event packet, by Code Index Number.
uint8_t packetLength(const uint8_t code_index_number)
{
    constexpr uint8_t kLengths[16] = {0, 0, 2, 3, 3, 1, 2, 3, 3, 3, 3, 3, 2, 2, 3, 1};
    return kLengths[code_index_number & 0x0f];
}

// true while USB MIDI input is inside a SysEx (between F0 and its end)
bool usb_in_sysex_ = false;
// Whether the message being received is forwarded to TRS MIDI. Follows the
// TRS MIDI Thru setting only between messages, so a SysEx is never cut.
bool thru_active_ = false;

void updateUsbSysExState(const uint8_t code_index_number)
{
    constexpr uint8_t kCinSysExStartOrContinue = 0x4;
    constexpr uint8_t kCinSingleByte           = 0xf;  // e.g. real-time, may appear inside SysEx
    switch (code_index_number) {
        case kCinSysExStartOrContinue:
            usb_in_sysex_ = true;
            break;
        case 0x0:  // reserved
        case 0x1:  // reserved
        case kCinSingleByte:
            break;
        default:  // SysEx end, system common or channel message
            usb_in_sysex_ = false;
            break;
    }
}

// Reads USB MIDI packets while both queues have room for one more. When they
// are full, packets stay in TinyUSB and the host is held off (USB NAK).
// While TRS MIDI Thru is on, every message is forwarded to TRS MIDI,
// including setting data (NRPN).
void pumpUsbInput()
{
    uint8_t packet[4];
    while (usb_receive_queue_.space() >= kUsbMidiPacketMaxLength &&
           trs_output::thruSpace() >= kUsbMidiPacketMaxLength &&
           usb_midi.readPacket(packet)) {
        if (!usb_in_sysex_) {
            thru_active_ = user_config::config.trs_thru == user_config::kTrsThruOn;
        }
        const uint8_t code_index_number = packet[0] & 0x0f;
        updateUsbSysExState(code_index_number);
        const auto length = packetLength(code_index_number);
        for (auto i = 0; i < length; ++i) {
            const auto value = packet[1 + i];
            usb_receive_queue_.push(value);
            if (thru_active_) {
                trs_output::pushThru(value);
            }
        }
    }
}
}
void initialize()
{
    // Manual begin() is required on core without built-in support e.g. mbed rp2040
    TinyUSBDevice.setManufacturerDescriptor(device_config::kUsbManufacturerString);
    TinyUSBDevice.setProductDescriptor(device_config::kUsbProductDescriptor);
    pico_unique_board_id_t id;
    pico_get_unique_board_id(&id);
    snprintf(iSerial, sizeof(iSerial), "%s%02X%02X%02X%02X%02X%02X%02X%02X", device_config::kUsbSerialDescriptor, id.id[0], id.id[1], id.id[2], id.id[3], id.id[4], id.id[5], id.id[6], id.id[7]);
    TinyUSBDevice.setSerialDescriptor(iSerial);
    if (!TinyUSBDevice.isInitialized()) {
        TinyUSBDevice.begin(0);
    }

    usb_midi.setStringDescriptor(device_config::kUsbMidiStringDescriptor);

    MIDI_USB.begin(MIDI_CHANNEL_OMNI);
    MIDI_USB.setThruFilterMode(midi::Thru::Off);
    if (TinyUSBDevice.mounted()) {
        TinyUSBDevice.detach();
        delay(10);
        TinyUSBDevice.attach();
    }
    MIDI_Serial.begin(MIDI_CHANNEL_OMNI);
    MIDI_Serial.setThruFilterMode(midi::Thru::Off);
}
void loop()
{
#ifdef TINYUSB_NEED_POLLING_TASK
    // Manual call tud_task since it isn't called by Core's background
    TinyUSBDevice.task();
#endif
    pumpUsbInput();
    while (!usb_receive_queue_.empty()) {
        MIDI_USB.read();  // dispatches to the registered handlers
    }
    trs_output::process();
}
void setUsbControlChangeHandler(ControlChangeHandler handler)
{
    MIDI_USB.setHandleControlChange(handler);
}
void sendNoteOn(uint8_t note, uint8_t velocity)
{
    if (note > 127 || velocity > 127) {
        return;
    }
    const auto& config = user_config::config;
    if (isValidChannel(config.usb_midi_channel)) {
        MIDI_USB.sendNoteOn(note, velocity, config.usb_midi_channel);
    }
    if (isValidChannel(config.trs_midi_channel)) {
        MIDI_Serial.sendNoteOn(note, velocity, config.trs_midi_channel);
    }
}
void sendNoteOff(uint8_t note, uint8_t velocity)
{
    if (note > 127 || velocity > 127) {
        return;
    }
    const auto& config = user_config::config;
    if (isValidChannel(config.usb_midi_channel)) {
        MIDI_USB.sendNoteOff(note, velocity, config.usb_midi_channel);
    }
    if (isValidChannel(config.trs_midi_channel)) {
        MIDI_Serial.sendNoteOff(note, velocity, config.trs_midi_channel);
    }
}
void sendControlChange(uint8_t number, uint8_t value)
{
    if (number > 127 || value > 127) {
        return;
    }
    const auto& config = user_config::config;
    if (isValidChannel(config.usb_midi_channel)) {
        MIDI_USB.sendControlChange(number, value, config.usb_midi_channel);
    }
    if (isValidChannel(config.trs_midi_channel)) {
        MIDI_Serial.sendControlChange(number, value, config.trs_midi_channel);
    }
}
void sendPitchBend(int16_t value)
{
    if (value < -8192 || value > 8191) {
        return;
    }
    const auto& config = user_config::config;
    if (isValidChannel(config.usb_midi_channel)) {
        MIDI_USB.sendPitchBend(value, config.usb_midi_channel);
    }
    if (isValidChannel(config.trs_midi_channel)) {
        MIDI_Serial.sendPitchBend(value, config.trs_midi_channel);
    }
}
void sendAllNotesOff()
{
    constexpr uint8_t kCcAllNotesOff = 0x7b;
    sendControlChange(kCcAllNotesOff, 0);
}
void sendResetAllControllers()
{
    constexpr uint8_t kCcResetAllControllers = 0x79;
    sendControlChange(kCcResetAllControllers, 0);
}
void sendUsbControlChange(uint8_t number, uint8_t value, uint8_t channel)
{
    if (number > 127 || value > 127 || !isValidChannel(channel)) {
        return;
    }
    if (!TinyUSBDevice.mounted()) {
        return;
    }

    // The TX FIFO holds only 16 messages, so a burst (e.g. a setting dump) has to
    // wait until the host drains it. Write whole packets so a message is never split.
    constexpr uint8_t kCodeIndexControlChange = 0x0b;
    const uint8_t packet[4]                   = {kCodeIndexControlChange, static_cast<uint8_t>(0xb0 | (channel - 1)), number, value};
    const auto start                          = millis();
    while (!usb_midi.writePacket(packet)) {
        if (millis() - start >= kUsbWriteTimeoutMs) {
            return;
        }
        TinyUSBDevice.task();
    }
}
}  // namespace kinoshita_lab::kinoshi_tiny_key_25::midi_process
