/*
 * libetw - High Performance ETW Library for Windows
 *
 * File: src/consumer/consumer_ctx.c
 * Purpose: Implementation of the Consumer Handle (HETWCONSUMER) and lifecycle management.
 */

 // Corrected Paths
#include "../../include/libetw/consumer.h"
#include "../../include/libetw/types.h"
#include "../common/internal_logging.h"
#include "consumer_internal.h" 

#include <malloc.h>

// Forward declaration of the global callback thunks (implemented in processing_loop.c)
void WINAPI _EtwEventCallbackThunk(PEVENT_RECORD pEvent);
ULONG WINAPI _EtwBufferCallbackThunk(PEVENT_TRACE_LOGFILEW pLogFile);

_Check_return_
ETW_API ETW_RESULT ETW_CALL EtwConsumerOpen(
    _In_z_ LPCWSTR SourceName,
    _In_ ETW_SESSION_MODE Mode,
    _In_ ETW_EVENT_CALLBACK EventCallback,
    _In_opt_ ETW_BUFFER_CALLBACK BufferCallback,
    _In_opt_ PVOID pUserContext,
    _Out_ HETWCONSUMER* phConsumer
)
{
    if (!phConsumer) return ETW_E_INVALID_HANDLE;
    *phConsumer = ETW_INVALID_CONSUMER;

    if (!SourceName || !EventCallback) {
        ETW_LOG_ERROR("EtwConsumerOpen: Invalid arguments (SourceName or Callback is NULL)");
        return ETW_E_INVALID_HANDLE;
    }

    // 1. Allocate the Consumer Context
    // We use calloc to ensure zero-initialization
    EtwConsumerState* pConsumer = (EtwConsumerState*)calloc(1, sizeof(EtwConsumerState));
    if (!pConsumer) {
        return ETW_E_INSUFFICIENT_BUFFER; // Or E_OUTOFMEMORY
    }

    // 2. Initialize State
    pConsumer->Mode = Mode;
    pConsumer->EventCallback = EventCallback;
    pConsumer->BufferCallback = BufferCallback;
    pConsumer->UserContext = pUserContext;
    wcsncpy_s(pConsumer->SourceName, 256, SourceName, _TRUNCATE);
    pConsumer->IsProcessing = 0;

    // 3. Configure EVENT_TRACE_LOGFILE structure
    EVENT_TRACE_LOGFILEW logFile = { 0 };

    // Set the Name or File Path based on Mode
    if (Mode & ETW_MODE_FILE) {
        logFile.LogFileName = (LPWSTR)pConsumer->SourceName;
    }
    else {
        logFile.LoggerName = (LPWSTR)pConsumer->SourceName;
        logFile.ProcessTraceMode = PROCESS_TRACE_MODE_REAL_TIME;
    }

    // Set Processing Mode (Event Record is modern, Raw is legacy)
    logFile.ProcessTraceMode |= PROCESS_TRACE_MODE_EVENT_RECORD;

    // Set Callbacks
    // IMPORTANT: We pass the 'pConsumer' pointer as the Context to the thunk
    logFile.Context = pConsumer;
    logFile.EventRecordCallback = _EtwEventCallbackThunk;

    if (BufferCallback) {
        logFile.BufferCallback = _EtwBufferCallbackThunk;
    }

    // 4. Call OpenTrace
    pConsumer->TraceHandle = OpenTraceW(&logFile);

    if (pConsumer->TraceHandle == INVALID_PROCESSTRACE_HANDLE) {
        DWORD dwErr = GetLastError();
        ETW_LOG_ERROR("OpenTraceW failed with error: %u", dwErr);
        free(pConsumer);
        return HRESULT_FROM_WIN32(dwErr);
    }

    ETW_LOG_INFO("Consumer Opened: %ls (Handle: 0x%llx)", pConsumer->SourceName, pConsumer->TraceHandle);

    *phConsumer = (HETWCONSUMER)pConsumer;
    return ETW_S_OK;
}

ETW_API void ETW_CALL EtwConsumerClose(
    _In_ HETWCONSUMER hConsumer
)
{
    EtwConsumerState* pConsumer = (EtwConsumerState*)hConsumer;
    if (!pConsumer) return;

    // Ensure we stop before closing
    if (InterlockedCompareExchange(&pConsumer->IsProcessing, 0, 1) == 1) {
        EtwConsumerStop(hConsumer);
    }

    // CloseTrace invalidates the handle
    if (pConsumer->TraceHandle != INVALID_PROCESSTRACE_HANDLE) {
        CloseTrace(pConsumer->TraceHandle);
        pConsumer->TraceHandle = INVALID_PROCESSTRACE_HANDLE;
    }

    ETW_LOG_INFO("Consumer Closed: %ls", pConsumer->SourceName);
    free(pConsumer);
}

ETW_API ETW_RESULT ETW_CALL EtwConsumerStop(
    _In_ HETWCONSUMER hConsumer
)
{
    EtwConsumerState* pConsumer = (EtwConsumerState*)hConsumer;
    if (!pConsumer) return ETW_E_INVALID_HANDLE;

    // If not processing, nothing to do
    if (pConsumer->IsProcessing == 0) return ETW_S_OK;

    ETW_LOG_INFO("Stopping Consumer: %ls", pConsumer->SourceName);

    // CloseTrace breaks the ProcessTrace loop
    if (pConsumer->TraceHandle != INVALID_PROCESSTRACE_HANDLE) {
        DWORD status = CloseTrace(pConsumer->TraceHandle);
        if (status != ERROR_SUCCESS) {
            ETW_LOG_WARN("CloseTrace failed during Stop: %u", status);
        }
        // Mark handle as invalid so we don't close it again
        pConsumer->TraceHandle = INVALID_PROCESSTRACE_HANDLE;
    }

    InterlockedExchange(&pConsumer->IsProcessing, 0);
    return ETW_S_OK;
}