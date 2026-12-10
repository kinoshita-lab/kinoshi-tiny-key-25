/**
 * @file	device_config.h
 * @brief   configuration and constants for Tiny KinoKey 25
 * @author Kazuki Saita <saita@kinoshita-lab.com>
 * Copyright (c) 2025 Kinoshita Laboratory All rights reserved.
 */
#pragma once
#ifndef DEVICE_CONFIG_H
#define DEVICE_CONFIG_H

#include <cstdint>
#include "leds.h"
namespace kinoshita_lab::kinoshi_tiny_key_25::device_config
{
// USB configuration
constexpr char kUsbManufacturerString[]   = "Kinoshita Laboratory";
constexpr char kUsbProductDescriptor[]    = "Kinoshi-Tiny Key 25";
constexpr char kUsbSerialDescriptor[]     = "knst0002"; // The actual string is this prefix followed by the 8-byte unique board ID in hex (16 characters),e.g. "knst0002E66038B713572A2F".
constexpr char kUsbMidiStringDescriptor[] = "Kinoshi-Tiny Key 25";

// Firmware version (semantic versioning). Each number must be 0-127 to fit in NRPN data.
constexpr uint8_t kFirmwareVersionMajor = 1;
constexpr uint8_t kFirmwareVersionMinor = 2;
constexpr uint8_t kFirmwareVersionPatch = 0;

// Pitch Bend configuration
constexpr int pitch_bend_time = 250; // ms to reach from center to max/min TODO: make it configurable via NRPN

// Keyboard basic configuration
enum
{
    kNumKeyboardKeys = 25,
    kMinOctave       = -1,
    kMaxOctave       = 9,
    kDefaultOctave   = 4,
    kNumOctaves      = (kMaxOctave - kMinOctave + 1),
};

// application timer configuration
constexpr uint32_t kApplicationTimerIntervalUs = 500; // 500us

// color config for octave led
constexpr leds::Color kOctaveColors[kNumOctaves] = {
    {0x00, 0x00, 0x00},  // -1 black
    {0xb0, 0x00, 0x00},  // 0 red
    {0xff, 0x1f, 0x8a},  // 1  (OKHSL 0 100 60)
    {0xfe, 0x42, 0x00},  // 2  (OKHSL 35 100 60)
    {0xc7, 0x7f, 0x00},  // 3  (OKHSL 70 100 60)
    {0x6c, 0xa5, 0x00},  // 4  (OKHSL 142 100 60)
    {0x00, 0xb0, 0x00},  // 5  green // 264
    {0x00, 0xa8, 0x94},  // 6  (OKHSL 180 100 60)
    {0x1a, 0x55, 0xfc},  // 7  blue
    {0x93, 0x74, 0xff},  // 8  (OKHSL 270 100 60)
    {0xff, 0xff, 0xff},  // 9  white

};

// status indication for boot combos
constexpr leds::Color kUpdateModeBlinkColor   = {0x00, 0x00, 0xb0};  // blue
constexpr leds::Color kFactoryResetBlinkColor = {0xb0, 0x00, 0x00};  // red
constexpr int kStatusBlinkCount               = 5;
constexpr uint32_t kStatusBlinkIntervalMs     = 125;  // ms per on/off phase
}

#endif  // DEVICE_CONFIG_H
