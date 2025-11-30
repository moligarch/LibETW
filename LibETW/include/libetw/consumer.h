/*
 * libetw - High Performance ETW Library for Windows
 *
 * File: include/libetw/consumer.h
 * Purpose: Consumer API for opening traces, processing events, and high-performance data extraction.
 */

#pragma once

#ifndef LIBETW_CONSUMER_H
#define LIBETW_CONSUMER_H

#include "types.h"
#include <evntcons.h>
#include <sal.h>
#include <Windows.h>

#ifdef __cplusplus
extern "C" {
#endif

    // =============================================================
    // 1. Callback Function Signatures
    // =============================================================

    /**
     * @brief Primary callback invoked for every event.
     * * @param hEvent [In] Transient handle to the event view.
     * WARNING: This handle is ONLY valid for the duration of this callback.
     * Do not store it. Copy any data you need immediately.
     * @param pUserContext [In] The context pointer passed to EtwConsumerOpen.
     */
    typedef void (ETW_CALL* ETW_EVENT_CALLBACK)(
        _In_ HETWEVENT hEvent,
        _In_opt_ PVOID pUserContext
        );

    /**
     * @brief Statistics callback invoked periodically by the ETW pump.
     * * @param EventsLost [In] Total events dropped by the kernel/session.
     * @param BuffersRead [In] Total buffers processed so far.
     * @param pUserContext [In] The context pointer passed to EtwConsumerOpen.
     * @return TRUE to continue processing, FALSE to stop the consumer.
     */
    typedef BOOL(ETW_CALL* ETW_BUFFER_CALLBACK)(
        _In_ ULONG EventsLost,
        _In_ ULONG BuffersRead,
        _In_opt_ PVOID pUserContext
        );

    // =============================================================
    // 2. Consumer Management API
    // =============================================================

    /**
     * @brief Opens a handle to an ETW Trace Consumer.
     * This prepares the consumer but does not start the processing loop.
     * * @param SourceName [In] If Mode is REALTIME, the name of the ETW Session (e.g., "MyKernelSession").
     * If Mode is FILE, the path to the .etl file.
     * @param Mode [In] REALTIME or FILE.
     * @param EventCallback [In] Function to call for every event.
     * @param BufferCallback [In, Opt] Function to call for statistics.
     * @param pUserContext [In, Opt] Context to pass to callbacks.
     * @param phConsumer [Out] Receives the opaque consumer handle.
     */
    _Check_return_
        ETW_API ETW_RESULT ETW_CALL EtwConsumerOpen(
            _In_z_ LPCWSTR SourceName,
            _In_ ETW_SESSION_MODE Mode,
            _In_ ETW_EVENT_CALLBACK EventCallback,
            _In_opt_ ETW_BUFFER_CALLBACK BufferCallback,
            _In_opt_ PVOID pUserContext,
            _Out_ HETWCONSUMER* phConsumer
        );

    /**
     * @brief Enters the blocking ProcessTrace loop.
     * This function will NOT return until EtwConsumerStop is called,
     * the trace file ends (FILE mode), or an error occurs.
     * * Recommendation: Call this from a dedicated worker thread.
     * * @param hConsumer [In] Handle to the consumer.
     */
    _Check_return_
        ETW_API ETW_RESULT ETW_CALL EtwConsumerProcess(
            _In_ HETWCONSUMER hConsumer
        );

    /**
     * @brief Signals the processing loop to exit.
     * This is thread-safe and can be called from a different thread
     * or from within the BufferCallback.
     * * @param hConsumer [In] Handle to the consumer.
     */
    ETW_API ETW_RESULT ETW_CALL EtwConsumerStop(
        _In_ HETWCONSUMER hConsumer
    );

    /**
     * @brief Closes the consumer handle and frees resources.
     * * @param hConsumer [In] Handle to close.
     */
    ETW_API void ETW_CALL EtwConsumerClose(
        _In_ HETWCONSUMER hConsumer
    );

    // =============================================================
    // 3. High-Performance Data Access (Zero-Copy / Binder Pattern)
    // =============================================================

    /**
     * @brief Retrieves standard header information with zero overhead.
     * Does not require TDH parsing.
     * * @param hEvent [In] Transient event handle.
     * @param pHeader [Out] Receives the standard Windows EVENT_HEADER structure.
     */
    ETW_API void ETW_CALL EtwEventGetHeader(
        _In_ HETWEVENT hEvent,
        _Out_ PEVENT_HEADER* ppHeader
    );

    /**
     * @brief Resolves a Property Name to a Property Index (The "Binder").
     * Uses internal caching to minimize TDH calls.
     * Call this once (e.g., using static variables) and reuse the Index.
     * * @param hEvent [In] Transient event handle.
     * @param PropertyName [In] Name of the property (e.g., "ProcessId").
     * @param pPropertyIndex [Out] Receives the index for fast access.
     * * @return ETW_S_OK or ETW_E_PROPERTY_NOT_FOUND.
     */
    _Check_return_
        ETW_API ETW_RESULT ETW_CALL EtwEventGetPropertyIndex(
            _In_ HETWEVENT hEvent,
            _In_z_ LPCWSTR PropertyName,
            _Out_ ULONG* pPropertyIndex
        );

    /**
     * @brief Gets a pointer to the raw data inside the event buffer.
     * ZERO COPY. Valid only until the callback returns.
     * * @param hEvent [In] Transient event handle.
     * @param PropertyIndex [In] Index retrieved via EtwEventGetPropertyIndex.
     * @param ppData [Out] Receives pointer to the raw data.
     * @param pDataSize [Out] Receives size of the data in bytes.
     */
    _Check_return_
        ETW_API ETW_RESULT ETW_CALL EtwEventReadPointer(
            _In_ HETWEVENT hEvent,
            _In_ ULONG PropertyIndex,
            _Out_ PVOID* ppData,
            _Out_ ULONG* pDataSize
        );

    /**
     * @brief Helper: Reads a UInt32 property safely.
     * Handles byte-width conversions (e.g., reading 4 bytes).
     */
    _Check_return_
        ETW_API ETW_RESULT ETW_CALL EtwEventReadUInt32(
            _In_ HETWEVENT hEvent,
            _In_ ULONG PropertyIndex,
            _Out_ UINT32* pValue
        );

    /**
     * @brief Helper: Reads a UInt64 property safely.
     */
    _Check_return_
        ETW_API ETW_RESULT ETW_CALL EtwEventReadUInt64(
            _In_ HETWEVENT hEvent,
            _In_ ULONG PropertyIndex,
            _Out_ UINT64* pValue
        );

    /**
     * @brief Helper: Reads a String (Unicode) property.
     * Returns a pointer into the buffer (Zero Copy), not a new allocation.
     * Note: ETW strings are usually null-terminated, but not guaranteed.
     */
    _Check_return_
        ETW_API ETW_RESULT ETW_CALL EtwEventReadString(
            _In_ HETWEVENT hEvent,
            _In_ ULONG PropertyIndex,
            _Out_ LPCWSTR* ppString,
            _Out_opt_ ULONG* pLengthBytes
        );

#ifdef __cplusplus
}
#endif

#endif // LIBETW_CONSUMER_H