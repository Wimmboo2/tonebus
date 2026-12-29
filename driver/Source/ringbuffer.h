#pragma once

#include "common.h"

// Spinlock-synchronized kernel circular ring buffer bridging the single
// virtual render endpoint ("Tonebus Virtual Out") to the single virtual
// capture endpoint ("Tonebus - Voice Changer"). Underruns zero-fill silence.
class TonebusKernelRingBuffer {
public:
    TonebusKernelRingBuffer() = default;

    NTSTATUS Initialize(ULONG capacityBytes) {
        KeInitializeSpinLock(&m_lock);
        m_capacity = capacityBytes;
        m_buffer = static_cast<PUCHAR>(ExAllocatePool2(POOL_FLAG_NON_PAGED, m_capacity, TONEBUS_POOL_TAG));
        if (!m_buffer) return STATUS_INSUFFICIENT_RESOURCES;
        RtlZeroMemory(m_buffer, m_capacity);
        m_readPos = 0;
        m_writePos = 0;
        m_available = 0;
        m_renderFormatBytesPerFrame = 8;
        m_renderIsFloat = TRUE;
        return STATUS_SUCCESS;
    }

    VOID Cleanup() {
        if (m_buffer) {
            ExFreePoolWithTag(m_buffer, TONEBUS_POOL_TAG);
            m_buffer = nullptr;
        }
        m_capacity = 0;
        m_readPos = 0;
        m_writePos = 0;
        m_available = 0;
    }

    VOID Reset() {
        KIRQL irql;
        KeAcquireSpinLock(&m_lock, &irql);
        m_readPos = 0;
        m_writePos = 0;
        m_available = 0;
        KeReleaseSpinLock(&m_lock, irql);
    }

    VOID SetRenderFormat(ULONG bytesPerFrame, BOOLEAN isFloat) {
        KIRQL irql;
        KeAcquireSpinLock(&m_lock, &irql);
        m_renderFormatBytesPerFrame = bytesPerFrame;
        m_renderIsFloat = isFloat;
        m_readPos = 0;
        m_writePos = 0;
        m_available = 0;
        KeReleaseSpinLock(&m_lock, irql);
    }

    VOID Write(const UCHAR* src, ULONG byteCount) {
        if (!m_buffer || !src || byteCount == 0) return;
        KIRQL irql;
        KeAcquireSpinLock(&m_lock, &irql);

        if (byteCount >= m_capacity) {
            src += (byteCount - m_capacity);
            byteCount = m_capacity;
        }

        // Drop oldest frames cleanly if writer laps reader.
        if (m_available + byteCount > m_capacity) {
            const ULONG drop = (m_available + byteCount) - m_capacity;
            m_readPos = (m_readPos + drop) % m_capacity;
            m_available -= drop;
        }

        const ULONG firstChunk = TbMin(byteCount, m_capacity - m_writePos);
        RtlCopyMemory(m_buffer + m_writePos, src, firstChunk);
        const ULONG secondChunk = byteCount - firstChunk;
        if (secondChunk > 0) {
            RtlCopyMemory(m_buffer, src + firstChunk, secondChunk);
        }
        m_writePos = (m_writePos + byteCount) % m_capacity;
        m_available += byteCount;

        KeReleaseSpinLock(&m_lock, irql);
    }

    VOID Read(UCHAR* dst, ULONG byteCount) {
        if (!dst || byteCount == 0) return;
        if (!m_buffer) {
            RtlZeroMemory(dst, byteCount);
            return;
        }

        KIRQL irql;
        KeAcquireSpinLock(&m_lock, &irql);

        const ULONG toRead = TbMin(byteCount, m_available);
        if (toRead > 0) {
            const ULONG firstChunk = TbMin(toRead, m_capacity - m_readPos);
            RtlCopyMemory(dst, m_buffer + m_readPos, firstChunk);
            const ULONG secondChunk = toRead - firstChunk;
            if (secondChunk > 0) {
                RtlCopyMemory(dst + firstChunk, m_buffer, secondChunk);
            }
            m_readPos = (m_readPos + toRead) % m_capacity;
            m_available -= toRead;
        }

        // Zero-fill silence on underrun so capture apps never receive stale samples.
        if (toRead < byteCount) {
            RtlZeroMemory(dst + toRead, byteCount - toRead);
        }

        KeReleaseSpinLock(&m_lock, irql);
    }

private:
    KSPIN_LOCK m_lock{};
    PUCHAR m_buffer = nullptr;
    ULONG m_capacity = 0;
    ULONG m_readPos = 0;
    ULONG m_writePos = 0;
    ULONG m_available = 0;
    ULONG m_renderFormatBytesPerFrame = 8;
    BOOLEAN m_renderIsFloat = TRUE;
};
