/*
 * TestConsumer.c
 * Purpose: Verifies LibETW functionality by monitoring Process Start/Exit events.
 * * REQUIREMENTS:
 * 1. Run as ADMINISTRATOR.
 * 2. Link against ETWStaticLib.lib (or DLL).
 * 3. Define LIBETW_STATIC if linking statically.
 */

#include <windows.h>
#include <stdio.h>
#include <process.h> // for _beginthreadex

 // Adjust these include paths to match your solution structure
#include "../LibETW/include/libetw/types.h"
#include "../LibETW/include/libetw/controller.h"
#include "../LibETW/include/libetw/consumer.h"

// Microsoft-Windows-Kernel-Process GUID
// {22FB2CD6-0E7B-422B-A0C7-2FAD1FD0E716}
static const GUID KernelProcessGuid =
{ 0x22FB2CD6, 0x0E7B, 0x422B, { 0xA0, 0xC7, 0x2F, 0xAD, 0x1F, 0xD0, 0xE7, 0x16 } };

// Global handle for the worker thread
HANDLE g_hWorkerThread = NULL;

// =============================================================
// Event Callback (The Hot Path)
// =============================================================
void ETW_CALL MyEventCallback(HETWEVENT hEvent, PVOID pContext) {
    PEVENT_HEADER pHeader = NULL;
    EtwEventGetHeader(hEvent, &pHeader);

    if (!pHeader) return;

    // Microsoft-Windows-Kernel-Process Event IDs:
    // 1 = Process Start
    // 2 = Process Stop
    if (pHeader->EventDescriptor.Id == 1 || pHeader->EventDescriptor.Id == 2) {

        // 1. Get Property Indexes (These are cached internally by LibETW)
        // Note: For high performance, you would cache these indexes in pContext
        // instead of looking them up every time, but LibETW's lookup is fast enough for this test.
        ULONG idxPid = 0;
        ULONG idxImage = 0;

        // "ProcessID" and "ImageName" are standard properties for this provider
        if (EtwEventGetPropertyIndex(hEvent, L"ProcessID", &idxPid) != ETW_S_OK) return;
        if (EtwEventGetPropertyIndex(hEvent, L"ImageName", &idxImage) != ETW_S_OK) return;

        // 2. Extract Data
        UINT32 pid = 0;
        LPCWSTR imageName = NULL;

        EtwEventReadUInt32(hEvent, idxPid, &pid);
        EtwEventReadString(hEvent, idxImage, &imageName, NULL);

        // 3. Print
        printf("[%s] PID: %lu, Image: %ls\n",
            (pHeader->EventDescriptor.Id == 1) ? "START" : "STOP ",
            pid,
            imageName ? imageName : L"<Unknown>");
    }
}

// =============================================================
// Worker Thread for the Blocking Loop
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

    printf("=== LibETW Test Consumer ===\n");

    // 1. Configure the Session
    ETW_CONTROLLER_CONFIG config = { 0 };
    config.SessionName = L"LibEtwTestSession";
    config.Mode = ETW_MODE_REALTIME;
    config.ClockType = ETW_CLOCK_SYSTEM;
    config.BufferSizeKB = 64;
    config.MinimumBuffers = 2;
    config.MaximumBuffers = 20;

    // 2. Start Controller (Kernel Side)
    printf("Starting Session '%ls'...\n", config.SessionName);
    hr = EtwControllerStart(&config, &hController);

    if (hr == ETW_E_SESSION_ALREADY_EXISTS) {
        printf("Session already exists. Attempting to attach/restart...\n");
        // In a real app, you might OpenTrace directly or Stop/Start.
        // For this test, let's stop it and try again.
        // Note: We need a temporary handle or just call Stop with 0 handle and name via library?
        // Our API requires a handle. Let's fail for now and tell user to run "logman stop LibEtwTestSession -ets"
        printf("Please run: logman stop LibEtwTestSession -ets\n");
        return 1;
    }

    if (FAILED(hr)) {
        printf("Failed to start session. Error: 0x%X (Run as Admin?)\n", hr);
        return 1;
    }

    // 3. Enable Provider (Kernel Process)
    printf("Enabling Microsoft-Windows-Kernel-Process...\n");
    hr = EtwControllerEnableProvider(
        hController,
        &KernelProcessGuid,
        TRACE_LEVEL_INFORMATION,
        0, // Any Keyword
        0  // All Keyword
    );

    if (FAILED(hr)) {
        printf("Failed to enable provider. Error: 0x%X\n", hr);
        goto Cleanup;
    }

    // 4. Open Consumer (User Side)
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

    // 5. Start Processing Thread
    g_hWorkerThread = (HANDLE)_beginthreadex(NULL, 0, ConsumerThread, hConsumer, 0, NULL);

    printf("\nListening for events... Open/Close Notepad to test.\n");
    printf("Press ENTER to stop.\n");
    getchar(); // Wait for user

    // 6. Stop
    printf("Stopping...\n");
    EtwConsumerStop(hConsumer); // Signals the thread to break

    // Wait for thread
    WaitForSingleObject(g_hWorkerThread, 5000);
    CloseHandle(g_hWorkerThread);

    EtwConsumerClose(hConsumer);

    // 7. Stop Kernel Session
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