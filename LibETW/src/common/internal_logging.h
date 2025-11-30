/*
 * libetw - High Performance ETW Library for Windows
 *
 * File: src/common/internal_logging.h
 * Purpose: Internal logging macros for debugging the library itself.
 * Outputs to the Debug Console (OutputDebugString).
 */

#pragma once

#ifndef LIBETW_INTERNAL_LOGGING_H
#define LIBETW_INTERNAL_LOGGING_H

#include <windows.h>
#include <stdio.h>

 // Defines for log levels
#define LOG_LEVEL_ERROR 1
#define LOG_LEVEL_WARN  2
#define LOG_LEVEL_INFO  3
#define LOG_LEVEL_DEBUG 4

// Default log level (can be overridden by project settings)
#ifndef LIBETW_LOG_LEVEL
#ifdef _DEBUG
#define LIBETW_LOG_LEVEL LOG_LEVEL_DEBUG
#else
#define LIBETW_LOG_LEVEL LOG_LEVEL_ERROR
#endif
#endif

#ifdef __cplusplus
extern "C" {
#endif

    // Internal helper to format and output the string
    static inline void _EtwLogInternal(const char* prefix, const char* format, ...) {
        char buffer[512];
        va_list args;

        // 1. Write Prefix
        int offset = snprintf(buffer, sizeof(buffer), "[LibETW][%s] ", prefix);
        if (offset < 0) offset = 0;

        // 2. Write Message
        if (offset < (int)sizeof(buffer)) {
            va_start(args, format);
            vsnprintf(buffer + offset, sizeof(buffer) - offset, format, args);
            va_end(args);
        }

        // 3. Ensure null termination and newline
        buffer[sizeof(buffer) - 1] = '\0';
        OutputDebugStringA(buffer);
        OutputDebugStringA("\n");
    }

    // =============================================================
    // Logging Macros
    // =============================================================

#if LIBETW_LOG_LEVEL >= LOG_LEVEL_ERROR
#define ETW_LOG_ERROR(fmt, ...) _EtwLogInternal("ERROR", fmt, ##__VA_ARGS__)
#else
#define ETW_LOG_ERROR(fmt, ...) do {} while(0)
#endif

#if LIBETW_LOG_LEVEL >= LOG_LEVEL_WARN
#define ETW_LOG_WARN(fmt, ...)  _EtwLogInternal("WARN", fmt, ##__VA_ARGS__)
#else
#define ETW_LOG_WARN(fmt, ...)  do {} while(0)
#endif

#if LIBETW_LOG_LEVEL >= LOG_LEVEL_INFO
#define ETW_LOG_INFO(fmt, ...)  _EtwLogInternal("INFO", fmt, ##__VA_ARGS__)
#else
#define ETW_LOG_INFO(fmt, ...)  do {} while(0)
#endif

#if LIBETW_LOG_LEVEL >= LOG_LEVEL_DEBUG
#define ETW_LOG_DEBUG(fmt, ...) _EtwLogInternal("DEBUG", fmt, ##__VA_ARGS__)
#else
#define ETW_LOG_DEBUG(fmt, ...) do {} while(0)
#endif

#ifdef __cplusplus
}
#endif

#endif // LIBETW_INTERNAL_LOGGING_H