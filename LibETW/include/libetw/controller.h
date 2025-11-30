/*
 * libetw - High Performance ETW Library for Windows
 *
 * File: include/libetw/controller.h
 * Purpose: Controller API for starting/stopping sessions and enabling providers.
 */

#pragma once

#ifndef LIBETW_CONTROLLER_H
#define LIBETW_CONTROLLER_H

#include "types.h"
#include <sal.h>

#ifdef __cplusplus
extern "C" {
#endif

    // =============================================================
    // 1. Session Lifecycle Management
    // =============================================================

    /**
     * @brief Starts a new ETW Trace Session in the kernel.
     * Allocates the HETWCONTROLLER handle to manage it.
     * * Note: If a session with the same name already exists:
     * - If it's orphaned (no active controller), this may try to stop/restart it
     * or return ETW_E_SESSION_ALREADY_EXISTS depending on implementation policy.
     * * @param pConfig [In] Configuration parameters (Buffer sizes, Mode, Name).
     * @param phController [Out] Receives the opaque controller handle.
     */
    _Check_return_
        ETW_API ETW_RESULT ETW_CALL EtwControllerStart(
            _In_ const ETW_CONTROLLER_CONFIG* pConfig,
            _Out_ HETWCONTROLLER* phController
        );

    /**
     * @brief Stops the ETW Trace Session.
     * Flushes all buffers to the consumer/file and disables the session in the kernel.
     * * @param hController [In] Handle to the controller.
     */
    _Check_return_
        ETW_API ETW_RESULT ETW_CALL EtwControllerStop(
            _In_ HETWCONTROLLER hController
        );

    /**
     * @brief Flushes active buffers to the consumer/file without stopping.
     * Useful for ensuring data is persisted or delivered during low-volume periods.
     * * @param hController [In] Handle to the controller.
     */
    _Check_return_
        ETW_API ETW_RESULT ETW_CALL EtwControllerFlush(
            _In_ HETWCONTROLLER hController
        );

    /**
     * @brief Closes the controller handle and frees user-mode resources.
     * * WARNING: If EtwControllerStop was not called, the session may remain
     * active in the kernel (orphaned) until the system reboots or another
     * tool stops it. Always call EtwControllerStop first unless you intend
     * to leave the session running (e.g., flight recorder mode).
     * * @param hController [In] Handle to close.
     */
    ETW_API void ETW_CALL EtwControllerClose(
        _In_ HETWCONTROLLER hController
    );

    // =============================================================
    // 2. Provider Configuration (EnableTraceEx2)
    // =============================================================

    /**
     * @brief Enables a specific ETW Provider for this session.
     * * @param hController [In] Handle to the controller.
     * @param ProviderId [In] The GUID of the provider to enable.
     * @param Level [In] Verbosity level (e.g., TRACE_LEVEL_INFORMATION).
     * 0 = Log Always.
     * @param MatchAnyKeyword [In] Bitmask of keywords to enable (OR logic).
     * 0 = No keyword filtering (enable all events with level).
     * @param MatchAllKeyword [In] Bitmask of keywords strictly required (AND logic).
     * 0 = No strict requirement.
     */
    _Check_return_
        ETW_API ETW_RESULT ETW_CALL EtwControllerEnableProvider(
            _In_ HETWCONTROLLER hController,
            _In_ REFGUID ProviderId,
            _In_ UCHAR Level,
            _In_ ULONGLONG MatchAnyKeyword,
            _In_ ULONGLONG MatchAllKeyword
        );

    /**
     * @brief Disables a specific ETW Provider for this session.
     * * @param hController [In] Handle to the controller.
     * @param ProviderId [In] The GUID of the provider to disable.
     */
    _Check_return_
        ETW_API ETW_RESULT ETW_CALL EtwControllerDisableProvider(
            _In_ HETWCONTROLLER hController,
            _In_ REFGUID ProviderId
        );

#ifdef __cplusplus
}
#endif

#endif // LIBETW_CONTROLLER_H