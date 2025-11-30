/*
 * libetw - High Performance ETW Library for Windows
 *
 * File: src/controller/controller_internal.h
 * Purpose: Private structure definitions for the Controller module.
 */

#pragma once

#ifndef LIBETW_CONTROLLER_INTERNAL_H
#define LIBETW_CONTROLLER_INTERNAL_H

#include "../../include/libetw/controller.h"
#include "../../include/libetw/types.h"

#ifdef __cplusplus
extern "C" {
#endif

    // The Concrete definition of HETWCONTROLLER
    typedef struct etw_controller_s {
        // Windows Trace Session Handle (Returned by StartTrace)
        TRACEHANDLE SessionHandle;

        // We keep a copy of the session name because EnableTrace logic
        // sometimes requires referencing the session by name or handle depending on API version,
        // though TraceHandle is usually sufficient for EnableTraceEx2.
        wchar_t SessionName[256];

        // Status flag to prevent double-stopping
        volatile LONG IsActive;

    } EtwControllerState;

#ifdef __cplusplus
}
#endif

#endif // LIBETW_CONTROLLER_INTERNAL_H