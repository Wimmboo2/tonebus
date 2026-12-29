#include "miniport_topology.h"

namespace {

static KSDATARANGE g_TopoBridgeRange = {
    sizeof(KSDATARANGE), 0, 0, 0,
    STATICGUIDOF(KSDATAFORMAT_TYPE_AUDIO),
    STATICGUIDOF(KSDATAFORMAT_SUBTYPE_ANALOG),
    STATICGUIDOF(KSDATAFORMAT_SPECIFIER_NONE)
};

static PKSDATARANGE g_TopoPinRanges[] = { &g_TopoBridgeRange };

static PCPIN_DESCRIPTOR g_RenderTopoPins[] = {
    {
        0, 0, 0, nullptr,
        { 0, nullptr, 0, nullptr, SIZEOF_ARRAY(g_TopoPinRanges), g_TopoPinRanges,
          KSPIN_DATAFLOW_IN, KSPIN_COMMUNICATION_NONE, &KSCATEGORY_AUDIO, nullptr, 0 }
    },
    {
        0, 0, 0, nullptr,
        { 0, nullptr, 0, nullptr, SIZEOF_ARRAY(g_TopoPinRanges), g_TopoPinRanges,
          KSPIN_DATAFLOW_OUT, KSPIN_COMMUNICATION_NONE, &KSNODETYPE_SPEAKER, nullptr, 0 }
    }
};

static PCPIN_DESCRIPTOR g_CaptureTopoPins[] = {
    {
        0, 0, 0, nullptr,
        { 0, nullptr, 0, nullptr, SIZEOF_ARRAY(g_TopoPinRanges), g_TopoPinRanges,
          KSPIN_DATAFLOW_IN, KSPIN_COMMUNICATION_NONE, &KSNODETYPE_MICROPHONE, nullptr, 0 }
    },
    {
        0, 0, 0, nullptr,
        { 0, nullptr, 0, nullptr, SIZEOF_ARRAY(g_TopoPinRanges), g_TopoPinRanges,
          KSPIN_DATAFLOW_OUT, KSPIN_COMMUNICATION_NONE, &KSCATEGORY_AUDIO, nullptr, 0 }
    }
};

static PCCONNECTION_DESCRIPTOR g_TopoConnections[] = {
    { PCFILTER_NODE, 0, PCFILTER_NODE, 1 }
};

static PCFILTER_DESCRIPTOR g_RenderTopoFilter = {
    0, nullptr,
    sizeof(PCPIN_DESCRIPTOR), SIZEOF_ARRAY(g_RenderTopoPins), g_RenderTopoPins,
    0, 0, nullptr,
    sizeof(PCCONNECTION_DESCRIPTOR), SIZEOF_ARRAY(g_TopoConnections), g_TopoConnections,
    0, nullptr
};

static PCFILTER_DESCRIPTOR g_CaptureTopoFilter = {
    0, nullptr,
    sizeof(PCPIN_DESCRIPTOR), SIZEOF_ARRAY(g_CaptureTopoPins), g_CaptureTopoPins,
    0, 0, nullptr,
    sizeof(PCCONNECTION_DESCRIPTOR), SIZEOF_ARRAY(g_TopoConnections), g_TopoConnections,
    0, nullptr
};

}  // namespace

CTonebusTopology::~CTonebusTopology() = default;

STDMETHODIMP CTonebusTopology::NonDelegatingQueryInterface(REFIID Interface, PVOID* Object) {
    if (IsEqualGUIDAligned(Interface, IID_IUnknown)) {
        *Object = PVOID(PUNKNOWN(this));
    } else if (IsEqualGUIDAligned(Interface, IID_IMiniport)) {
        *Object = PVOID(PMINIPORT(this));
    } else if (IsEqualGUIDAligned(Interface, IID_IMiniportTopology)) {
        *Object = PVOID(PMINIPORTTOPOLOGY(this));
    } else {
        *Object = nullptr;
        return STATUS_INVALID_PARAMETER;
    }
    PUNKNOWN(*Object)->AddRef();
    return STATUS_SUCCESS;
}

STDMETHODIMP CTonebusTopology::Init(PUNKNOWN, PRESOURCELIST, PPORTTOPOLOGY) {
    return STATUS_SUCCESS;
}

STDMETHODIMP CTonebusTopology::GetDescription(PPCFILTER_DESCRIPTOR* Description) {
    if (!Description) return STATUS_INVALID_PARAMETER;
    *Description = m_isCapture ? &g_CaptureTopoFilter : &g_RenderTopoFilter;
    return STATUS_SUCCESS;
}

STDMETHODIMP CTonebusTopology::DataRangeIntersection(
    ULONG, PKSDATARANGE, PKSDATARANGE, ULONG, PVOID, PULONG) {
    return STATUS_NOT_IMPLEMENTED;
}

NTSTATUS CreateTonebusTopology(
    PUNKNOWN* Unknown,
    REFCLSID,
    PUNKNOWN UnknownOuter,
    POOL_TYPE PoolType,
    BOOLEAN IsCapture) {
    if (!Unknown) return STATUS_INVALID_PARAMETER;
    auto* obj = new (PoolType, TONEBUS_POOL_TAG) CTonebusTopology(UnknownOuter);
    if (!obj) return STATUS_INSUFFICIENT_RESOURCES;
    obj->SetIsCapture(IsCapture);
    obj->AddRef();
    *Unknown = static_cast<PUNKNOWN>(obj);
    return STATUS_SUCCESS;
}
