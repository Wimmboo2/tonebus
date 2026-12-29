#include "miniport_wavert.h"

namespace {

static KSDATARANGE_AUDIO g_PcmRanges[] = {
    {
        { sizeof(KSDATARANGE_AUDIO), 0, 0, 0,
          STATICGUIDOF(KSDATAFORMAT_TYPE_AUDIO),
          STATICGUIDOF(KSDATAFORMAT_SUBTYPE_PCM),
          STATICGUIDOF(KSDATAFORMAT_SPECIFIER_WAVEFORMATEX) },
        kTonebusChannels, 16, 16, kTonebusMinRate, kTonebusMaxRate
    },
    {
        { sizeof(KSDATARANGE_AUDIO), 0, 0, 0,
          STATICGUIDOF(KSDATAFORMAT_TYPE_AUDIO),
          STATICGUIDOF(KSDATAFORMAT_SUBTYPE_IEEE_FLOAT),
          STATICGUIDOF(KSDATAFORMAT_SPECIFIER_WAVEFORMATEX) },
        kTonebusChannels, 32, 32, kTonebusMinRate, kTonebusMaxRate
    }
};

static PKSDATARANGE g_PinDataRanges[] = {
    reinterpret_cast<PKSDATARANGE>(&g_PcmRanges[0]),
    reinterpret_cast<PKSDATARANGE>(&g_PcmRanges[1])
};

static KSDATARANGE g_BridgeRange = {
    sizeof(KSDATARANGE), 0, 0, 0,
    STATICGUIDOF(KSDATAFORMAT_TYPE_AUDIO),
    STATICGUIDOF(KSDATAFORMAT_SUBTYPE_ANALOG),
    STATICGUIDOF(KSDATAFORMAT_SPECIFIER_NONE)
};

static PKSDATARANGE g_BridgeRanges[] = { &g_BridgeRange };

static PCPIN_DESCRIPTOR g_RenderWavePins[] = {
    {
        1, 1, 0, nullptr,
        { 0, nullptr, 0, nullptr, SIZEOF_ARRAY(g_PinDataRanges), g_PinDataRanges,
          KSPIN_DATAFLOW_IN, KSPIN_COMMUNICATION_SINK, &KSCATEGORY_AUDIO, nullptr, 0 }
    },
    {
        0, 0, 0, nullptr,
        { 0, nullptr, 0, nullptr, SIZEOF_ARRAY(g_BridgeRanges), g_BridgeRanges,
          KSPIN_DATAFLOW_OUT, KSPIN_COMMUNICATION_NONE, &KSCATEGORY_AUDIO, nullptr, 0 }
    }
};

static PCPIN_DESCRIPTOR g_CaptureWavePins[] = {
    {
        0, 0, 0, nullptr,
        { 0, nullptr, 0, nullptr, SIZEOF_ARRAY(g_BridgeRanges), g_BridgeRanges,
          KSPIN_DATAFLOW_IN, KSPIN_COMMUNICATION_NONE, &KSCATEGORY_AUDIO, nullptr, 0 }
    },
    {
        1, 1, 0, nullptr,
        { 0, nullptr, 0, nullptr, SIZEOF_ARRAY(g_PinDataRanges), g_PinDataRanges,
          KSPIN_DATAFLOW_OUT, KSPIN_COMMUNICATION_SINK, &KSCATEGORY_AUDIO, nullptr, 0 }
    }
};

static PCCONNECTION_DESCRIPTOR g_WaveConnections[] = {
    { PCFILTER_NODE, 0, PCFILTER_NODE, 1 }
};

static PCFILTER_DESCRIPTOR g_RenderWaveFilter = {
    0, nullptr,
    sizeof(PCPIN_DESCRIPTOR), SIZEOF_ARRAY(g_RenderWavePins), g_RenderWavePins,
    0, 0, nullptr,
    sizeof(PCCONNECTION_DESCRIPTOR), SIZEOF_ARRAY(g_WaveConnections), g_WaveConnections,
    0, nullptr
};

static PCFILTER_DESCRIPTOR g_CaptureWaveFilter = {
    0, nullptr,
    sizeof(PCPIN_DESCRIPTOR), SIZEOF_ARRAY(g_CaptureWavePins), g_CaptureWavePins,
    0, 0, nullptr,
    sizeof(PCCONNECTION_DESCRIPTOR), SIZEOF_ARRAY(g_WaveConnections), g_WaveConnections,
    0, nullptr
};

static VOID TimerDpcRoutine(PKDPC, PVOID DeferredContext, PVOID, PVOID) {
    auto* stream = static_cast<CTonebusWaveRTStream*>(DeferredContext);
    if (stream) stream->OnTimerTick();
}

}  // namespace

CTonebusWaveRTStream::~CTonebusWaveRTStream() {
    KeCancelTimer(&m_timer);
    if (m_dmaBuf) {
        ExFreePoolWithTag(m_dmaBuf, TONEBUS_POOL_TAG);
        m_dmaBuf = nullptr;
    }
}

STDMETHODIMP CTonebusWaveRTStream::NonDelegatingQueryInterface(REFIID Interface, PVOID* Object) {
    if (IsEqualGUIDAligned(Interface, IID_IUnknown) ||
        IsEqualGUIDAligned(Interface, IID_IMiniportWaveRTStream) ||
        IsEqualGUIDAligned(Interface, IID_IMiniportWaveRTStreamNotification)) {
        *Object = PVOID(PMINIPORTWAVERTSTREAMNOTIFICATION(this));
        PUNKNOWN(*Object)->AddRef();
        return STATUS_SUCCESS;
    }
    *Object = nullptr;
    return STATUS_INVALID_PARAMETER;
}

STDMETHODIMP CTonebusWaveRTStream::Init(
    CTonebusWaveRT* Miniport,
    PPORTWAVERTSTREAM PortStream,
    BOOLEAN Capture,
    PKSDATAFORMAT DataFormat) {
    m_miniport = Miniport;
    m_portStream = PortStream;
    m_capture = Capture;
    KeInitializeTimer(&m_timer);
    KeInitializeDpc(&m_dpc, TimerDpcRoutine, this);
    return SetFormat(DataFormat);
}

STDMETHODIMP CTonebusWaveRTStream::SetFormat(PKSDATAFORMAT DataFormat) {
    if (!DataFormat) return STATUS_INVALID_PARAMETER;
    if (IsEqualGUIDAligned(DataFormat->Specifier, KSDATAFORMAT_SPECIFIER_WAVEFORMATEX)) {
        auto* wf = reinterpret_cast<PKSDATAFORMAT_WAVEFORMATEX>(DataFormat);
        const auto& fmt = wf->WaveFormatEx;
        if (fmt.nSamplesPerSec != 44100 && fmt.nSamplesPerSec != 48000) return STATUS_NOT_SUPPORTED;
        if (fmt.nChannels != kTonebusChannels) return STATUS_NOT_SUPPORTED;
        if (fmt.wBitsPerSample != 16 && fmt.wBitsPerSample != 32) return STATUS_NOT_SUPPORTED;
        m_sampleRate = fmt.nSamplesPerSec;
        m_bytesPerFrame = fmt.nBlockAlign;
        m_isFloat = (fmt.wBitsPerSample == 32);
        if (!m_capture && m_miniport && m_miniport->Ring()) {
            m_miniport->Ring()->SetRenderFormat(m_bytesPerFrame, m_isFloat);
        }
        return STATUS_SUCCESS;
    }
    return STATUS_NOT_SUPPORTED;
}

STDMETHODIMP CTonebusWaveRTStream::AllocateAudioBuffer(
    ULONG RequestedSize, PMDL* AudioBufferMdl, ULONG* ActualSize, ULONG* OffsetFromFirstPage, MEMORY_CACHING_TYPE* CacheType) {
    if (!AudioBufferMdl || !ActualSize || !OffsetFromFirstPage || !CacheType) return STATUS_INVALID_PARAMETER;
    const ULONG aligned = (RequestedSize + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1);
    m_dmaSize = max(aligned, static_cast<ULONG>(PAGE_SIZE));
    m_dmaBuf = static_cast<PUCHAR>(ExAllocatePool2(POOL_FLAG_NON_PAGED, m_dmaSize, TONEBUS_POOL_TAG));
    if (!m_dmaBuf) return STATUS_INSUFFICIENT_RESOURCES;
    RtlZeroMemory(m_dmaBuf, m_dmaSize);

    PMDL mdl = IoAllocateMdl(m_dmaBuf, m_dmaSize, FALSE, FALSE, nullptr);
    if (!mdl) {
        ExFreePoolWithTag(m_dmaBuf, TONEBUS_POOL_TAG);
        m_dmaBuf = nullptr;
        return STATUS_INSUFFICIENT_RESOURCES;
    }
    MmBuildMdlForNonPagedPool(mdl);
    *AudioBufferMdl = mdl;
    *ActualSize = m_dmaSize;
    *OffsetFromFirstPage = 0;
    *CacheType = MmCached;
    return STATUS_SUCCESS;
}

STDMETHODIMP CTonebusWaveRTStream::FreeAudioBuffer(PMDL AudioBufferMdl, ULONG) {
    if (AudioBufferMdl) IoFreeMdl(AudioBufferMdl);
    if (m_dmaBuf) {
        ExFreePoolWithTag(m_dmaBuf, TONEBUS_POOL_TAG);
        m_dmaBuf = nullptr;
    }
    m_dmaSize = 0;
    return STATUS_SUCCESS;
}

STDMETHODIMP CTonebusWaveRTStream::AllocateBufferWithNotification(
    ULONG, ULONG RequestedSize, PMDL* AudioBufferMdl, ULONG* ActualSize, ULONG* OffsetFromFirstPage, MEMORY_CACHING_TYPE* CacheType) {
    return AllocateAudioBuffer(RequestedSize, AudioBufferMdl, ActualSize, OffsetFromFirstPage, CacheType);
}

STDMETHODIMP CTonebusWaveRTStream::FreeBufferWithNotification(PMDL AudioBufferMdl, ULONG BufferSize) {
    return FreeAudioBuffer(AudioBufferMdl, BufferSize);
}

STDMETHODIMP CTonebusWaveRTStream::RegisterNotificationEvent(PKEVENT NotificationEvent) {
    m_notifEvent = NotificationEvent;
    return STATUS_SUCCESS;
}

STDMETHODIMP CTonebusWaveRTStream::UnregisterNotificationEvent(PKEVENT NotificationEvent) {
    if (m_notifEvent == NotificationEvent) m_notifEvent = nullptr;
    return STATUS_SUCCESS;
}

STDMETHODIMP CTonebusWaveRTStream::GetHWLatency(KSRTAUDIO_HWLATENCY* hwLatency) {
    if (!hwLatency) return STATUS_INVALID_PARAMETER;
    hwLatency->FifoSize = 0;
    hwLatency->ChipsetDelay = 0;
    hwLatency->CodecDelay = 0;
    return STATUS_SUCCESS;
}

STDMETHODIMP CTonebusWaveRTStream::GetPositionRegister(KSRTAUDIO_HWREGISTER*) { return STATUS_UNSUCCESSFUL; }
STDMETHODIMP CTonebusWaveRTStream::GetClockRegister(KSRTAUDIO_HWREGISTER*) { return STATUS_UNSUCCESSFUL; }
STDMETHODIMP CTonebusWaveRTStream::GetClockRegisterWithNotification(KSRTAUDIO_HWREGISTER*) { return STATUS_UNSUCCESSFUL; }

STDMETHODIMP CTonebusWaveRTStream::SetState(KSSTATE State) {
    m_state = State;
    if (State == KSSTATE_RUN) {
        LARGE_INTEGER due{};
        due.QuadPart = -100000LL;  // 10 ms period
        KeSetTimerEx(&m_timer, due, 10, &m_dpc);
    } else {
        KeCancelTimer(&m_timer);
        if (State == KSSTATE_STOP) {
            m_dmaPos = 0;
            m_linearPos = 0;
            if (!m_capture && m_miniport && m_miniport->Ring()) {
                m_miniport->Ring()->Reset();
            }
        }
    }
    return STATUS_SUCCESS;
}

STDMETHODIMP CTonebusWaveRTStream::GetPosition(PKSAUDIO_POSITION Position) {
    if (!Position) return STATUS_INVALID_PARAMETER;
    Position->PlayOffset = m_linearPos;
    Position->WriteOffset = m_linearPos;
    return STATUS_SUCCESS;
}

VOID CTonebusWaveRTStream::OnTimerTick() {
    if (m_state != KSSTATE_RUN || !m_dmaBuf || m_dmaSize == 0) return;
    if (!m_miniport || !m_miniport->Ring()) return;

    // 10 ms frame chunk transferred cleanly between render and capture via kernel ring buffer.
    const ULONG frames = m_sampleRate / 100;
    const ULONG bytes = min(frames * m_bytesPerFrame, m_dmaSize);
    const ULONG first = min(bytes, m_dmaSize - m_dmaPos);
    const ULONG second = bytes - first;

    if (m_capture) {
        m_miniport->Ring()->Read(m_dmaBuf + m_dmaPos, first);
        if (second > 0) m_miniport->Ring()->Read(m_dmaBuf, second);
    } else {
        m_miniport->Ring()->Write(m_dmaBuf + m_dmaPos, first);
        if (second > 0) m_miniport->Ring()->Write(m_dmaBuf, second);
    }

    m_dmaPos = (m_dmaPos + bytes) % m_dmaSize;
    m_linearPos += bytes;
    if (m_notifEvent) KeSetEvent(m_notifEvent, 0, FALSE);
}

CTonebusWaveRT::~CTonebusWaveRT() = default;

STDMETHODIMP CTonebusWaveRT::NonDelegatingQueryInterface(REFIID Interface, PVOID* Object) {
    if (IsEqualGUIDAligned(Interface, IID_IUnknown) ||
        IsEqualGUIDAligned(Interface, IID_IMiniport) ||
        IsEqualGUIDAligned(Interface, IID_IMiniportWaveRT)) {
        *Object = PVOID(PMINIPORTWAVERT(this));
        PUNKNOWN(*Object)->AddRef();
        return STATUS_SUCCESS;
    }
    *Object = nullptr;
    return STATUS_INVALID_PARAMETER;
}

STDMETHODIMP CTonebusWaveRT::Init(PUNKNOWN, PRESOURCELIST, PPORTWAVERT) { return STATUS_SUCCESS; }

STDMETHODIMP CTonebusWaveRT::GetDescription(PPCFILTER_DESCRIPTOR* Description) {
    if (!Description) return STATUS_INVALID_PARAMETER;
    *Description = m_isCapture ? &g_CaptureWaveFilter : &g_RenderWaveFilter;
    return STATUS_SUCCESS;
}

STDMETHODIMP CTonebusWaveRT::DataRangeIntersection(
    ULONG, PKSDATARANGE, PKSDATARANGE, ULONG, PVOID, PULONG) {
    return STATUS_NOT_IMPLEMENTED;
}

STDMETHODIMP CTonebusWaveRT::NewStream(
    PMINIPORTWAVERTSTREAM* Stream,
    PPORTWAVERTSTREAM PortStream,
    ULONG,
    BOOLEAN Capture,
    PKSDATAFORMAT DataFormat) {
    if (!Stream || !PortStream) return STATUS_INVALID_PARAMETER;
    auto* obj = new (NonPagedPoolNx, TONEBUS_POOL_TAG) CTonebusWaveRTStream(nullptr);
    if (!obj) return STATUS_INSUFFICIENT_RESOURCES;
    const NTSTATUS status = obj->Init(this, PortStream, Capture, DataFormat);
    if (!NT_SUCCESS(status)) {
        obj->Release();
        return status;
    }
    obj->AddRef();
    *Stream = static_cast<PMINIPORTWAVERTSTREAM>(obj);
    return STATUS_SUCCESS;
}

STDMETHODIMP CTonebusWaveRT::GetDeviceDescription(PDEVICE_DESCRIPTION DeviceDescription) {
    if (!DeviceDescription) return STATUS_INVALID_PARAMETER;
    RtlZeroMemory(DeviceDescription, sizeof(*DeviceDescription));
    DeviceDescription->Version = DEVICE_DESCRIPTION_VERSION;
    DeviceDescription->Master = TRUE;
    DeviceDescription->ScatterGather = TRUE;
    DeviceDescription->Dma32BitAddresses = TRUE;
    DeviceDescription->Dma64BitAddresses = TRUE;
    DeviceDescription->MaximumLength = 128 * 1024;
    return STATUS_SUCCESS;
}

NTSTATUS CreateTonebusWaveRT(
    PUNKNOWN* Unknown,
    REFCLSID,
    PUNKNOWN UnknownOuter,
    POOL_TYPE PoolType,
    TonebusKernelRingBuffer* Ring,
    BOOLEAN IsCapture) {
    if (!Unknown) return STATUS_INVALID_PARAMETER;
    auto* obj = new (PoolType, TONEBUS_POOL_TAG) CTonebusWaveRT(UnknownOuter);
    if (!obj) return STATUS_INSUFFICIENT_RESOURCES;
    obj->ConfigureEndpoint(Ring, IsCapture);
    obj->AddRef();
    *Unknown = static_cast<PUNKNOWN>(obj);
    return STATUS_SUCCESS;
}
