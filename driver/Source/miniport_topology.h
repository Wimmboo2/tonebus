#pragma once

#include "common.h"

class CTonebusTopology : public IMiniportTopology, public CUnknown {
public:
    DECLARE_STD_UNKNOWN();
    DEFINE_STD_CONSTRUCTOR(CTonebusTopology);
    ~CTonebusTopology() override;

    IMP_IMiniportTopology;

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
