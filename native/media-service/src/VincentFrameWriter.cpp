#include <windows.h>
#include <fcntl.h>
#include <io.h>
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <algorithm>
#include <vector>
#include "FrameProtocol.h"

// VincentFrameWriter.exe  <width> <height> <fps>
// Reads BGR24 rawvideo from stdin, writes frames to shared memory
// consumed by VincentVirtualCameraRuntime.dll (DirectShow filter)

static uint64_t Now100ns()
{
    FILETIME ft; GetSystemTimeAsFileTime(&ft);
    ULARGE_INTEGER v; v.LowPart = ft.dwLowDateTime; v.HighPart = ft.dwHighDateTime;
    return v.QuadPart;
}

static bool ReadExact(uint8_t* buf, size_t n)
{
    size_t off = 0;
    while (off < n) {
        int got = _read(_fileno(stdin), buf+off, (unsigned)std::min<size_t>(n-off, 1<<20));
        if (got <= 0) return false;
        off += (size_t)got;
    }
    return true;
}

int wmain(int argc, wchar_t** argv)
{
    using namespace vincent::camera;

    uint32_t width  = argc > 1 ? (uint32_t)_wtoi(argv[1]) : 1280;
    uint32_t height = argc > 2 ? (uint32_t)_wtoi(argv[2]) : 720;
    uint32_t fps    = argc > 3 ? (uint32_t)_wtoi(argv[3]) : 30;
    uint32_t stride = width * 3;
    uint32_t frameBytes = stride * height;

    if (!width || !height || frameBytes > kMaxFrameBytes) {
        fwprintf(stderr, L"[VincentFrameWriter] invalid size: %ux%u\n", width, height);
        return 2;
    }
    _setmode(_fileno(stdin), _O_BINARY);

    HANDLE mapping = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE,
                                        0, kSharedMemoryBytes, kSharedMemoryName);
    if (!mapping) { fwprintf(stderr, L"[VFW] CreateFileMapping failed: %lu\n", GetLastError()); return 3; }

    HANDLE mutex = CreateMutexW(nullptr, FALSE, kFrameMutexName);
    if (!mutex)   { fwprintf(stderr, L"[VFW] CreateMutex failed: %lu\n", GetLastError()); CloseHandle(mapping); return 4; }

    HANDLE event = CreateEventW(nullptr, FALSE, FALSE, kFrameReadyEventName);

    uint8_t* view = (uint8_t*)MapViewOfFile(mapping, FILE_MAP_WRITE, 0, 0, kSharedMemoryBytes);
    if (!view) {
        fwprintf(stderr, L"[VFW] MapViewOfFile failed: %lu\n", GetLastError());
        if (event) CloseHandle(event); CloseHandle(mutex); CloseHandle(mapping); return 5;
    }

    std::vector<uint8_t> frame(frameBytes);
    uint64_t idx = 0;
    fwprintf(stderr, L"[VFW] started %ux%u %u fps\n", width, height, fps);

    while (ReadExact(frame.data(), frameBytes)) {
        DWORD w = WaitForSingleObject(mutex, 1000);
        if (w != WAIT_OBJECT_0 && w != WAIT_ABANDONED) continue;

        FrameHeader* hdr    = (FrameHeader*)view;
        hdr->magic          = kFrameMagic;
        hdr->version        = kFrameVersion;
        hdr->width          = width;
        hdr->height         = height;
        hdr->stride         = stride;
        hdr->fps            = fps;
        hdr->format         = PF_BGR24;
        hdr->_pad           = 0;
        hdr->frameIndex     = ++idx;
        hdr->timestamp100ns = Now100ns();
        hdr->payloadBytes   = frameBytes;
        hdr->reserved       = 0;
        CopyMemory(view + sizeof(FrameHeader), frame.data(), frameBytes);

        ReleaseMutex(mutex);
        if (event) SetEvent(event);
    }

    fwprintf(stderr, L"[VFW] EOF after %llu frames, holding last frame\n", (unsigned long long)idx);
    // Keep process alive so DLL can still read the last frame
    while (true) Sleep(1000);

    UnmapViewOfFile(view);
    if (event) CloseHandle(event);
    CloseHandle(mutex); CloseHandle(mapping);
    return 0;
}
