/*
 * TestConsumerDll.c
 * Purpose: Verifies LibETW functionality using the DLL build.
 *
 * REQUIREMENTS:
 * 1. Run as ADMINISTRATOR.
 * 2. Link against ETWDynamicLinkLib (The DLL project).
 * 3. DO NOT define LIBETW_STATIC (this enables dllimport).
 * 4. Ensure ETWDynamicLinkLib.dll is in the same folder as this exe.
 */

#include <windows.h>
#include <stdio.h>
#include <process.h>

 // Adjust these include paths to match your solution structure
#include "../../LibETW/include/libetw/types.h"
#include "../../LibETW/include/libetw/controller.h"
#include "../../LibETW/include/libetw/consumer.h"

// Microsoft-Windows-Kernel-Process GUID
static const GUID KernelProcessGuid =
{ 0x22FB2CD6, 0x0E7B, 0x422B, { 0xA0, 0xC7, 0x2F, 0xAD, 0x1F, 0xD0, 0xE7, 0x16 } };

// Global handle for the worker thread
HANDLE g_hWorkerThread = NULL;

// =============================================================
// Event Callback
// =============================================================
void ETW_CALL MyEventCallback(HETWEVENT hEvent, PVOID pContext) {
    PEVENT_HEADER pHeader = NULL;

    // Note: This function is now imported from the DLL
    EtwEventGetHeader(hEvent, &pHeader);

    if (!pHeader) return;

    // Filter for Process Start (1) or Stop (2)
    if (pHeader->EventDescriptor.Id == 1 || pHeader->EventDescriptor.Id == 2) {

        ULONG idxPid = 0;
        ULONG idxImage = 0;

        // Retrieve cached property indexes
        if (EtwEventGetPropertyIndex(hEvent, L"ProcessID", &idxPid) != ETW_S_OK) return;
        if (EtwEventGetPropertyIndex(hEvent, L"ImageName", &idxImage) != ETW_S_OK) return;

        UINT32 pid = 0;
        LPCWSTR imageName = NULL;

        // Extract data
        EtwEventReadUInt32(hEvent, idxPid, &pid);
        EtwEventReadString(hEvent, idxImage, &imageName, NULL);

        printf("[%s] PID: %lu, Image: %ls\n",
            (pHeader->EventDescriptor.Id == 1) ? "START" : "STOP ",
            pid,
            imageName ? imageName : L"<Unknown>");
    }
}

// =============================================================
// Worker Thread
// =============================================================
unsigned __stdcall ConsumerThread(void* arg) {
    HETWCONSUMER hConsumer = (HETWCONSUMER)arg;

    printf("[Thread] Entering processing loop...\n");
    ETW_RESULT hr = EtwConsumerProcess(hConsumer);
    printf("[Thread] Exiting processing loop. Result: 0x%X\n", hr);

    return 0;
}

// =============================================================
// Main
// =============================================================
int main() {
    ETW_RESULT hr;
    HETWCONTROLLER hController = ETW_INVALID_CONTROLLER;
    HETWCONSUMER hConsumer = ETW_INVALID_CONSUMER;

    printf("=== LibETW DLL Consumer Test ===\n");

    ETW_CONTROLLER_CONFIG config = { 0 };
    config.SessionName = L"LibEtwDllTestSession";
    config.Mode = ETW_MODE_REALTIME;
    config.ClockType = ETW_CLOCK_SYSTEM;
    config.BufferSizeKB = 64;
    config.MinimumBuffers = 2;
    config.MaximumBuffers = 20;

    printf("Starting Session '%ls'...\n", config.SessionName);
    hr = EtwControllerStart(&config, &hController);

    if (hr == ETW_E_SESSION_ALREADY_EXISTS) {
        printf("Session already exists. Please run: logman stop LibEtwDllTestSession -ets\n");
        return 1;
    }

    if (FAILED(hr)) {
        printf("Failed to start session. Error: 0x%X (Run as Admin?)\n", hr);
        return 1;
    }

    printf("Enabling Microsoft-Windows-Kernel-Process...\n");
    hr = EtwControllerEnableProvider(
        hController,
        &KernelProcessGuid,
        TRACE_LEVEL_INFORMATION,
        0, 0
    );

    if (FAILED(hr)) {
        printf("Failed to enable provider. Error: 0x%X\n", hr);
        goto Cleanup;
    }

    printf("Opening Consumer...\n");
    hr = EtwConsumerOpen(
        config.SessionName,
        ETW_MODE_REALTIME,
        MyEventCallback,
        NULL,
        NULL,
        &hConsumer
    );

    if (FAILED(hr)) {
        printf("Failed to open consumer. Error: 0x%X\n", hr);
        goto Cleanup;
    }

    g_hWorkerThread = (HANDLE)_beginthreadex(NULL, 0, ConsumerThread, hConsumer, 0, NULL);

    printf("\nListening for events via DLL... Press ENTER to stop.\n");
    getchar();

    printf("Stopping...\n");
    EtwConsumerStop(hConsumer);

    WaitForSingleObject(g_hWorkerThread, 5000);
    CloseHandle(g_hWorkerThread);

    EtwConsumerClose(hConsumer);
    EtwControllerStop(hController);
    EtwControllerClose(hController);

    printf("Done.\n");
    return 0;

Cleanup:
    if (hController) {
        EtwControllerStop(hController);
        EtwControllerClose(hController);
    }
    return 1;
}