/**
 * @file	trs_output.cpp
 * @brief	TRS MIDI output with USB MIDI thru for Tiny KinoKey 25
 * @author Kazuki Saita <saita@kinoshita-lab.com>
 * Copyright (c) 2026 Kinoshita Laboratory All rights reserved.
 */
#include <Arduino.h>

#include "trs_output.h"
#include "byte_queue.h"

namespace kinoshita_lab::kinoshi_tiny_key_25::trs_output
{
namespace
{
constexpr long kMidiBaudRate = 31250;

// 31250 bps = 320 us per byte. A full thru queue adds about 82 ms of latency,
// so keep it small: when it fills up, the host is held off instead.
constexpr size_t kThruQueueSize = 256;
// Room for a burst of own messages (25 keys + buttons + pitch bend at once).
constexpr size_t kOwnQueueSize = 256;
// Longest own message (channel messages only).
constexpr size_t kOwnMessageMaxLength = 3;
// If a thru message stays unfinished this long (e.g. a SysEx without F7),
// own messages are sent anyway so that the keyboard is not muted forever.
constexpr uint32_t kThruStallTimeoutMs = 100;

ByteQueue<kThruQueueSize> thru_queue_;
ByteQueue<kOwnQueueSize> own_queue_;

// true while the bytes of an own message are dropped because the queue was full
bool dropping_own_message_ = false;

// Tracks where the thru stream is so that own messages are inserted only at
// message boundaries. USB MIDI always carries a status byte with every
// message, so running status does not need to be handled.
class MessageTracker
{
   public:
    bool atBoundary() const { return !in_sysex_ && remaining_data_ == 0; }

    void reset()
    {
        in_sysex_       = false;
        remaining_data_ = 0;
    }

    void feed(const uint8_t value)
    {
        constexpr uint8_t kStatusBit       = 0x80;
        constexpr uint8_t kRealTimeFirst   = 0xf8;
        constexpr uint8_t kSystemExclusive = 0xf0;
        if (value >= kRealTimeFirst) {
            return;  // real-time messages may appear anywhere, even inside SysEx
        }
        if (value & kStatusBit) {
            in_sysex_       = value == kSystemExclusive;  // any other status ends a SysEx
            remaining_data_ = in_sysex_ ? 0 : dataLength(value);
            return;
        }
        if (remaining_data_ > 0) {
            --remaining_data_;
        }
    }

   private:
    static uint8_t dataLength(const uint8_t status)
    {
        switch (status & 0xf0) {
            case 0xc0:  // Program Change
            case 0xd0:  // Channel Pressure
                return 1;
            case 0xf0:
                break;
            default:  // other channel messages
                return 2;
        }
        switch (status) {
            case 0xf1:  // MTC Quarter Frame
            case 0xf3:  // Song Select
                return 1;
            case 0xf2:  // Song Position Pointer
                return 2;
            default:  // Tune Request, End of Exclusive, undefined
                return 0;
        }
    }

    bool in_sysex_          = false;
    uint8_t remaining_data_ = 0;
};
MessageTracker thru_tracker_;
uint32_t thru_stall_start_ms_ = 0;
bool thru_stalled_            = false;

bool canSendOwn()
{
    if (own_queue_.empty()) {
        return false;
    }
    if (thru_tracker_.atBoundary()) {
        thru_stalled_ = false;
        return true;
    }
    if (!thru_queue_.empty()) {
        thru_stalled_ = false;  // the thru message is still arriving
        return false;
    }
    if (!thru_stalled_) {
        thru_stalled_        = true;
        thru_stall_start_ms_ = millis();
        return false;
    }
    if (millis() - thru_stall_start_ms_ < kThruStallTimeoutMs) {
        return false;
    }
    Serial.printf("TRS thru: unfinished message abandoned\n");
    thru_tracker_.reset();
    thru_stalled_ = false;
    return true;
}

// Returns false when there is nothing to send.
bool sendNextByte()
{
    // Own messages are queued whole, so draining the queue always ends at a
    // message boundary of the own stream.
    if (canSendOwn()) {
        Serial2.write(own_queue_.pop());
        return true;
    }
    if (thru_queue_.empty()) {
        return false;
    }
    const auto value = thru_queue_.pop();
    thru_tracker_.feed(value);
    Serial2.write(value);
    return true;
}
}  // namespace

void process()
{
    while (Serial2.availableForWrite() > 0) {
        if (!sendNextByte()) {
            return;
        }
    }
}

size_t thruSpace()
{
    return thru_queue_.space();
}

void pushThru(const uint8_t value)
{
    thru_queue_.push(value);
}

void OwnMessagePort::begin(const long baud_rate)
{
    (void)baud_rate;
    Serial2.begin(kMidiBaudRate);
}

size_t OwnMessagePort::write(const uint8_t value)
{
    constexpr uint8_t kStatusBit = 0x80;
    // The MIDI Library writes a message byte by byte: decide on the status
    // byte whether the whole message fits, so that no partial message is queued.
    if (value & kStatusBit) {
        dropping_own_message_ = own_queue_.space() < kOwnMessageMaxLength;
        if (dropping_own_message_) {
            Serial.printf("TRS output: queue full, message dropped\n");
        }
    }
    if (dropping_own_message_) {
        return 0;
    }
    own_queue_.push(value);
    return 1;
}
}  // namespace kinoshita_lab::kinoshi_tiny_key_25::trs_output
