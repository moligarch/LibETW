/*
 * libetw - High Performance ETW Library for Windows
 *
 * File: include/libetw/types.h
 * Purpose: Public type definitions, opaque handles, and DLL export configuration.
 */

#pragma once

#ifndef LIBETW_TYPES_H
#define LIBETW_TYPES_H

 // 1. Critical Windows Include Order
 // ---------------------------------
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>

// <wmistr.h> is required for WNODE_HEADER and other types used by evntrace.h
// Some SDK versions fail to define TRACEHANDLE if this is missing.
#include <wmistr.h> 

#include <evntrace.h>
#include <sal.h>

// 2. Polyfills for missing SDK definitions
// ----------------------------------------
// INVALID_PROCESSTRACE_HANDLE is sometimes missing in older SDKs or C mode.
#ifndef INVALID_PROCESSTRACE_HANDLE
#define INVALID_PROCESSTRACE_HANDLE ((TRACEHANDLE)INVALID_HANDLE_VALUE)
#endif

#ifdef __cplusplus
extern "C" {
#endif

    // =============================================================
    // 3. DLL Export/Import Configuration
    // =============================================================

#if defined(LIBETW_STATIC)
#define ETW_API
#elif defined(LIBETW_EXPORTS)
#define ETW_API __declspec(dllexport)
#else
#define ETW_API __declspec(dllimport)
#endif

#define ETW_CALL __stdcall
    typedef HRESULT ETW_RESULT;

    // =============================================================
    // 4. Custom Error Codes (Facility: 0x04 - Interface)
    // =============================================================
#define ETW_S_OK                        S_OK
#define ETW_E_INVALID_HANDLE            _HRESULT_TYPEDEF_(0x80040200L)
#define ETW_E_SESSION_ALREADY_EXISTS    _HRESULT_TYPEDEF_(0x80040201L)
#define ETW_E_SESSION_NOT_FOUND         _HRESULT_TYPEDEF_(0x80040202L)
#define ETW_E_PROVIDER_NOT_FOUND        _HRESULT_TYPEDEF_(0x80040203L)
#define ETW_E_INSUFFICIENT_BUFFER       _HRESULT_TYPEDEF_(0x80040204L)
#define ETW_E_PROPERTY_NOT_FOUND        _HRESULT_TYPEDEF_(0x80040205L)
#define ETW_E_TYPE_MISMATCH             _HRESULT_TYPEDEF_(0x80040206L)
#define ETW_E_INTERNAL_ERROR            _HRESULT_TYPEDEF_(0x80040207L)

// =============================================================
// 5. Opaque Handle System
// =============================================================

    typedef struct etw_controller_s* HETWCONTROLLER;
    typedef struct etw_consumer_s* HETWCONSUMER;
    typedef struct etw_event_s* HETWEVENT;

#define ETW_INVALID_HANDLE      ((void*)0)
#define ETW_INVALID_CONTROLLER  ((HETWCONTROLLER)0)
#define ETW_INVALID_CONSUMER    ((HETWCONSUMER)0)
#define ETW_INVALID_EVENT       ((HETWEVENT)0)

    // =============================================================
    // 6. Enumerations
    // =============================================================

    typedef enum _ETW_SESSION_MODE {
        ETW_MODE_REALTIME = 0x1,
        ETW_MODE_FILE = 0x2,
        ETW_MODE_HYBRID = 0x3
    } ETW_SESSION_MODE;

    typedef enum _ETW_CLOCK_TYPE {
        ETW_CLOCK_SYSTEM = 1,
        ETW_CLOCK_PERF_COUNTER = 2,
        ETW_CLOCK_CPU_CYCLE = 3
    } ETW_CLOCK_TYPE;

    // =============================================================
    // 7. Configuration Structures
    // =============================================================

    typedef struct _ETW_CONTROLLER_CONFIG {
        _In_z_ LPCWSTR SessionName;
        ETW_SESSION_MODE Mode;
        ETW_CLOCK_TYPE ClockType;

        // Buffer Config
        ULONG BufferSizeKB;
        ULONG MinimumBuffers;
        ULONG MaximumBuffers;
        ULONG FlushTimerSeconds;

        // File Config
        _In_opt_z_ LPCWSTR LogFilePath;
        ULONG MaxFileSizeMB;

    } ETW_CONTROLLER_CONFIG, * PETW_CONTROLLER_CONFIG;

#ifdef __cplusplus
}
#endif

#endif // LIBETW_TYPES_H