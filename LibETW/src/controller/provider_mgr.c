/*
 * libetw - High Performance ETW Library for Windows
 *
 * File: src/controller/provider_mgr.c
 * Purpose: Implementation of Provider Enablement (EnableTraceEx2).
 */

#include "../../include/libetw/controller.h"
#include "../../include/libetw/types.h"
#include "../common/internal_logging.h"
#include "controller_internal.h"
#include <evntcons.h>

 // =============================================================
 // API Implementation
 // =============================================================

_Check_return_
ETW_API ETW_RESULT ETW_CALL EtwControllerEnableProvider(
    _In_ HETWCONTROLLER hController,
    _In_ REFGUID ProviderId,
    _In_ UCHAR Level,
    _In_ ULONGLONG MatchAnyKeyword,
    _In_ ULONGLONG MatchAllKeyword
)
{
    EtwControllerState* pState = (EtwControllerState*)hController;

    if (!pState || !pState->IsActive) return ETW_E_INVALID_HANDLE;
    if (!ProviderId) return ETW_E_INVALID_HANDLE;

    // EnableTraceEx2 Parameters
    ENABLE_TRACE_PARAMETERS params = { 0 };
    params.Version = ENABLE_TRACE_PARAMETERS_VERSION_2;
    params.EnableProperty = EVENT_ENABLE_PROPERTY_SID; // Useful for security tools (gets User SID)

    // Setup Filter (if user provided MatchAll, otherwise 0)
    if (MatchAllKeyword != 0) {
        // SourceId is required if using Version 2 parameters with filter? 
        // Actually, strictly speaking, MatchAllKeyword is passed via the struct in Ex2.
        params.EnableFilterDesc = NULL;
        params.FilterDescCount = 0;
    }

    // Note: EnableTraceEx2 allows precise filtering. 
    // Arguments:
    // 1. TraceHandle (Session Handle)
    // 2. ProviderId
    // 3. ControlCode (ENABLE)
    // 4. Level
    // 5. MatchAnyKeyword
    // 6. MatchAllKeyword
    // 7. Timeout
    // 8. Parameters

    ULONG status = EnableTraceEx2(
        pState->SessionHandle,
        (LPCGUID)ProviderId,
        EVENT_CONTROL_CODE_ENABLE_PROVIDER,
        Level,
        MatchAnyKeyword,
        MatchAllKeyword,
        0, // Timeout (0 = Asynchronous/Default)
        &params
    );

    if (status != ERROR_SUCCESS) {
        ETW_LOG_ERROR("EnableTraceEx2 failed: %u", status);
        return HRESULT_FROM_WIN32(status);
    }

    return ETW_S_OK;
}

_Check_return_
ETW_API ETW_RESULT ETW_CALL EtwControllerDisableProvider(
    _In_ HETWCONTROLLER hController,
    _In_ REFGUID ProviderId
)
{
    EtwControllerState* pState = (EtwControllerState*)hController;

    if (!pState || !pState->IsActive) return ETW_E_INVALID_HANDLE;
    if (!ProviderId) return ETW_E_INVALID_HANDLE;

    // Control Code: DISABLE
    ULONG status = EnableTraceEx2(
        pState->SessionHandle,
        (LPCGUID)ProviderId,
        EVENT_CONTROL_CODE_DISABLE_PROVIDER,
        0, // Level ignored
        0, // Keywords ignored
        0,
        0,
        NULL
    );

    if (status != ERROR_SUCCESS && status != ERROR_NOT_FOUND) {
        ETW_LOG_WARN("Failed to disable provider: %u", status);
        return HRESULT_FROM_WIN32(status);
    }

    return ETW_S_OK;
}