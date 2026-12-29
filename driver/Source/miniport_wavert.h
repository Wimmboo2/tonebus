#pragma once

#include "common.h"
#include "ringbuffer.h"

class CTonebusWaveRT;

class CTonebusWaveRTStream : public IMiniportWaveRTStreamNotification, public CUnknown {
public:
    DECLARE_STD_UNKNOWN();
    DEFINE_STD_CONSTRUCTOR(CTonebusWaveRTStream);
    ~CTonebusWaveRTStream() override;

    STDMETHODIMP Init(
        _In_ CTonebusWaveRT* Miniport,
        _In_ PPORTWAVERTSTREAM PortStream,
        _In_ BOOLEAN Capture,
        _In_ PKSDATAFORMAT DataFormat);

    IMP_IMiniportWaveRTStream;
    IMP_IMiniportWaveRTStreamNotification;

    VOID OnTimerTick();

private:
    CTonebusWaveRT* m_miniport = nullptr;
    PPORTWAVERTSTREAM m_portStream = nullptr;
    BOOLEAN m_capture = FALSE;
    KSSTATE m_state = KSSTATE_STOP;
    PUCHAR m_dmaBuf = nullptr;
    ULONG m_dmaSize = 0;
    ULONG m_dmaPos = 0;
    ULONG m_bytesPerFrame = 8;
    ULONG m_sampleRate = 48000;
    BOOLEAN m_isFloat = TRUE;
    ULONG64 m_linearPos = 0;
    KTIMER m_timer{};
    KDPC m_dpc{};
    PKEVENT m_notifEvent = nullptr;
};

class CTonebusWaveRT : public IMiniportWaveRT, public CUnknown {
public:
    DECLARE_STD_UNKNOWN();
    DEFINE_STD_CONSTRUCTOR(CTonebusWaveRT);
    ~CTonebusWaveRT() override;

    IMP_IMiniportWaveRT;

    VOID ConfigureEndpoint(TonebusKernelRingBuffer* ring, BOOLEAN isCapture) {
        m_ring = ring;
        m_isCapture = isCapture;
    }

    TonebusKernelRingBuffer* Ring() const { return m_ring; }

private:
    TonebusKernelRingBuffer* m_ring = nullptr;
    BOOLEAN m_isCapture = FALSE;
};

NTSTATUS CreateTonebusWaveRT(
    _Out_ PUNKNOWN* Unknown,
    _In_ REFCLSID,
    _In_opt_ PUNKNOWN UnknownOuter,
    _In_ POOL_TYPE PoolType,
    _In_ TonebusKernelRingBuffer* Ring,
    _In_ BOOLEAN IsCapture);
