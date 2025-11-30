/*
 * libetw - High Performance ETW Library for Windows
 *
 * File: src/consumer/processing_loop.c
 * Purpose: The blocking ProcessTrace loop and the Event Callback Thunk.
 */

 // Corrected Paths
#include "../../include/libetw/consumer.h"
#include "../../include/libetw/types.h"
#include "../common/internal_logging.h"
#include "consumer_internal.h" 

// =============================================================
// Callback Thunks
// =============================================================

/**
 * @brief The static function passed to Windows OpenTrace.
 * Windows calls this for every event.
 */
void WINAPI _EtwEventCallbackThunk(PEVENT_RECORD pEvent)
{
    // Safety checks
    if (!pEvent || !pEvent->UserContext) return;

    // 1. Recover our internal state
    EtwConsumerState* pConsumer = (EtwConsumerState*)pEvent->UserContext;

    // 2. Invoke User Callback
    // We cast PEVENT_RECORD -> HETWEVENT (Opaque) for API safety.
    if (pConsumer->EventCallback) {
        pConsumer->EventCallback((HETWEVENT)pEvent, pConsumer->UserContext);
    }
}

/**
 * @brief The static function passed to Windows for Buffer Stats.
 */
ULONG WINAPI _EtwBufferCallbackThunk(PEVENT_TRACE_LOGFILEW pLogFile)
{
    if (!pLogFile || !pLogFile->Context) return TRUE;

    EtwConsumerState* pConsumer = (EtwConsumerState*)pLogFile->Context;

    if (pConsumer->BufferCallback) {
        // Retrieve stats from the logfile structure
        ULONG eventsLost = pLogFile->EventsLost;
        ULONG buffersRead = pLogFile->BuffersRead;

        BOOL continueProcessing = pConsumer->BufferCallback(
            eventsLost,
            buffersRead,
            pConsumer->UserContext
        );

        // ProcessTrace expects TRUE to continue, FALSE to stop.
        return continueProcessing ? TRUE : FALSE;
    }

    return TRUE; // Default continue
}

// =============================================================
// Processing Loop Implementation
// =============================================================

_Check_return_
ETW_API ETW_RESULT ETW_CALL EtwConsumerProcess(
    _In_ HETWCONSUMER hConsumer
)
{
    EtwConsumerState* pConsumer = (EtwConsumerState*)hConsumer;

    if (!pConsumer) return ETW_E_INVALID_HANDLE;

    if (pConsumer->TraceHandle == INVALID_PROCESSTRACE_HANDLE) {
        ETW_LOG_ERROR("EtwConsumerProcess called with invalid TraceHandle");
        return ETW_E_INVALID_HANDLE;
    }

    // 1. Set Processing Flag
    InterlockedExchange(&pConsumer->IsProcessing, 1);

    ETW_LOG_INFO("Starting ProcessTrace loop for: %ls", pConsumer->SourceName);

    // 2. Enter Blocking Loop
    // ProcessTrace is a blocking Windows API call.
    FILETIME startTime = { 0 };
    FILETIME endTime = { 0 };

    ULONG status = ProcessTrace(
        &pConsumer->TraceHandle,
        1,          // Handle Count
        &startTime, // Start Time (0 = beginning)
        &endTime    // End Time (0 = indefinite)
    );

    // 3. Cleanup
    InterlockedExchange(&pConsumer->IsProcessing, 0);

    // 4. Handle Return Status
    // ERROR_CTX_CLOSE_PENDING is normal if we called CloseTrace() to stop it.
    if (status != ERROR_SUCCESS && status != ERROR_CANCELLED && status != ERROR_CTX_CLOSE_PENDING) {
        ETW_LOG_ERROR("ProcessTrace failed with error: %u", status);
        return HRESULT_FROM_WIN32(status);
    }

    ETW_LOG_INFO("ProcessTrace loop exited cleanly.");
    return ETW_S_OK;
}