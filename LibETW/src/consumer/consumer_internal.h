/*
 * libetw - High Performance ETW Library for Windows
 *
 * File: src/consumer/consumer_internal.h
 * Purpose: Private structure definitions shared between consumer implementation files.
 */

#pragma once

#ifndef LIBETW_CONSUMER_INTERNAL_H
#define LIBETW_CONSUMER_INTERNAL_H

 // Corrected Paths
#include "../../include/libetw/consumer.h"
#include "../../include/libetw/types.h"

#ifdef __cplusplus
extern "C" {
#endif

    // The Concrete definition of HETWCONSUMER
    // This is "Private" - the user never sees this struct.
    typedef struct etw_consumer_s {
        // Windows ETW Trace Handle (Returned by OpenTrace)
        TRACEHANDLE TraceHandle;

        // Configuration & Callbacks
        ETW_SESSION_MODE Mode;
        ETW_EVENT_CALLBACK EventCallback;
        ETW_BUFFER_CALLBACK BufferCallback;
        PVOID UserContext;

        // Synchronization
        volatile LONG IsProcessing; // 1 = Running, 0 = Stopped

        // Debugging / Identification
        wchar_t SourceName[256];

    } EtwConsumerState;

    // Internal function to reset the thread-local TDH arena
    // Defined in tdh_ptr_access.c, called by processing_loop.c
    void _EtwTdhResetArena(void);

#ifdef __cplusplus
}
#endif

#endif // LIBETW_CONSUMER_INTERNAL_H