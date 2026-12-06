/**
 * @file	trs_output.h
 * @brief	TRS MIDI output with USB MIDI thru for Tiny KinoKey 25
 * @author Kazuki Saita <saita@kinoshita-lab.com>
 * Copyright (c) 2026 Kinoshita Laboratory All rights reserved.
 *
 * Merges two streams onto TRS MIDI (Serial2, 31250 bps) without blocking:
 *  - the device's own messages (keyboard / buttons), and
 *  - messages received on USB MIDI (thru).
 * Own messages are inserted only between thru messages, never inside one
 * (e.g. in the middle of a SysEx).
 */
#pragma once
#ifndef TRS_OUTPUT_H
#define TRS_OUTPUT_H

#include <cstddef>
#include <cstdint>

namespace kinoshita_lab::kinoshi_tiny_key_25::trs_output
{
/// Writes as many queued bytes as the UART TX FIFO accepts. Never blocks.
void process();

/// Free bytes in the thru queue. Stop reading USB MIDI when this is too small
/// so that the host is held off (USB NAK) instead of losing data.
size_t thruSpace();

/// Queues one byte of a message received on USB MIDI.
void pushThru(uint8_t value);

/// Transport for the Arduino MIDI Library instance that sends the device's own messages.
class OwnMessagePort
{
   public:
    void begin(long baud_rate);
    size_t write(uint8_t value);
    int read() { return -1; }
    int available() { return 0; }
};
}  // namespace kinoshita_lab::kinoshi_tiny_key_25::trs_output

#endif  // TRS_OUTPUT_H
