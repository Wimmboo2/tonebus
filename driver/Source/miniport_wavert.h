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

    STDMETHODIMP AllocateAudioBuffer(
        _In_ ULONG RequestedSize,
        _Out_ PMDL* AudioBufferMdl,
        _Out_ ULONG* ActualSize,
        _Out_ ULONG* OffsetFromFirstPage,
        _Out_ MEMORY_CACHING_TYPE* CacheType) override;

    STDMETHODIMP FreeAudioBuffer(_In_opt_ PMDL AudioBufferMdl, _In_ ULONG BufferSize) override;
    STDMETHODIMP GetHWLatency(_Out_ KSRTAUDIO_HWLATENCY* hwLatency) override;
    STDMETHODIMP GetPositionRegister(_Out_ KSRTAUDIO_HWREGISTER* Register) override;
    STDMETHODIMP GetClockRegister(_Out_ KSRTAUDIO_HWREGISTER* Register) override;
    STDMETHODIMP SetState(_In_ KSSTATE State) override;
    STDMETHODIMP GetPosition(_Out_ PKSAUDIO_POSITION Position) override;
    STDMETHODIMP SetFormat(_In_ PKSDATAFORMAT DataFormat) override;

    STDMETHODIMP AllocateBufferWithNotification(
        _In_ ULONG NotificationCount,
        _In_ ULONG RequestedSize,
        _Out_ PMDL* AudioBufferMdl,
        _Out_ ULONG* ActualSize,
        _Out_ ULONG* OffsetFromFirstPage,
        _Out_ MEMORY_CACHING_TYPE* CacheType) override;

    STDMETHODIMP FreeBufferWithNotification(_In_ PMDL AudioBufferMdl, _In_ ULONG BufferSize) override;
    STDMETHODIMP RegisterNotificationEvent(_In_ PKEVENT NotificationEvent) override;
    STDMETHODIMP UnregisterNotificationEvent(_In_ PKEVENT NotificationEvent) override;
    STDMETHODIMP GetClockRegisterWithNotification(_Out_ KSRTAUDIO_HWREGISTER* Register);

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

    STDMETHODIMP Init(
        _In_ PUNKNOWN UnknownAdapter,
        _In_ PRESOURCELIST ResourceList,
        _In_ PPORTWAVERT Port) override;

    STDMETHODIMP GetDescription(_Out_ PPCFILTER_DESCRIPTOR* Description) override;
    STDMETHODIMP DataRangeIntersection(
        _In_ ULONG PinId,
        _In_ PKSDATARANGE DataRange,
        _In_ PKSDATARANGE MatchingDataRange,
        _In_ ULONG OutputBufferLength,
        _Out_writes_bytes_to_opt_(OutputBufferLength, *ResultantFormatLength) PVOID ResultantFormat,
        _Out_ PULONG ResultantFormatLength) override;

    STDMETHODIMP NewStream(
        _Out_ PMINIPORTWAVERTSTREAM* Stream,
        _In_ PPORTWAVERTSTREAM PortStream,
        _In_ ULONG Pin,
        _In_ BOOLEAN Capture,
        _In_ PKSDATAFORMAT DataFormat) override;

    STDMETHODIMP GetDeviceDescription(_Out_ PDEVICE_DESCRIPTION DeviceDescription) override;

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
