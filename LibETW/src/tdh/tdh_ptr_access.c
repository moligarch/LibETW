/*
 * libetw - High Performance ETW Library for Windows
 *
 * File: src/tdh/tdh_ptr_access.c
 * Purpose: Implementation of high-performance data extraction using TDH.
 * Includes a "Last-Seen" cache to minimize TdhGetEventInformation calls.
 */

#include "../../include/libetw/consumer.h"
#include "../../include/libetw/types.h"
#include "../common/internal_logging.h"
#include "../common/memory_arena.h"

#include <limits.h>
#include <tdh.h>
#include <windows.h>
#include <malloc.h>
#include <sal.h>

#pragma comment(lib, "tdh.lib")

 // =============================================================
 // 1. Internal Caching & Buffers
 // =============================================================

 // A simple cache to hold the metadata of the last processed event.
typedef struct _TDH_CACHE_ENTRY {
    GUID ProviderId;
    USHORT EventId;
    UCHAR Opcode;
    UCHAR Version;
    PTRACE_EVENT_INFO pInfo; // Malloc'd buffer
    ULONG BufferSize;
} TDH_CACHE_ENTRY;

// Thread-Local cache to avoid locking in the hot path
static __declspec(thread) TDH_CACHE_ENTRY g_TdhCache = { 0 };

// --- ARENA IMPLEMENTATION ---

// 64KB per thread for transient string/data parsing
#define ARENA_SIZE 65536 
static __declspec(thread) BYTE g_ArenaStorage[ARENA_SIZE];
static __declspec(thread) MemoryArena g_Arena = { 0 };
static __declspec(thread) BOOL g_ArenaInitialized = FALSE;

// Called by processing_loop.c before every event callback
void _EtwTdhResetArena(void) {
    if (!g_ArenaInitialized) {
        ArenaInit(&g_Arena, g_ArenaStorage, ARENA_SIZE);
        g_ArenaInitialized = TRUE;
    }
    else {
        ArenaReset(&g_Arena);
    }
}

// Thread-Local scratch buffer for string/property extraction
// 32KB is usually sufficient for even large command lines.
#define SCRATCH_BUFFER_SIZE 32768
static __declspec(thread) BYTE g_ScratchBuffer[SCRATCH_BUFFER_SIZE];

/**
 * @brief Retrieves TRACE_EVENT_INFO for an event.
 * Checks the single-slot cache first. If miss, calls TDH.
 */
static PTRACE_EVENT_INFO _GetEventInfo(PEVENT_RECORD pEvent) {
    if (!pEvent) return NULL;

    // 1. Check Cache Hit
    if (IsEqualGUID(&pEvent->EventHeader.ProviderId, &g_TdhCache.ProviderId) &&
        pEvent->EventHeader.EventDescriptor.Id == g_TdhCache.EventId &&
        pEvent->EventHeader.EventDescriptor.Opcode == g_TdhCache.Opcode &&
        pEvent->EventHeader.EventDescriptor.Version == g_TdhCache.Version &&
        g_TdhCache.pInfo != NULL)
    {
        return g_TdhCache.pInfo;
    }

    // 2. Cache Miss - Prepare to load
    ULONG bufferSize = 0;
    ULONG status = TdhGetEventInformation(pEvent, 0, NULL, NULL, &bufferSize);

    if (status != ERROR_INSUFFICIENT_BUFFER) {
        return NULL;
    }

    // 3. Reallocate Cache Buffer if needed
    if (g_TdhCache.pInfo == NULL || g_TdhCache.BufferSize < bufferSize) {
        if (g_TdhCache.pInfo) free(g_TdhCache.pInfo);

        g_TdhCache.pInfo = (PTRACE_EVENT_INFO)malloc(bufferSize);
        if (!g_TdhCache.pInfo) return NULL; // OOM
        g_TdhCache.BufferSize = bufferSize;
    }

    // 4. Load Data
    status = TdhGetEventInformation(pEvent, 0, NULL, g_TdhCache.pInfo, &bufferSize);
    if (status != ERROR_SUCCESS) {
        return NULL;
    }

    // 5. Update Cache Tags
    g_TdhCache.ProviderId = pEvent->EventHeader.ProviderId;
    g_TdhCache.EventId = pEvent->EventHeader.EventDescriptor.Id;
    g_TdhCache.Opcode = pEvent->EventHeader.EventDescriptor.Opcode;
    g_TdhCache.Version = pEvent->EventHeader.EventDescriptor.Version;

    return g_TdhCache.pInfo;
}

// =============================================================
// 2. Public API Implementation
// =============================================================

ETW_API void ETW_CALL EtwEventGetHeader(
    _In_ HETWEVENT hEvent,
    _Out_ PEVENT_HEADER* ppHeader
)
{
    PEVENT_RECORD pRecord = (PEVENT_RECORD)hEvent;
    if (pRecord && ppHeader) {
        *ppHeader = &pRecord->EventHeader;
    }
}

_Check_return_
ETW_API ETW_RESULT ETW_CALL EtwEventGetPropertyIndex(
    _In_ HETWEVENT hEvent,
    _In_z_ LPCWSTR PropertyName,
    _Out_ ULONG* pPropertyIndex
)
{
    PEVENT_RECORD pRecord = (PEVENT_RECORD)hEvent;
    if (!pRecord || !PropertyName || !pPropertyIndex) return ETW_E_INVALID_HANDLE;

    PTRACE_EVENT_INFO pInfo = _GetEventInfo(pRecord);
    if (!pInfo) return ETW_E_INTERNAL_ERROR;

    // Iterate through top-level properties
    for (ULONG i = 0; i < pInfo->TopLevelPropertyCount; i++) {
        LPWSTR pName = (LPWSTR)((PBYTE)pInfo + pInfo->EventPropertyInfoArray[i].NameOffset);

        if (wcscmp(pName, PropertyName) == 0) {
            *pPropertyIndex = i;
            return ETW_S_OK;
        }
    }

    return ETW_E_PROPERTY_NOT_FOUND;
}

_Check_return_
ETW_API ETW_RESULT ETW_CALL EtwEventReadUInt32(
    _In_ HETWEVENT hEvent,
    _In_ ULONG PropertyIndex,
    _Out_ UINT32* pValue
)
{
    PEVENT_RECORD pRecord = (PEVENT_RECORD)hEvent;
    if (!pRecord || !pValue) return ETW_E_INVALID_HANDLE;

    PTRACE_EVENT_INFO pInfo = _GetEventInfo(pRecord);
    if (!pInfo) return ETW_E_INTERNAL_ERROR;

    if (PropertyIndex >= pInfo->TopLevelPropertyCount) return ETW_E_INVALID_HANDLE;

    PROPERTY_DATA_DESCRIPTOR descriptor = { 0 };
    descriptor.PropertyName = (ULONGLONG)((PBYTE)pInfo + pInfo->EventPropertyInfoArray[PropertyIndex].NameOffset);
    descriptor.ArrayIndex = ULONG_MAX;

    ULONG bufferSize = sizeof(UINT32);
    // TdhGetProperty handles the extraction and type coercion if possible
    ULONG status = TdhGetProperty(pRecord, 0, NULL, 1, &descriptor, bufferSize, (PBYTE)pValue);

    if (status != ERROR_SUCCESS) return HRESULT_FROM_WIN32(status);
    return ETW_S_OK;
}

_Check_return_
ETW_API ETW_RESULT ETW_CALL EtwEventReadUInt64(
    _In_ HETWEVENT hEvent,
    _In_ ULONG PropertyIndex,
    _Out_ UINT64* pValue
)
{
    PEVENT_RECORD pRecord = (PEVENT_RECORD)hEvent;
    if (!pRecord || !pValue) return ETW_E_INVALID_HANDLE;

    PTRACE_EVENT_INFO pInfo = _GetEventInfo(pRecord);
    if (!pInfo) return ETW_E_INTERNAL_ERROR;

    if (PropertyIndex >= pInfo->TopLevelPropertyCount) return ETW_E_INVALID_HANDLE;

    PROPERTY_DATA_DESCRIPTOR descriptor = { 0 };
    descriptor.PropertyName = (ULONGLONG)((PBYTE)pInfo + pInfo->EventPropertyInfoArray[PropertyIndex].NameOffset);
    descriptor.ArrayIndex = ULONG_MAX;

    ULONG bufferSize = sizeof(UINT64);
    ULONG status = TdhGetProperty(pRecord, 0, NULL, 1, &descriptor, bufferSize, (PBYTE)pValue);

    if (status != ERROR_SUCCESS) return HRESULT_FROM_WIN32(status);
    return ETW_S_OK;
}

_Check_return_
ETW_API ETW_RESULT ETW_CALL EtwEventReadString(
    _In_ HETWEVENT hEvent,
    _In_ ULONG PropertyIndex,
    _Out_ LPCWSTR* ppString,
    _Out_opt_ ULONG* pLengthBytes
)
{
    PEVENT_RECORD pRecord = (PEVENT_RECORD)hEvent;
    if (!pRecord || !ppString) return ETW_E_INVALID_HANDLE;

    // Ensure Arena is initialized (in case Reset wasn't called yet)
    if (!g_ArenaInitialized) {
        ArenaInit(&g_Arena, g_ArenaStorage, ARENA_SIZE);
        g_ArenaInitialized = TRUE;
    }

    PTRACE_EVENT_INFO pInfo = _GetEventInfo(pRecord);
    if (!pInfo) return ETW_E_INTERNAL_ERROR;

    if (PropertyIndex >= pInfo->TopLevelPropertyCount) return ETW_E_INVALID_HANDLE;

    PROPERTY_DATA_DESCRIPTOR descriptor = { 0 };
    descriptor.PropertyName = (ULONGLONG)((PBYTE)pInfo + pInfo->EventPropertyInfoArray[PropertyIndex].NameOffset);
    descriptor.ArrayIndex = ULONG_MAX;

    // 1. Determine size
    ULONG propertySize = 0;
    ULONG status = TdhGetPropertySize(pRecord, 0, NULL, 1, &descriptor, &propertySize);
    if (status != ERROR_SUCCESS) return HRESULT_FROM_WIN32(status);

    // 2. Allocate from Arena (Linear, Zero Overhead)
    void* pBuffer = ArenaAlloc(&g_Arena, propertySize);
    if (!pBuffer) {
        return ETW_E_INSUFFICIENT_BUFFER; // Arena Full
    }

    // 3. Fetch into Arena Memory
    status = TdhGetProperty(pRecord, 0, NULL, 1, &descriptor, propertySize, (PBYTE)pBuffer);
    if (status != ERROR_SUCCESS) return HRESULT_FROM_WIN32(status);

    *ppString = (LPCWSTR)pBuffer;

    if (pLengthBytes) {
        *pLengthBytes = propertySize;
    }

    return ETW_S_OK;
}

_Check_return_
ETW_API ETW_RESULT ETW_CALL EtwEventReadPointer(
    _In_ HETWEVENT hEvent,
    _In_ ULONG PropertyIndex,
    _Out_ PVOID* ppData,
    _Out_ ULONG* pDataSize
)
{
    // High-complexity Zero-Copy not implemented in V1.
    // TdhGetProperty requires copying to a buffer. 
    // Users should use EtwEventReadUInt64 (for pointers) or EtwEventReadString.
    return ETW_E_INTERNAL_ERROR;
}