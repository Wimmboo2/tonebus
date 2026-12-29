#pragma once

// TonebusAudio Kernel Virtual Audio Cable
// MIT-licensed PortCls/WaveRT loopback architecture inspired by Microsoft SysVAD,
// VirtualDrivers/Virtual-Audio-Driver, and JannesP/AudioMirror.

#include <ntddk.h>
#include <portcls.h>
#include <stdunk.h>
#include <ks.h>
#include <ksmedia.h>

#define TONEBUS_POOL_TAG 'snBT'

// Supported PCM formats: 44.1 kHz & 48 kHz, stereo, 16-bit integer & 32-bit IEEE float.
constexpr ULONG kTonebusMinRate = 44100;
constexpr ULONG kTonebusMaxRate = 48000;
constexpr ULONG kTonebusChannels = 2;
constexpr ULONG kTonebusRingBytes = 48000 * 2 * 4 * 2;  // ~2 s of stereo 32-bit float @ 48 kHz

// {A54E3E11-409C-4E1C-9B2C-3B026877D101}
DEFINE_GUID(KSCATEGORY_TONEBUS_RENDER,
    0xa54e3e11, 0x409c, 0x4e1c, 0x9b, 0x2c, 0x3b, 0x02, 0x68, 0x77, 0xd1, 0x01);

// {A54E3E11-409C-4E1C-9B2C-3B026877D102}
DEFINE_GUID(KSCATEGORY_TONEBUS_CAPTURE,
    0xa54e3e11, 0x409c, 0x4e1c, 0x9b, 0x2c, 0x3b, 0x02, 0x68, 0x77, 0xd1, 0x02);
