/*
 * libetw - High Performance ETW Library for Windows
 *
 * File: src/controller/session_mgr.c
 * Purpose: Implementation of ETW Session Lifecycle (Start/Stop/Flush).
 */

#include "../../include/libetw/controller.h"
#include "../../include/libetw/types.h"
#include "../common/internal_logging.h"
#include "controller_internal.h"

#include <stdlib.h> // for malloc/free

 // Helper to calculate total size needed for EVENT_TRACE_PROPERTIES
static size_t _CalculatePropertiesSize(LPCWSTR sessionName, LPCWSTR logFileName) {
    size_t size = sizeof(EVENT_TRACE_PROPERTIES);

    // Add space for Session Name (including null terminator)
    size += (wcslen(sessionName) + 1) * sizeof(wchar_t);

    // Add space for Log File Name (if present)
    if (logFileName) {
        size += (wcslen(logFileName) + 1) * sizeof(wchar_t);
    }

    return size;
}

_Check_return_
ETW_API ETW_RESULT ETW_CALL EtwControllerStart(
    _In_ const ETW_CONTROLLER_CONFIG* pConfig,
    _Out_ HETWCONTROLLER* phController
)
{
    if (!pConfig || !pConfig->SessionName || !phController) return ETW_E_INVALID_HANDLE;
    *phController = ETW_INVALID_CONTROLLER;

    // 1. Prepare Allocation for Properties
    size_t propsSize = _CalculatePropertiesSize(pConfig->SessionName, pConfig->LogFilePath);
    PEVENT_TRACE_PROPERTIES pProps = (PEVENT_TRACE_PROPERTIES)malloc(propsSize);

    if (!pProps) return ETW_E_INSUFFICIENT_BUFFER;

    ZeroMemory(pProps, propsSize);
    pProps->Wnode.BufferSize = (ULONG)propsSize;
    pProps->Wnode.Flags = WNODE_FLAG_TRACED_GUID;
    pProps->Wnode.ClientContext = (pConfig->ClockType == ETW_CLOCK_CPU_CYCLE) ? 1 :
        (pConfig->ClockType == ETW_CLOCK_PERF_COUNTER) ? 2 : 3;

    // 2. Apply Configuration
    // Standard System GUID (SystemTraceControlGuid) is used for Kernel Logger,
    // but for private sessions, we generate a random GUID or use NULL (Windows handles it).
    // We will let Windows assign the Guid for now.

    pProps->BufferSize = pConfig->BufferSizeKB;
    pProps->MinimumBuffers = pConfig->MinimumBuffers;
    pProps->MaximumBuffers = pConfig->MaximumBuffers;
    pProps->FlushTimer = pConfig->FlushTimerSeconds;

    // 3. Set Log File Mode
    pProps->LogFileMode = EVENT_TRACE_NO_PER_PROCESSOR_BUFFERING; // Simpler for consumption

    if (pConfig->Mode & ETW_MODE_REALTIME) {
        pProps->LogFileMode |= EVENT_TRACE_REAL_TIME_MODE;
    }
    if (pConfig->Mode & ETW_MODE_FILE) {
        pProps->LogFileMode |= EVENT_TRACE_FILE_MODE_SEQUENTIAL;
        // Note: Circular logging requires specific flags, keeping it simple for V1
        if (pConfig->MaxFileSizeMB > 0) {
            pProps->MaximumFileSize = pConfig->MaxFileSizeMB;
        }
    }

    // 4. Set Names (Offsets)
    // The struct expects the names to be appended immediately after the struct.
    // Memory Layout: [Struct] [SessionName\0] [LogFileName\0]

    LPWSTR pDest = (LPWSTR)((PBYTE)pProps + sizeof(EVENT_TRACE_PROPERTIES));

    // Session Name is mandatory here
    pProps->LoggerNameOffset = sizeof(EVENT_TRACE_PROPERTIES);
    wcscpy_s(pDest, (propsSize - sizeof(EVENT_TRACE_PROPERTIES)) / sizeof(wchar_t), pConfig->SessionName);
    pDest += wcslen(pConfig->SessionName) + 1;

    if (pConfig->LogFilePath) {
        pProps->LogFileNameOffset = (ULONG)((PBYTE)pDest - (PBYTE)pProps);
        wcscpy_s(pDest, (propsSize - pProps->LogFileNameOffset) / sizeof(wchar_t), pConfig->LogFilePath);
    }

    // 5. Allocate Controller State
    EtwControllerState* pState = (EtwControllerState*)calloc(1, sizeof(EtwControllerState));
    if (!pState) {
        free(pProps);
        return ETW_E_INSUFFICIENT_BUFFER;
    }
    wcsncpy_s(pState->SessionName, 256, pConfig->SessionName, _TRUNCATE);

    // 6. Call StartTrace
    TRACEHANDLE hSession = 0;
    ULONG status = StartTraceW(&hSession, pState->SessionName, pProps);

    free(pProps); // Done with properties

    if (status == ERROR_ALREADY_EXISTS) {
        // Decide policy: Do we return error? Or attach?
        // Usually, we return specific error so user can decide to Stop/Restart.
        ETW_LOG_WARN("Session already exists: %ls", pState->SessionName);
        free(pState);
        return ETW_E_SESSION_ALREADY_EXISTS;
    }

    if (status != ERROR_SUCCESS) {
        ETW_LOG_ERROR("StartTraceW failed: %u", status);
        free(pState);
        return HRESULT_FROM_WIN32(status);
    }

    pState->SessionHandle = hSession;
    pState->IsActive = 1;

    *phController = (HETWCONTROLLER)pState;
    return ETW_S_OK;
}

_Check_return_
ETW_API ETW_RESULT ETW_CALL EtwControllerStop(
    _In_ HETWCONTROLLER hController
)
{
    EtwControllerState* pState = (EtwControllerState*)hController;
    if (!pState || !pState->IsActive) return ETW_E_INVALID_HANDLE;

    // Prepare Properties structure (Required for StopTrace)
    // Only Wnode.BufferSize, LoggerNameOffset, and LogFileNameOffset need to be valid/NULL.
    size_t propsSize = sizeof(EVENT_TRACE_PROPERTIES) + (256 * sizeof(wchar_t)); // Buffer for name
    PEVENT_TRACE_PROPERTIES pProps = (PEVENT_TRACE_PROPERTIES)malloc(propsSize);
    if (!pProps) return ETW_E_INSUFFICIENT_BUFFER;

    ZeroMemory(pProps, propsSize);
    pProps->Wnode.BufferSize = (ULONG)propsSize;

    // StopTrace uses the SessionName passed in the 2nd argument, OR the handle.
    // Ideally use handle if we have it, but StartTrace usually returns a handle that is 
    // only valid for EnableTrace, NOT for ControlTrace (which often takes 0 as handle and name).
    // Let's use the Name.

    ULONG status = ControlTraceW(pState->SessionHandle, pState->SessionName, pProps, EVENT_TRACE_CONTROL_STOP);

    free(pProps);

    if (status != ERROR_SUCCESS && status != ERROR_MORE_DATA) {
        ETW_LOG_ERROR("StopTrace failed: %u", status);
        return HRESULT_FROM_WIN32(status);
    }

    pState->IsActive = 0;
    return ETW_S_OK;
}

_Check_return_
ETW_API ETW_RESULT ETW_CALL EtwControllerFlush(
    _In_ HETWCONTROLLER hController
)
{
    EtwControllerState* pState = (EtwControllerState*)hController;
    if (!pState || !pState->IsActive) return ETW_E_INVALID_HANDLE;

    size_t propsSize = sizeof(EVENT_TRACE_PROPERTIES) + (256 * sizeof(wchar_t));
    PEVENT_TRACE_PROPERTIES pProps = (PEVENT_TRACE_PROPERTIES)malloc(propsSize);
    if (!pProps) return ETW_E_INSUFFICIENT_BUFFER;

    ZeroMemory(pProps, propsSize);
    pProps->Wnode.BufferSize = (ULONG)propsSize;

    ULONG status = ControlTraceW(pState->SessionHandle, pState->SessionName, pProps, EVENT_TRACE_CONTROL_FLUSH);
    free(pProps);

    if (status != ERROR_SUCCESS) return HRESULT_FROM_WIN32(status);
    return ETW_S_OK;
}

ETW_API void ETW_CALL EtwControllerClose(
    _In_ HETWCONTROLLER hController
)
{
    EtwControllerState* pState = (EtwControllerState*)hController;
    if (!pState) return;

    // Logic: If the user closes the handle without stopping, the session becomes orphaned in the kernel.
    // This is sometimes desired (monitoring keeps running).
    // If you want strict RAII cleanup, call EtwControllerStop here.
    // We will stick to handle cleanup only (User must call Stop if they want to stop).

    free(pState);
}