#include <windows.h>
#include <dshow.h>
#include <ks.h>
#include <ksproxy.h>
#include <strsafe.h>
#include <atomic>
#include <cstdint>
#include <algorithm>
#include "FrameProtocol.h"

// {5E16A100-8C16-4D5E-A164-9B715316A37D}
static const CLSID CLSID_VincentVirtualCamera = {
    0x1201ab27, 0x545b, 0x4654,
    { 0xb1, 0xc2, 0x68, 0x42, 0xeb, 0x84, 0x88, 0xb2 }
};

static const wchar_t* kFilterName = L"vincent-native-virtual-camera-v1";
static HMODULE g_module = nullptr;
static std::atomic<long> g_lockCount(0);
static std::atomic<long> g_objectCount(0);

static void FreeMediaType(AM_MEDIA_TYPE& mt)
{
    if (mt.cbFormat) { CoTaskMemFree(mt.pbFormat); mt.cbFormat = 0; mt.pbFormat = nullptr; }
    if (mt.pUnk)     { mt.pUnk->Release(); mt.pUnk = nullptr; }
}

static void DeleteMediaType(AM_MEDIA_TYPE* mt)
{
    if (!mt) return;
    FreeMediaType(*mt);
    CoTaskMemFree(mt);
}

static HRESULT CopyMediaType(AM_MEDIA_TYPE* dst, const AM_MEDIA_TYPE* src)
{
    if (!dst || !src) return E_POINTER;
    *dst = *src;
    dst->pUnk = nullptr; dst->pbFormat = nullptr;
    if (src->cbFormat && src->pbFormat) {
        dst->pbFormat = (BYTE*)CoTaskMemAlloc(src->cbFormat);
        if (!dst->pbFormat) return E_OUTOFMEMORY;
        CopyMemory(dst->pbFormat, src->pbFormat, src->cbFormat);
    }
    if (src->pUnk) { dst->pUnk = src->pUnk; dst->pUnk->AddRef(); }
    return S_OK;
}

static AM_MEDIA_TYPE* CreateVideoType(long w, long h, REFERENCE_TIME ft)
{
    AM_MEDIA_TYPE* mt = (AM_MEDIA_TYPE*)CoTaskMemAlloc(sizeof(AM_MEDIA_TYPE));
    if (!mt) return nullptr;
    ZeroMemory(mt, sizeof(*mt));
    VIDEOINFOHEADER* vih = (VIDEOINFOHEADER*)CoTaskMemAlloc(sizeof(VIDEOINFOHEADER));
    if (!vih) { CoTaskMemFree(mt); return nullptr; }
    ZeroMemory(vih, sizeof(*vih));
    vih->bmiHeader.biSize        = sizeof(BITMAPINFOHEADER);
    vih->bmiHeader.biWidth       = w;
    vih->bmiHeader.biHeight      = -h;
    vih->bmiHeader.biPlanes      = 1;
    vih->bmiHeader.biBitCount    = 24;
    vih->bmiHeader.biCompression = BI_RGB;
    vih->bmiHeader.biSizeImage   = w * h * 3;
    vih->AvgTimePerFrame = ft;
    SetRect(&vih->rcSource, 0, 0, w, h);
    SetRect(&vih->rcTarget, 0, 0, w, h);
    mt->majortype          = MEDIATYPE_Video;
    mt->subtype            = MEDIASUBTYPE_RGB24;
    mt->formattype         = FORMAT_VideoInfo;
    mt->bFixedSizeSamples  = TRUE;
    mt->lSampleSize        = w * h * 3;
    mt->cbFormat           = sizeof(VIDEOINFOHEADER);
    mt->pbFormat           = (BYTE*)vih;
    return mt;
}

static uint64_t CurrentTime100ns()
{
    FILETIME ft; GetSystemTimeAsFileTime(&ft);
    ULARGE_INTEGER v; v.LowPart = ft.dwLowDateTime; v.HighPart = ft.dwHighDateTime;
    return v.QuadPart;
}

class UnknownBase {
public:
    UnknownBase()  { ++g_objectCount; }
    virtual ~UnknownBase() { --g_objectCount; }
};

class VirtualCameraFilter;

// ---------------------------------------------------------------------------
// EnumMediaTypes
// ---------------------------------------------------------------------------
class EnumMediaTypes : public IEnumMediaTypes, public UnknownBase {
public:
    EnumMediaTypes(long w, long h, REFERENCE_TIME ft)
        : refs_(1), w_(w), h_(h), ft_(ft), idx_(0) {}

    STDMETHODIMP QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER; *ppv = nullptr;
        if (riid == IID_IUnknown || riid == IID_IEnumMediaTypes)
            { *ppv = (IEnumMediaTypes*)this; AddRef(); return S_OK; }
        return E_NOINTERFACE;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&refs_); }
    STDMETHODIMP_(ULONG) Release() override {
        ULONG v = InterlockedDecrement(&refs_); if (!v) delete this; return v;
    }
    STDMETHODIMP Next(ULONG n, AM_MEDIA_TYPE** t, ULONG* f) override {
        if (!t) return E_POINTER;
        ULONG made = 0;
        while (made < n && idx_ == 0) { t[made] = CreateVideoType(w_, h_, ft_); if (!t[made]) return E_OUTOFMEMORY; ++made; ++idx_; }
        if (f) *f = made;
        return made == n ? S_OK : S_FALSE;
    }
    STDMETHODIMP Skip(ULONG n) override { idx_ += n; return idx_ <= 1 ? S_OK : S_FALSE; }
    STDMETHODIMP Reset() override { idx_ = 0; return S_OK; }
    STDMETHODIMP Clone(IEnumMediaTypes** pp) override {
        if (!pp) return E_POINTER;
        EnumMediaTypes* c = new (std::nothrow) EnumMediaTypes(w_, h_, ft_);
        if (!c) return E_OUTOFMEMORY; c->idx_ = idx_; *pp = c; return S_OK;
    }
private:
    volatile long refs_; ULONG idx_; long w_, h_; REFERENCE_TIME ft_;
};

// ---------------------------------------------------------------------------
// OutputPin
// ---------------------------------------------------------------------------
class OutputPin : public IPin, public IAMStreamConfig, public IKsPropertySet, public UnknownBase {
public:
    explicit OutputPin(VirtualCameraFilter* f);
    ~OutputPin() override;

    STDMETHODIMP QueryInterface(REFIID, void**) override;
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&refs_); }
    STDMETHODIMP_(ULONG) Release() override {
        ULONG v = InterlockedDecrement(&refs_); if (!v) delete this; return v;
    }

    STDMETHODIMP Connect(IPin*, const AM_MEDIA_TYPE*) override;
    STDMETHODIMP ReceiveConnection(IPin*, const AM_MEDIA_TYPE*) override;
    STDMETHODIMP Disconnect() override;
    STDMETHODIMP ConnectedTo(IPin**) override;
    STDMETHODIMP ConnectionMediaType(AM_MEDIA_TYPE*) override;
    STDMETHODIMP QueryPinInfo(PIN_INFO*) override;
    STDMETHODIMP QueryDirection(PIN_DIRECTION*) override;
    STDMETHODIMP QueryId(LPWSTR*) override;
    STDMETHODIMP QueryAccept(const AM_MEDIA_TYPE*) override;
    STDMETHODIMP EnumMediaTypes(IEnumMediaTypes**) override;
    STDMETHODIMP QueryInternalConnections(IPin**, ULONG*) override { return E_NOTIMPL; }
    STDMETHODIMP EndOfStream() override { return S_OK; }
    STDMETHODIMP BeginFlush()  override { return S_OK; }
    STDMETHODIMP EndFlush()    override { return S_OK; }
    STDMETHODIMP NewSegment(REFERENCE_TIME, REFERENCE_TIME, double) override { return S_OK; }

    STDMETHODIMP SetFormat(AM_MEDIA_TYPE*) override;
    STDMETHODIMP GetFormat(AM_MEDIA_TYPE**) override;
    STDMETHODIMP GetNumberOfCapabilities(int*, int*) override;
    STDMETHODIMP GetStreamCaps(int, AM_MEDIA_TYPE**, BYTE*) override;

    STDMETHODIMP Set(REFGUID, DWORD, LPVOID, DWORD, LPVOID, DWORD) override { return E_NOTIMPL; }
    STDMETHODIMP Get(REFGUID, DWORD, LPVOID, DWORD, LPVOID, DWORD, DWORD*) override;
    STDMETHODIMP QuerySupported(REFGUID, DWORD, DWORD*) override;

    HRESULT Start();
    HRESULT Stop();
    bool IsConnected() const { return connectedPin_ && memInput_; }

private:
    static DWORD WINAPI ThreadProc(void* p);
    void ThreadLoop();
    HRESULT EnsureAllocator();
    HRESULT AcceptType(const AM_MEDIA_TYPE*) const;
    void    FillFrame(IMediaSample*, uint64_t);
    bool    FillSharedFrame(BYTE*, long);
    bool    CopyScaled(BYTE* dst, long dw, long dh, const BYTE* src, long sw, long sh, long ss, bool rgbSwap);

    volatile long        refs_;
    VirtualCameraFilter* filter_;
    CRITICAL_SECTION     lock_;
    IPin*                connectedPin_ = nullptr;
    IMemInputPin*        memInput_     = nullptr;
    IMemAllocator*       allocator_    = nullptr;
    HANDLE               thread_       = nullptr;
    HANDLE               stopEvent_    = nullptr;
    bool                 running_      = false;
    long                 width_        = 1280;
    long                 height_       = 720;
    REFERENCE_TIME       frameTime_    = 333333;
    HANDLE               frameMapping_ = nullptr;
    HANDLE               frameMutex_   = nullptr;
    BYTE*                frameView_    = nullptr;
    uint64_t             lastFrame_    = 0;
    long                 sameFrameCount_ = 0;
};

// ---------------------------------------------------------------------------
// EnumPins
// ---------------------------------------------------------------------------
class EnumPins : public IEnumPins, public UnknownBase {
public:
    explicit EnumPins(OutputPin* p) : refs_(1), pin_(p), idx_(0) { if (pin_) pin_->AddRef(); }
    ~EnumPins() override { if (pin_) pin_->Release(); }
    STDMETHODIMP QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER; *ppv = nullptr;
        if (riid == IID_IUnknown || riid == IID_IEnumPins)
            { *ppv = (IEnumPins*)this; AddRef(); return S_OK; }
        return E_NOINTERFACE;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&refs_); }
    STDMETHODIMP_(ULONG) Release() override { ULONG v=InterlockedDecrement(&refs_); if(!v) delete this; return v; }
    STDMETHODIMP Next(ULONG n, IPin** pp, ULONG* f) override {
        if (!pp) return E_POINTER;
        ULONG made = 0;
        if (n && idx_ == 0 && pin_) { pin_->AddRef(); pp[0] = pin_; made = 1; idx_ = 1; }
        if (f) *f = made;
        return made == n ? S_OK : S_FALSE;
    }
    STDMETHODIMP Skip(ULONG n) override { idx_ += n; return idx_ <= 1 ? S_OK : S_FALSE; }
    STDMETHODIMP Reset() override { idx_ = 0; return S_OK; }
    STDMETHODIMP Clone(IEnumPins** pp) override {
        if (!pp) return E_POINTER;
        EnumPins* c = new (std::nothrow) EnumPins(pin_);
        if (!c) return E_OUTOFMEMORY; c->idx_ = idx_; *pp = c; return S_OK;
    }
private:
    volatile long refs_; ULONG idx_; OutputPin* pin_;
};

// ---------------------------------------------------------------------------
// VirtualCameraFilter
// ---------------------------------------------------------------------------
class VirtualCameraFilter : public IBaseFilter, public UnknownBase {
public:
    VirtualCameraFilter() : refs_(1), state_(State_Stopped), graph_(nullptr), clock_(nullptr), startTime_(0) {
        InitializeCriticalSection(&lock_);
        pin_ = new (std::nothrow) OutputPin(this);
    }
    ~VirtualCameraFilter() override {
        Stop();
        if (pin_)   pin_->Release();
        if (graph_) graph_->Release();
        if (clock_) clock_->Release();
        DeleteCriticalSection(&lock_);
    }

    STDMETHODIMP QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER; *ppv = nullptr;
        if (riid==IID_IUnknown || riid==IID_IPersist || riid==IID_IMediaFilter || riid==IID_IBaseFilter)
            { *ppv = (IBaseFilter*)this; AddRef(); return S_OK; }
        return E_NOINTERFACE;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&refs_); }
    STDMETHODIMP_(ULONG) Release() override { ULONG v=InterlockedDecrement(&refs_); if(!v) delete this; return v; }

    STDMETHODIMP GetClassID(CLSID* c) override { if(!c) return E_POINTER; *c = CLSID_VincentVirtualCamera; return S_OK; }
    STDMETHODIMP Stop() override {
        EnterCriticalSection(&lock_); state_ = State_Stopped; LeaveCriticalSection(&lock_);
        return pin_ ? pin_->Stop() : S_OK;
    }
    STDMETHODIMP Pause() override {
        EnterCriticalSection(&lock_); state_ = State_Paused; LeaveCriticalSection(&lock_); return S_OK;
    }
    STDMETHODIMP Run(REFERENCE_TIME t) override {
        startTime_ = t;
        EnterCriticalSection(&lock_); state_ = State_Running; LeaveCriticalSection(&lock_);
        return pin_ ? pin_->Start() : S_OK;
    }
    STDMETHODIMP GetState(DWORD, FILTER_STATE* s) override { if(!s) return E_POINTER; *s = state_; return S_OK; }
    STDMETHODIMP SetSyncSource(IReferenceClock* c) override {
        EnterCriticalSection(&lock_);
        if (clock_) clock_->Release(); clock_ = c; if (clock_) clock_->AddRef();
        LeaveCriticalSection(&lock_); return S_OK;
    }
    STDMETHODIMP GetSyncSource(IReferenceClock** c) override {
        if (!c) return E_POINTER;
        EnterCriticalSection(&lock_); *c = clock_; if (*c) (*c)->AddRef(); LeaveCriticalSection(&lock_); return S_OK;
    }
    STDMETHODIMP EnumPins(IEnumPins** pp) override {
        if (!pp) return E_POINTER;
        *pp = new (std::nothrow) ::EnumPins(pin_); return *pp ? S_OK : E_OUTOFMEMORY;
    }
    STDMETHODIMP FindPin(LPCWSTR id, IPin** p) override {
        if (!p) return E_POINTER; *p = nullptr;
        if (id && wcscmp(id, L"Output") != 0) return VFW_E_NOT_FOUND;
        pin_->AddRef(); *p = pin_; return S_OK;
    }
    STDMETHODIMP QueryFilterInfo(FILTER_INFO* fi) override {
        if (!fi) return E_POINTER;
        StringCchCopyW(fi->achName, ARRAYSIZE(fi->achName), kFilterName);
        fi->pGraph = graph_; if (fi->pGraph) fi->pGraph->AddRef(); return S_OK;
    }
    STDMETHODIMP JoinFilterGraph(IFilterGraph* g, LPCWSTR) override {
        EnterCriticalSection(&lock_);
        if (graph_) graph_->Release(); graph_ = g; if (graph_) graph_->AddRef();
        LeaveCriticalSection(&lock_); return S_OK;
    }
    STDMETHODIMP QueryVendorInfo(LPWSTR* v) override {
        if (!v) return E_POINTER;
        const wchar_t vendor[] = L"Vincent";
        *v = (LPWSTR)CoTaskMemAlloc(sizeof(vendor));
        if (!*v) return E_OUTOFMEMORY;
        StringCchCopyW(*v, sizeof(vendor)/sizeof(wchar_t), vendor); return S_OK;
    }

private:
    volatile long    refs_;
    CRITICAL_SECTION lock_;
    FILTER_STATE     state_;
    IFilterGraph*    graph_;
    IReferenceClock* clock_;
    REFERENCE_TIME   startTime_;
    OutputPin*       pin_;
};

// ---------------------------------------------------------------------------
// OutputPin implementation
// ---------------------------------------------------------------------------
OutputPin::OutputPin(VirtualCameraFilter* f)
    : refs_(1), filter_(f)
{
    InitializeCriticalSection(&lock_);
    stopEvent_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
}

OutputPin::~OutputPin()
{
    Disconnect();
    if (frameView_)    UnmapViewOfFile(frameView_);
    if (frameMapping_) CloseHandle(frameMapping_);
    if (frameMutex_)   CloseHandle(frameMutex_);
    if (stopEvent_)    CloseHandle(stopEvent_);
    DeleteCriticalSection(&lock_);
}

STDMETHODIMP OutputPin::QueryInterface(REFIID riid, void** ppv)
{
    if (!ppv) return E_POINTER; *ppv = nullptr;
    if (riid==IID_IUnknown || riid==IID_IPin)          *ppv = (IPin*)this;
    else if (riid==IID_IAMStreamConfig)                 *ppv = (IAMStreamConfig*)this;
    else if (riid==IID_IKsPropertySet)                  *ppv = (IKsPropertySet*)this;
    else return E_NOINTERFACE;
    AddRef(); return S_OK;
}

HRESULT OutputPin::AcceptType(const AM_MEDIA_TYPE* mt) const
{
    if (!mt) return S_OK;
    if (mt->majortype != MEDIATYPE_Video)    return VFW_E_TYPE_NOT_ACCEPTED;
    if (mt->subtype   != MEDIASUBTYPE_RGB24) return VFW_E_TYPE_NOT_ACCEPTED;
    if (mt->formattype!= FORMAT_VideoInfo)   return VFW_E_TYPE_NOT_ACCEPTED;
    return S_OK;
}

STDMETHODIMP OutputPin::Connect(IPin* pin, const AM_MEDIA_TYPE* mt)
{
    if (!pin) return E_POINTER;
    EnterCriticalSection(&lock_); bool already = connectedPin_ != nullptr; LeaveCriticalSection(&lock_);
    if (already) return VFW_E_ALREADY_CONNECTED;
    PIN_DIRECTION dir; if (FAILED(pin->QueryDirection(&dir)) || dir!=PINDIR_INPUT) return VFW_E_INVALID_DIRECTION;
    AM_MEDIA_TYPE* chosen = mt ? nullptr : CreateVideoType(width_, height_, frameTime_);
    if (mt) {
        if (FAILED(AcceptType(mt))) return VFW_E_TYPE_NOT_ACCEPTED;
        chosen = (AM_MEDIA_TYPE*)CoTaskMemAlloc(sizeof(AM_MEDIA_TYPE));
        if (!chosen) return E_OUTOFMEMORY;
        ZeroMemory(chosen, sizeof(*chosen));
        HRESULT hr2 = CopyMediaType(chosen, mt); if (FAILED(hr2)) { DeleteMediaType(chosen); return hr2; }
    }
    if (!chosen) return E_OUTOFMEMORY;
    HRESULT hr = pin->ReceiveConnection(this, chosen);
    if (SUCCEEDED(hr)) {
        EnterCriticalSection(&lock_);
        connectedPin_ = pin; connectedPin_->AddRef();
        connectedPin_->QueryInterface(IID_IMemInputPin, (void**)&memInput_);
        LeaveCriticalSection(&lock_);
        hr = EnsureAllocator();
    }
    DeleteMediaType(chosen); return hr;
}

STDMETHODIMP OutputPin::ReceiveConnection(IPin* c, const AM_MEDIA_TYPE* mt)
{
    if (!c) return E_POINTER;
    HRESULT hr = AcceptType(mt); if (FAILED(hr)) return hr;
    EnterCriticalSection(&lock_);
    if (connectedPin_) { LeaveCriticalSection(&lock_); return VFW_E_ALREADY_CONNECTED; }
    connectedPin_ = c; connectedPin_->AddRef();
    connectedPin_->QueryInterface(IID_IMemInputPin, (void**)&memInput_);
    LeaveCriticalSection(&lock_);
    return EnsureAllocator();
}

STDMETHODIMP OutputPin::Disconnect()
{
    Stop();
    EnterCriticalSection(&lock_);
    if (allocator_)    { allocator_->Decommit(); allocator_->Release(); allocator_ = nullptr; }
    if (memInput_)     { memInput_->Release();    memInput_    = nullptr; }
    if (connectedPin_) { connectedPin_->Release(); connectedPin_ = nullptr; }
    LeaveCriticalSection(&lock_); return S_OK;
}

STDMETHODIMP OutputPin::ConnectedTo(IPin** p)
{
    if (!p) return E_POINTER;
    EnterCriticalSection(&lock_); *p = connectedPin_; if (*p) (*p)->AddRef(); LeaveCriticalSection(&lock_);
    return *p ? S_OK : VFW_E_NOT_CONNECTED;
}

STDMETHODIMP OutputPin::ConnectionMediaType(AM_MEDIA_TYPE* mt)
{
    if (!mt) return E_POINTER;
    AM_MEDIA_TYPE* cur = CreateVideoType(width_, height_, frameTime_); if (!cur) return E_OUTOFMEMORY;
    HRESULT hr = CopyMediaType(mt, cur); DeleteMediaType(cur); return hr;
}

STDMETHODIMP OutputPin::QueryPinInfo(PIN_INFO* pi)
{
    if (!pi) return E_POINTER; ZeroMemory(pi, sizeof(*pi));
    pi->dir = PINDIR_OUTPUT; pi->pFilter = (IBaseFilter*)filter_; if (pi->pFilter) pi->pFilter->AddRef();
    StringCchCopyW(pi->achName, ARRAYSIZE(pi->achName), L"Output"); return S_OK;
}

STDMETHODIMP OutputPin::QueryDirection(PIN_DIRECTION* d) { if(!d) return E_POINTER; *d = PINDIR_OUTPUT; return S_OK; }

STDMETHODIMP OutputPin::QueryId(LPWSTR* id)
{
    if (!id) return E_POINTER;
    *id = (LPWSTR)CoTaskMemAlloc(7*sizeof(wchar_t)); if (!*id) return E_OUTOFMEMORY;
    StringCchCopyW(*id, 7, L"Output"); return S_OK;
}

STDMETHODIMP OutputPin::QueryAccept(const AM_MEDIA_TYPE* mt) { return AcceptType(mt); }

STDMETHODIMP OutputPin::EnumMediaTypes(IEnumMediaTypes** pp)
{
    if (!pp) return E_POINTER;
    *pp = new (std::nothrow) ::EnumMediaTypes(width_, height_, frameTime_); return *pp ? S_OK : E_OUTOFMEMORY;
}

STDMETHODIMP OutputPin::SetFormat(AM_MEDIA_TYPE* mt)
{
    HRESULT hr = AcceptType(mt); if (FAILED(hr)) return hr;
    if (mt && mt->pbFormat && mt->cbFormat >= sizeof(VIDEOINFOHEADER)) {
        VIDEOINFOHEADER* v = (VIDEOINFOHEADER*)mt->pbFormat;
        if (v->bmiHeader.biWidth > 0)        width_  = v->bmiHeader.biWidth;
        if (labs(v->bmiHeader.biHeight) > 0) height_ = labs(v->bmiHeader.biHeight);
        if (v->AvgTimePerFrame > 0)          frameTime_ = v->AvgTimePerFrame;
    }
    return S_OK;
}

STDMETHODIMP OutputPin::GetFormat(AM_MEDIA_TYPE** mt)
{
    if (!mt) return E_POINTER; *mt = CreateVideoType(width_, height_, frameTime_); return *mt ? S_OK : E_OUTOFMEMORY;
}

STDMETHODIMP OutputPin::GetNumberOfCapabilities(int* c, int* s)
{
    if (!c||!s) return E_POINTER; *c = 1; *s = sizeof(VIDEO_STREAM_CONFIG_CAPS); return S_OK;
}

STDMETHODIMP OutputPin::GetStreamCaps(int i, AM_MEDIA_TYPE** mt, BYTE* caps)
{
    if (i != 0) return S_FALSE;
    if (!mt || !caps) return E_POINTER;
    *mt = CreateVideoType(width_, height_, frameTime_); if (!*mt) return E_OUTOFMEMORY;
    VIDEO_STREAM_CONFIG_CAPS* c = (VIDEO_STREAM_CONFIG_CAPS*)caps;
    ZeroMemory(c, sizeof(*c));
    c->guid              = FORMAT_VideoInfo;
    c->VideoStandard     = AnalogVideo_None;
    c->InputSize         = {width_, height_};
    c->MinCroppingSize   = {width_, height_};
    c->MaxCroppingSize   = {width_, height_};
    c->CropGranularityX  = 1; c->CropGranularityY = 1;
    c->MinOutputSize     = {width_, height_};
    c->MaxOutputSize     = {width_, height_};
    c->OutputGranularityX= 1; c->OutputGranularityY = 1;
    c->MinFrameInterval  = frameTime_; c->MaxFrameInterval = frameTime_;
    c->MinBitsPerSecond  = width_ * height_ * 3 * 8 * 30;
    c->MaxBitsPerSecond  = c->MinBitsPerSecond;
    return S_OK;
}

STDMETHODIMP OutputPin::Get(REFGUID guid, DWORD propId, LPVOID, DWORD, LPVOID data, DWORD dataSize, DWORD* br)
{
    if (guid == AMPROPSETID_Pin && propId == AMPROPERTY_PIN_CATEGORY) {
        if (br) *br = sizeof(GUID);
        if (!data) return S_OK;
        if (dataSize < sizeof(GUID)) return E_UNEXPECTED;
        *(GUID*)data = PIN_CATEGORY_CAPTURE; return S_OK;
    }
    return E_PROP_ID_UNSUPPORTED;
}

STDMETHODIMP OutputPin::QuerySupported(REFGUID guid, DWORD propId, DWORD* s)
{
    if (!s) return E_POINTER;
    if (guid == AMPROPSETID_Pin && propId == AMPROPERTY_PIN_CATEGORY)
        { *s = KSPROPERTY_SUPPORT_GET; return S_OK; }
    *s = 0; return E_PROP_ID_UNSUPPORTED;
}

HRESULT OutputPin::EnsureAllocator()
{
    EnterCriticalSection(&lock_);
    IMemInputPin* inp = memInput_; if (inp) inp->AddRef();
    LeaveCriticalSection(&lock_);
    if (!inp) return VFW_E_NO_TRANSPORT;
    IMemAllocator* alloc = nullptr;
    HRESULT hr = inp->GetAllocator(&alloc);
    if (FAILED(hr) || !alloc)
        hr = CoCreateInstance(CLSID_MemoryAllocator, nullptr, CLSCTX_INPROC_SERVER, IID_IMemAllocator, (void**)&alloc);
    if (FAILED(hr)) { inp->Release(); return hr; }
    ALLOCATOR_PROPERTIES props = {3, width_*height_*3, 1, 0};
    ALLOCATOR_PROPERTIES actual;
    alloc->SetProperties(&props, &actual);
    hr = inp->NotifyAllocator(alloc, FALSE);
    if (SUCCEEDED(hr)) hr = alloc->Commit();
    EnterCriticalSection(&lock_);
    if (allocator_) allocator_->Release();
    allocator_ = alloc; if (allocator_) allocator_->AddRef();
    LeaveCriticalSection(&lock_);
    alloc->Release(); inp->Release(); return hr;
}

HRESULT OutputPin::Start()
{
    if (!IsConnected()) return S_OK;
    EnterCriticalSection(&lock_);
    if (running_) { LeaveCriticalSection(&lock_); return S_OK; }
    ResetEvent(stopEvent_); running_ = true;
    thread_ = CreateThread(nullptr, 0, ThreadProc, this, 0, nullptr);
    bool ok = thread_ != nullptr;
    LeaveCriticalSection(&lock_);
    return ok ? S_OK : HRESULT_FROM_WIN32(GetLastError());
}

HRESULT OutputPin::Stop()
{
    HANDLE th = nullptr;
    EnterCriticalSection(&lock_);
    if (!running_) { LeaveCriticalSection(&lock_); return S_OK; }
    running_ = false; SetEvent(stopEvent_); th = thread_; thread_ = nullptr;
    LeaveCriticalSection(&lock_);
    if (th) { WaitForSingleObject(th, 3000); CloseHandle(th); }
    return S_OK;
}

DWORD WINAPI OutputPin::ThreadProc(void* p) { ((OutputPin*)p)->ThreadLoop(); return 0; }

void OutputPin::ThreadLoop()
{
    uint64_t frame = 0;
    while (WaitForSingleObject(stopEvent_, (DWORD)(frameTime_ / 10000)) == WAIT_TIMEOUT) {
        EnterCriticalSection(&lock_);
        IMemAllocator* alloc = allocator_; if (alloc) alloc->AddRef();
        IMemInputPin*  inp   = memInput_;  if (inp)   inp->AddRef();
        LeaveCriticalSection(&lock_);
        if (!alloc || !inp) { if(alloc) alloc->Release(); if(inp) inp->Release(); continue; }
        IMediaSample* sample = nullptr;
        if (SUCCEEDED(alloc->GetBuffer(&sample, nullptr, nullptr, 0)) && sample) {
            FillFrame(sample, frame);
            REFERENCE_TIME ts = (REFERENCE_TIME)frame * frameTime_;
            REFERENCE_TIME te = ts + frameTime_;
            sample->SetTime(&ts, &te); sample->SetSyncPoint(TRUE);
            inp->Receive(sample); sample->Release(); ++frame;
        }
        alloc->Release(); inp->Release();
    }
}

void OutputPin::FillFrame(IMediaSample* sample, uint64_t frame)
{
    BYTE* data = nullptr;
    if (FAILED(sample->GetPointer(&data)) || !data) return;
    long size = width_ * height_ * 3;
    if (FillSharedFrame(data, size)) { sample->SetActualDataLength(size); return; }
    // Fallback: animated dark-blue test bar
    ZeroMemory(data, size);
    long stride = width_ * 3;
    long bw = width_ / 4;
    long off = (long)((frame * 12) % (width_ + bw)) - bw;
    for (long y = height_/2-4; y < height_/2+4; ++y) {
        if (y < 0 || y >= height_) continue;
        BYTE* row = data + y * stride;
        for (long x = (std::max)(0L, off); x < (std::min)(width_, off+bw); ++x)
            { row[x*3+0]=60; row[x*3+1]=80; row[x*3+2]=160; }
    }
    sample->SetActualDataLength(size);
}

bool OutputPin::FillSharedFrame(BYTE* data, long size)
{
    using namespace vincent::camera;
    if (!frameMapping_) {
        frameMapping_ = OpenFileMappingW(FILE_MAP_READ, FALSE, kSharedMemoryName);
        lastFrame_ = 0;
        sameFrameCount_ = 0;
    }
    if (!frameMutex_) {
        frameMutex_ = OpenMutexW(SYNCHRONIZE, FALSE, kFrameMutexName);
    }
    if (!frameMapping_) return false;
    if (!frameView_) {
        frameView_ = (BYTE*)MapViewOfFile(frameMapping_, FILE_MAP_READ, 0, 0, kSharedMemoryBytes);
        if (!frameView_) return false;
    }
    DWORD wait = WAIT_OBJECT_0;
    if (frameMutex_) {
        wait = WaitForSingleObject(frameMutex_, 4);
        if (wait != WAIT_OBJECT_0 && wait != WAIT_ABANDONED) return false;
    }
    const FrameHeader* hdr = (const FrameHeader*)frameView_;
    bool copied = false;
    if (hdr->magic == kFrameMagic && hdr->version == kFrameVersion &&
        hdr->width > 0 && hdr->height > 0 &&
        hdr->stride >= hdr->width * 3 &&
        hdr->payloadBytes <= kMaxFrameBytes &&
        hdr->timestamp100ns > 0 &&
        hdr->payloadBytes >= hdr->stride * hdr->height)
    {
        // Auto reconnect: check if frameIndex remains identical
        if (hdr->frameIndex == lastFrame_) {
            sameFrameCount_++;
            // Force close shared memory handles to reconnect if frame frozen for ~0.5s
            if (sameFrameCount_ > 15) {
                UnmapViewOfFile(frameView_);
                CloseHandle(frameMapping_);
                frameView_ = nullptr;
                frameMapping_ = nullptr;
                if (frameMutex_) {
                    CloseHandle(frameMutex_);
                    frameMutex_ = nullptr;
                }
                sameFrameCount_ = 0;
            }
        } else {
            sameFrameCount_ = 0; // Frame updated, reset counter
        }

        const BYTE* src = frameView_ + sizeof(FrameHeader);
        bool exact_bgr = (hdr->format == PF_BGR24 &&
            hdr->width == (uint32_t)width_ && hdr->height == (uint32_t)height_ &&
            hdr->stride == (uint32_t)(width_*3));
        bool exact_rgb = (hdr->format == PF_RGB24 &&
            hdr->width == (uint32_t)width_ && hdr->height == (uint32_t)height_ &&
            hdr->stride == (uint32_t)(width_*3));
        if (exact_bgr) {
            CopyMemory(data, src, size); copied = true;
        } else if (exact_rgb) {
            for (long i = 0; i < size; i+=3)
                { data[i]=src[i+2]; data[i+1]=src[i+1]; data[i+2]=src[i]; }
            copied = true;
        } else if (hdr->format == PF_BGR24 || hdr->format == PF_RGB24) {
            copied = CopyScaled(data, width_, height_, src,
                (long)hdr->width, (long)hdr->height, (long)hdr->stride, hdr->format==PF_RGB24);
        }
        if (copied) lastFrame_ = hdr->frameIndex;
    }
    if (frameMutex_ && (wait==WAIT_OBJECT_0||wait==WAIT_ABANDONED)) ReleaseMutex(frameMutex_);
    return copied;
}

bool OutputPin::CopyScaled(BYTE* dst, long dw, long dh, const BYTE* src, long sw, long sh, long ss, bool rgbSwap)
{
    if (!dst || !src || dw <= 0 || dh <= 0 || sw <= 0 || sh <= 0) return false;

    // 1. Fill dst canvas with black background
    long ds = dw * 3;
    ZeroMemory(dst, ds * dh);

    // 2. Calculate aspect ratio scale size
    double srcAspect = (double)sw / sh;
    double dstAspect = (double)dw / dh;

    long targetW = dw;
    long targetH = dh;
    long offsetX = 0;
    long offsetY = 0;

    if (srcAspect > dstAspect) {
        // Source is wider, scale based on width, pad top/bottom
        targetW = dw;
        targetH = (long)(dw / srcAspect);
        if (targetH <= 0) targetH = 1;
        offsetY = (dh - targetH) / 2;
    } else {
        // Source is taller, scale based on height, pad left/right
        targetH = dh;
        targetW = (long)(dh * srcAspect);
        if (targetW <= 0) targetW = 1;
        offsetX = (dw - targetW) / 2;
    }

    // 3. Scale and copy src image to the center of dst canvas
    for (long y = 0; y < targetH; ++y) {
        long destY = offsetY + y;
        if (destY < 0 || destY >= dh) continue;

        long sy = (long)((int64_t)y * sh / targetH);
        if (sy < 0 || sy >= sh) continue;

        const BYTE* sr = src + sy * ss;
        BYTE* dr = dst + destY * ds;

        for (long x = 0; x < targetW; ++x) {
            long destX = offsetX + x;
            if (destX < 0 || destX >= dw) continue;

            long sx = (long)((int64_t)x * sw / targetW);
            if (sx < 0 || sx >= sw) continue;

            const BYTE* px = sr + sx * 3;
            if (rgbSwap) {
                dr[destX * 3 + 0] = px[2];
                dr[destX * 3 + 1] = px[1];
                dr[destX * 3 + 2] = px[0];
            } else {
                dr[destX * 3 + 0] = px[0];
                dr[destX * 3 + 1] = px[1];
                dr[destX * 3 + 2] = px[2];
            }
        }
    }
    return true;
}

// ---------------------------------------------------------------------------
// ClassFactory
// ---------------------------------------------------------------------------
class ClassFactory : public IClassFactory, public UnknownBase {
public:
    ClassFactory() : refs_(1) {}
    STDMETHODIMP QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER; *ppv = nullptr;
        if (riid==IID_IUnknown||riid==IID_IClassFactory) { *ppv=(IClassFactory*)this; AddRef(); return S_OK; }
        return E_NOINTERFACE;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&refs_); }
    STDMETHODIMP_(ULONG) Release() override { ULONG v=InterlockedDecrement(&refs_); if(!v) delete this; return v; }
    STDMETHODIMP CreateInstance(IUnknown* outer, REFIID riid, void** ppv) override {
        if (outer) return CLASS_E_NOAGGREGATION;
        VirtualCameraFilter* f = new (std::nothrow) VirtualCameraFilter();
        if (!f) return E_OUTOFMEMORY;
        HRESULT hr = f->QueryInterface(riid, ppv); f->Release(); return hr;
    }
    STDMETHODIMP LockServer(BOOL l) override { l ? ++g_lockCount : --g_lockCount; return S_OK; }
private:
    volatile long refs_;
};

// ---------------------------------------------------------------------------
// COM registration helpers
// ---------------------------------------------------------------------------
static HRESULT RegisterComServer()
{
    wchar_t path[MAX_PATH] = {};
    if (!GetModuleFileNameW(g_module, path, MAX_PATH)) return HRESULT_FROM_WIN32(GetLastError());
    LPOLESTR clsidStr = nullptr;
    HRESULT hr = StringFromCLSID(CLSID_VincentVirtualCamera, &clsidStr);
    if (FAILED(hr)) return hr;
    wchar_t key[256] = {};
    StringCchPrintfW(key, 256, L"CLSID\\%s", clsidStr);
    CoTaskMemFree(clsidStr);
    HKEY hk = nullptr;
    if (RegCreateKeyExW(HKEY_CLASSES_ROOT, key, 0, nullptr, 0, KEY_WRITE, nullptr, &hk, nullptr) != ERROR_SUCCESS)
        return E_FAIL;
    RegSetValueExW(hk, nullptr, 0, REG_SZ, (const BYTE*)kFilterName, (DWORD)((wcslen(kFilterName)+1)*sizeof(wchar_t)));
    HKEY hi = nullptr;
    if (RegCreateKeyExW(hk, L"InprocServer32", 0, nullptr, 0, KEY_WRITE, nullptr, &hi, nullptr) == ERROR_SUCCESS) {
        const wchar_t* tm = L"Both";
        RegSetValueExW(hi, nullptr,          0, REG_SZ, (const BYTE*)path, (DWORD)((wcslen(path)+1)*sizeof(wchar_t)));
        RegSetValueExW(hi, L"ThreadingModel",0, REG_SZ, (const BYTE*)tm,   (DWORD)((wcslen(tm)+1)*sizeof(wchar_t)));
        RegCloseKey(hi);
    }
    RegCloseKey(hk); return S_OK;
}

static HRESULT RegisterDSFilter()
{
    IFilterMapper2* m = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_FilterMapper2, nullptr, CLSCTX_INPROC_SERVER, IID_IFilterMapper2, (void**)&m);
    if (FAILED(hr)) return hr;
    REGPINTYPES mt2 = { const_cast<GUID*>(&MEDIATYPE_Video), const_cast<GUID*>(&MEDIASUBTYPE_RGB24) };
    REGFILTERPINS2 pin2 = {};
    pin2.dwFlags = REG_PINFLAG_B_OUTPUT; pin2.cInstances = 1; pin2.nMediaTypes = 1; pin2.lpMediaType = &mt2;
    pin2.clsPinCategory = const_cast<GUID*>(&PIN_CATEGORY_CAPTURE);
    REGFILTER2 rf = {}; rf.dwVersion = 2; rf.dwMerit = MERIT_DO_NOT_USE+1; rf.cPins2 = 1; rf.rgPins2 = &pin2;
    IMoniker* mon = nullptr;
    hr = m->RegisterFilter(CLSID_VincentVirtualCamera, kFilterName, &mon, &CLSID_VideoInputDeviceCategory, nullptr, &rf);
    if (mon) mon->Release(); m->Release(); return hr;
}

static HRESULT UnregisterDSFilter()
{
    IFilterMapper2* m = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_FilterMapper2, nullptr, CLSCTX_INPROC_SERVER, IID_IFilterMapper2, (void**)&m);
    if (FAILED(hr)) return hr;
    hr = m->UnregisterFilter(&CLSID_VideoInputDeviceCategory, nullptr, CLSID_VincentVirtualCamera);
    m->Release(); return hr;
}

// ---------------------------------------------------------------------------
// DLL entry points
// ---------------------------------------------------------------------------
extern "C" BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH) { g_module = inst; DisableThreadLibraryCalls(inst); }
    return TRUE;
}

STDAPI DllCanUnloadNow()
{
    return (g_objectCount == 0 && g_lockCount == 0) ? S_OK : S_FALSE;
}

STDAPI DllGetClassObject(REFCLSID clsid, REFIID riid, LPVOID* ppv)
{
    if (clsid != CLSID_VincentVirtualCamera) return CLASS_E_CLASSNOTAVAILABLE;
    ClassFactory* f = new (std::nothrow) ClassFactory();
    if (!f) return E_OUTOFMEMORY;
    HRESULT hr = f->QueryInterface(riid, ppv); f->Release(); return hr;
}

STDAPI DllRegisterServer()
{
    HRESULT init = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    HRESULT hr = RegisterComServer();
    if (SUCCEEDED(hr)) hr = RegisterDSFilter();
    if (SUCCEEDED(init)) CoUninitialize();
    return hr;
}

STDAPI DllUnregisterServer()
{
    HRESULT init = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    UnregisterDSFilter();
    LPOLESTR cs = nullptr;
    if (SUCCEEDED(StringFromCLSID(CLSID_VincentVirtualCamera, &cs))) {
        wchar_t kp[256] = {}; StringCchPrintfW(kp, 256, L"CLSID\\%s", cs);
        RegDeleteTreeW(HKEY_CLASSES_ROOT, kp); CoTaskMemFree(cs);
    }
    if (SUCCEEDED(init)) CoUninitialize();
    return S_OK;
}
