#include <initguid.h>
#include "common.h"
#include "ringbuffer.h"
#include "miniport_topology.h"
#include "miniport_wavert.h"

namespace {

TonebusKernelRingBuffer g_ringBuffer;

NTSTATUS InstallSubdevice(
    _In_ PDEVICE_OBJECT DeviceObject,
    _In_opt_ PIRP Irp,
    _In_ PCWSTR Name,
    _In_ REFGUID PortClassId,
    _In_ BOOLEAN IsTopology,
    _In_ BOOLEAN IsCapture) {
    PPORT port = nullptr;
    NTSTATUS status = PcNewPort(&port, PortClassId);
    if (!NT_SUCCESS(status)) return status;

    PUNKNOWN miniport = nullptr;
    if (IsTopology) {
        status = CreateTonebusTopology(&miniport, CLSID_NULL, nullptr, NonPagedPoolNx, IsCapture);
    } else {
        status = CreateTonebusWaveRT(&miniport, CLSID_NULL, nullptr, NonPagedPoolNx, &g_ringBuffer, IsCapture);
    }
    if (!NT_SUCCESS(status)) {
        port->Release();
        return status;
    }

    status = port->Init(DeviceObject, Irp, miniport, nullptr, nullptr);
    if (NT_SUCCESS(status)) {
        status = PcRegisterSubdevice(DeviceObject, const_cast<PWSTR>(Name), port);
    }
    miniport->Release();
    port->Release();
    return status;
}

extern "C" NTSTATUS StartDevice(
    _In_ PDEVICE_OBJECT DeviceObject,
    _In_ PIRP Irp,
    _In_ PRESOURCELIST) {
    NTSTATUS status = g_ringBuffer.Initialize(kTonebusRingBytes);
    if (!NT_SUCCESS(status)) return status;

    // 1. Virtual Render Endpoint ("Tonebus Virtual Out")
    status = InstallSubdevice(DeviceObject, Irp, L"TonebusRenderTopo", CLSID_PortTopology, TRUE, FALSE);
    if (NT_SUCCESS(status)) {
        status = InstallSubdevice(DeviceObject, Irp, L"TonebusRenderWave", CLSID_PortWaveRT, FALSE, FALSE);
    }

    // 2. Virtual Capture Endpoint ("Tonebus - Voice Changer")
    if (NT_SUCCESS(status)) {
        status = InstallSubdevice(DeviceObject, Irp, L"TonebusCaptureTopo", CLSID_PortTopology, TRUE, TRUE);
    }
    if (NT_SUCCESS(status)) {
        status = InstallSubdevice(DeviceObject, Irp, L"TonebusCaptureWave", CLSID_PortWaveRT, FALSE, TRUE);
    }

    return status;
}

extern "C" NTSTATUS AddDevice(_In_ PDRIVER_OBJECT DriverObject, _In_ PDEVICE_OBJECT PhysicalDeviceObject) {
    return PcAddAdapterDevice(DriverObject, PhysicalDeviceObject, StartDevice, 4 /*MaxObjects*/, 0);
}

extern "C" VOID DriverUnload(_In_ PDRIVER_OBJECT) {
    g_ringBuffer.Cleanup();
}

}  // namespace

extern "C" NTSTATUS DriverEntry(_In_ PDRIVER_OBJECT DriverObject, _In_ PUNICODE_STRING RegistryPathName) {
    ExInitializeDriverRuntime(DrvRtPoolNxOptIn);
    NTSTATUS status = PcInitializeAdapterDriver(DriverObject, RegistryPathName, AddDevice);
    if (NT_SUCCESS(status)) {
        DriverObject->DriverUnload = DriverUnload;
    }
    return status;
}
