#pragma once

// TonebusAudio Kernel Virtual Audio Cable
// MIT-licensed PortCls/WaveRT loopback architecture inspired by Microsoft SysVAD,
// VirtualDrivers/Virtual-Audio-Driver, and JannesP/AudioMirror.

#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif

// Note: portcls.h pulls in wdm.h directly — do NOT include ntddk.h before it.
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

inline ULONG TbMin(ULONG a, ULONG b) { return a < b ? a : b; }
inline ULONG TbMax(ULONG a, ULONG b) { return a > b ? a : b; }
