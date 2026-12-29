#pragma once

#include "common.h"

class CTonebusTopology : public IMiniportTopology, public CUnknown {
public:
    DECLARE_STD_UNKNOWN();
    DEFINE_STD_CONSTRUCTOR(CTonebusTopology);
    ~CTonebusTopology() override;

    STDMETHODIMP Init(
        _In_ PUNKNOWN UnknownAdapter,
        _In_ PRESOURCELIST ResourceList,
        _In_ PPORTTOPOLOGY Port) override;

    STDMETHODIMP GetDescription(_Out_ PPCFILTER_DESCRIPTOR* Description) override;
    STDMETHODIMP DataRangeIntersection(
        _In_ ULONG PinId,
        _In_ PKSDATARANGE DataRange,
        _In_ PKSDATARANGE MatchingDataRange,
        _In_ ULONG OutputBufferLength,
        _Out_writes_bytes_to_opt_(OutputBufferLength, *ResultantFormatLength) PVOID ResultantFormat,
        _Out_ PULONG ResultantFormatLength) override;

    VOID SetIsCapture(BOOLEAN isCapture) { m_isCapture = isCapture; }

private:
    BOOLEAN m_isCapture = FALSE;
};

NTSTATUS CreateTonebusTopology(
    _Out_ PUNKNOWN* Unknown,
    _In_ REFCLSID,
    _In_opt_ PUNKNOWN UnknownOuter,
    _In_ POOL_TYPE PoolType,
    _In_ BOOLEAN IsCapture);
