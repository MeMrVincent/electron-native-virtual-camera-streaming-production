#pragma once
#include <cstdint>

namespace vincent {
namespace camera {

static const wchar_t kSharedMemoryName[]    = L"Local\\VincentVirtualCameraFrame_v1";
static const wchar_t kFrameReadyEventName[] = L"Local\\VincentVirtualCameraFrameReady_v1";
static const wchar_t kFrameMutexName[]      = L"Local\\VincentVirtualCameraFrameMutex_v1";

static const uint32_t kFrameMagic    = 0x564E5643u; // VNVC
static const uint32_t kFrameVersion  = 1u;

enum PixelFormat { PF_Unknown=0, PF_RGB24=1, PF_BGRA=2, PF_YUY2=3, PF_NV12=4, PF_BGR24=5 };

struct FrameHeader {
    uint32_t    magic;
    uint32_t    version;
    uint32_t    width;
    uint32_t    height;
    uint32_t    stride;
    uint32_t    fps;
    uint32_t    format;
    uint32_t    _pad;
    uint64_t    frameIndex;
    uint64_t    timestamp100ns;
    uint32_t    payloadBytes;
    uint32_t    reserved;
};

static const uint32_t kMaxFrameBytes     = 3840u * 2160u * 4u;
static const uint32_t kSharedMemoryBytes = sizeof(FrameHeader) + kMaxFrameBytes;

} // namespace camera
} // namespace vincent
