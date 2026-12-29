// Direct3D 11 backend of the render core (SOKOL_D3D11 builds, the Windows default): device + immediate context (feature
// level 11_0), a DXGI swap chain on the SDL window's HWND (flip-discard on Windows 10+, falling back to the legacy
// discard model), the back-buffer render target view, a D24S8 depth-stencil buffer and, with MSAA, a multisampled
// colour target that sokol resolves into the back buffer at the end of the pass.
#include <cstring>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>  // first: the Direct3D headers below expect it

#include <d3d11.h>
#include <d3d11_1.h>
#include <d3d11sdklayers.h>
#include <dxgi1_2.h>
#include <dxgi1_5.h>

#include "engine/core/log.h"
#include "engine/core/string_util.h"
#include "engine/platform/platform.h"
#include "engine/render/render_internal.h"

namespace grim::render_detail {
namespace {

template <typename T>
void safe_release(T*& p) {
    if (p) {
        p->Release();
        p = nullptr;
    }
}

struct D3dState {
    HWND hwnd = nullptr;
    ID3D11Device* device = nullptr;
    ID3D11DeviceContext* context = nullptr;
    IDXGIFactory1* factory = nullptr;
    IDXGISwapChain* swapchain = nullptr;
    ID3D11RenderTargetView* rtv = nullptr;  // back buffer
    ID3D11Texture2D* msaa_texture = nullptr;
    ID3D11RenderTargetView* msaa_rtv = nullptr;
    ID3D11Texture2D* depth_texture = nullptr;
    ID3D11DepthStencilView* dsv = nullptr;
    DXGI_FORMAT format = DXGI_FORMAT_B8G8R8A8_UNORM;
    UINT swap_flags = 0;
    i32 width = 0;
    i32 height = 0;
    i32 samples = 1;
    bool flip_model = false;
    bool tearing = false;
    bool vsync = true;
    D3D_FEATURE_LEVEL feature_level = D3D_FEATURE_LEVEL_11_0;
    ID3D11InfoQueue* info_queue = nullptr;            // debug layer only
    ID3DUserDefinedAnnotation* annotation = nullptr;  // debug groups (D3D11.1 runtime)
    UINT64 discarded_seen = 0;                        // info queue overflow count already reported
};

D3dState g_d3d;

struct GpuClock {
    ID3D11Query* marks[kGpuFrames][kMaxGpuMarks] = {};
    ID3D11Query* disjoint[kGpuFrames] = {};  // the clock's frequency, and whether it held for the whole frame
    u32 used[kGpuFrames] = {};
    u32 ring = 0;
};
GpuClock g_clock;

bool create_queries(u32 ring) {
    D3D11_QUERY_DESC desc{};
    desc.Query = D3D11_QUERY_TIMESTAMP_DISJOINT;
    if (FAILED(g_d3d.device->CreateQuery(&desc, &g_clock.disjoint[ring]))) return false;
    desc.Query = D3D11_QUERY_TIMESTAMP;
    for (ID3D11Query*& q : g_clock.marks[ring]) {
        if (FAILED(g_d3d.device->CreateQuery(&desc, &q))) return false;
    }
    return true;
}

void release_queries() {
    for (u32 ring = 0; ring < kGpuFrames; ++ring) {
        safe_release(g_clock.disjoint[ring]);
        for (ID3D11Query*& q : g_clock.marks[ring]) safe_release(q);
    }
    g_clock = GpuClock{};
}

void release_targets() {
    safe_release(g_d3d.rtv);
    safe_release(g_d3d.msaa_rtv);
    safe_release(g_d3d.msaa_texture);
    safe_release(g_d3d.dsv);
    safe_release(g_d3d.depth_texture);
}

bool create_targets(i32 width, i32 height) {
    ID3D11Texture2D* back = nullptr;
    HRESULT hr = g_d3d.swapchain->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&back));
    if (FAILED(hr) || !back) {
        log_error("render: IDXGISwapChain::GetBuffer failed (0x%08lx)", static_cast<unsigned long>(hr));
        return false;
    }
    hr = g_d3d.device->CreateRenderTargetView(back, nullptr, &g_d3d.rtv);
    safe_release(back);
    if (FAILED(hr)) {
        log_error("render: CreateRenderTargetView failed (0x%08lx)", static_cast<unsigned long>(hr));
        return false;
    }

    D3D11_TEXTURE2D_DESC td{};
    td.Width = static_cast<UINT>(width);
    td.Height = static_cast<UINT>(height);
    td.MipLevels = 1;
    td.ArraySize = 1;
    td.SampleDesc.Count = static_cast<UINT>(g_d3d.samples);
    td.SampleDesc.Quality = g_d3d.samples > 1 ? static_cast<UINT>(D3D11_STANDARD_MULTISAMPLE_PATTERN) : 0;
    td.Usage = D3D11_USAGE_DEFAULT;
    if (g_d3d.samples > 1) {
        td.Format = g_d3d.format;
        td.BindFlags = D3D11_BIND_RENDER_TARGET;
        hr = g_d3d.device->CreateTexture2D(&td, nullptr, &g_d3d.msaa_texture);
        if (SUCCEEDED(hr)) hr = g_d3d.device->CreateRenderTargetView(g_d3d.msaa_texture, nullptr, &g_d3d.msaa_rtv);
        if (FAILED(hr)) {
            log_error("render: cannot create the %dx MSAA target (0x%08lx)", g_d3d.samples,
                      static_cast<unsigned long>(hr));
            return false;
        }
    }
    td.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    td.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    hr = g_d3d.device->CreateTexture2D(&td, nullptr, &g_d3d.depth_texture);
    if (SUCCEEDED(hr)) hr = g_d3d.device->CreateDepthStencilView(g_d3d.depth_texture, nullptr, &g_d3d.dsv);
    if (FAILED(hr)) {
        log_error("render: cannot create the depth-stencil buffer (0x%08lx)", static_cast<unsigned long>(hr));
        return false;
    }
    g_d3d.width = width;
    g_d3d.height = height;
    return true;
}

HRESULT create_device(D3D_DRIVER_TYPE type, UINT flags) {
    static const D3D_FEATURE_LEVEL kLevels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0};
    HRESULT hr = D3D11CreateDevice(nullptr, type, nullptr, flags, kLevels, 2, D3D11_SDK_VERSION, &g_d3d.device,
                                   &g_d3d.feature_level, &g_d3d.context);
    if (hr == E_INVALIDARG) {
        // Runtimes without 11_1 reject the whole list; retry with 11_0 only.
        hr = D3D11CreateDevice(nullptr, type, nullptr, flags, kLevels + 1, 1, D3D11_SDK_VERSION, &g_d3d.device,
                               &g_d3d.feature_level, &g_d3d.context);
    }
    return hr;
}

// Debug layer setup: store ERROR / CORRUPTION / WARNING only, never break
// into the debugger (the log and render_gfx_error_count report them).
void setup_info_queue() {
    if (FAILED(g_d3d.device->QueryInterface(__uuidof(ID3D11InfoQueue), reinterpret_cast<void**>(&g_d3d.info_queue)))) {
        g_d3d.info_queue = nullptr;
        log_warn("render: D3D11 debug device without ID3D11InfoQueue; API validation messages unavailable");
        return;
    }
    ID3D11InfoQueue* q = g_d3d.info_queue;
    q->SetBreakOnSeverity(D3D11_MESSAGE_SEVERITY_CORRUPTION, FALSE);
    q->SetBreakOnSeverity(D3D11_MESSAGE_SEVERITY_ERROR, FALSE);
    q->SetBreakOnSeverity(D3D11_MESSAGE_SEVERITY_WARNING, FALSE);
    q->SetMessageCountLimit(D3D11_INFO_QUEUE_DEFAULT_MESSAGE_COUNT_LIMIT);
    D3D11_MESSAGE_SEVERITY deny[] = {D3D11_MESSAGE_SEVERITY_INFO, D3D11_MESSAGE_SEVERITY_MESSAGE};
    D3D11_INFO_QUEUE_FILTER filter{};
    filter.DenyList.NumSeverities = 2;
    filter.DenyList.pSeverityList = deny;
    q->PushEmptyStorageFilter();
    q->AddStorageFilterEntries(&filter);
    q->ClearStoredMessages();
}

const char* severity_name(D3D11_MESSAGE_SEVERITY severity) {
    switch (severity) {
        case D3D11_MESSAGE_SEVERITY_CORRUPTION: return "corruption";
        case D3D11_MESSAGE_SEVERITY_ERROR: return "error";
        case D3D11_MESSAGE_SEVERITY_WARNING: return "warning";
        default: return "info";
    }
}

void drain_info_queue() {
    ID3D11InfoQueue* q = g_d3d.info_queue;
    if (!q) return;
    // D3D11_MESSAGE header + description; debug layer messages are far shorter.
    alignas(16) static unsigned char buffer[8192];
    const UINT64 count = q->GetNumStoredMessagesAllowedByRetrievalFilter();
    for (UINT64 i = 0; i < count; ++i) {
        SIZE_T length = 0;
        if (FAILED(q->GetMessage(i, nullptr, &length))) continue;
        if (length > sizeof(buffer)) {
            // Unknown severity: count it rather than drop a possible error.
            gfx_validation_error(u64{0xD3D1} << 48, "D3D11 debug layer message of %llu bytes (too long to read)",
                                 static_cast<unsigned long long>(length));
            continue;
        }
        D3D11_MESSAGE* msg = reinterpret_cast<D3D11_MESSAGE*>(buffer);
        if (FAILED(q->GetMessage(i, msg, &length))) continue;
        const int text_len = static_cast<int>(msg->DescriptionByteLength > 0 ? msg->DescriptionByteLength - 1 : 0);
        const u64 key = (u64{0xD3D1} << 48) | static_cast<u64>(static_cast<u32>(msg->ID));
        if (msg->Severity == D3D11_MESSAGE_SEVERITY_CORRUPTION || msg->Severity == D3D11_MESSAGE_SEVERITY_ERROR) {
            gfx_validation_error(key, "D3D11 %s #%d: %.*s", severity_name(msg->Severity), static_cast<int>(msg->ID),
                                 text_len, msg->pDescription ? msg->pDescription : "");
        } else if (msg->Severity == D3D11_MESSAGE_SEVERITY_WARNING) {
            gfx_validation_warning(key, "D3D11 warning #%d: %.*s", static_cast<int>(msg->ID), text_len,
                                   msg->pDescription ? msg->pDescription : "");
        }
    }
    // The discard count may be cumulative: report the increase only.
    const UINT64 discarded = q->GetNumMessagesDiscardedByMessageCountLimit();
    if (discarded > g_d3d.discarded_seen) {
        gfx_validation_error(u64{0xD3D2} << 48, "D3D11 debug layer discarded %llu message(s) (queue limit)",
                             static_cast<unsigned long long>(discarded - g_d3d.discarded_seen));
    }
    q->ClearStoredMessages();
    g_d3d.discarded_seen = q->GetNumMessagesDiscardedByMessageCountLimit();
}

void wide_to_utf8(const WCHAR* in, char* out, usize cap) {
    if (!out || cap == 0) return;
    out[0] = '\0';
    if (!in) return;
    const int n = WideCharToMultiByte(CP_UTF8, 0, in, -1, out, static_cast<int>(cap), nullptr, nullptr);
    if (n <= 0) str_copy(out, cap, "unknown adapter");
    out[cap - 1] = '\0';
}

bool create_swapchain(i32 width, i32 height) {
    // Tearing support (Windows 10 1607+ with a capable driver).
    IDXGIFactory5* factory5 = nullptr;
    if (SUCCEEDED(g_d3d.factory->QueryInterface(__uuidof(IDXGIFactory5), reinterpret_cast<void**>(&factory5)))) {
        BOOL allow = FALSE;
        if (SUCCEEDED(factory5->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &allow, sizeof(allow)))) {
            g_d3d.tearing = allow == TRUE;
        }
        safe_release(factory5);
    }

    // Flip-discard swap chain (Windows 10+).
    IDXGIFactory2* factory2 = nullptr;
    if (SUCCEEDED(g_d3d.factory->QueryInterface(__uuidof(IDXGIFactory2), reinterpret_cast<void**>(&factory2)))) {
        DXGI_SWAP_CHAIN_DESC1 d{};
        d.Width = static_cast<UINT>(width);
        d.Height = static_cast<UINT>(height);
        d.Format = g_d3d.format;
        d.SampleDesc.Count = 1;
        d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        d.BufferCount = 2;
        d.Scaling = DXGI_SCALING_STRETCH;
        d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        d.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
        d.Flags = g_d3d.tearing ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0;
        IDXGISwapChain1* sc1 = nullptr;
        const HRESULT hr = factory2->CreateSwapChainForHwnd(g_d3d.device, g_d3d.hwnd, &d, nullptr, nullptr, &sc1);
        safe_release(factory2);
        if (SUCCEEDED(hr) && sc1) {
            g_d3d.swapchain = sc1;  // IDXGISwapChain1 derives from IDXGISwapChain
            g_d3d.flip_model = true;
            g_d3d.swap_flags = d.Flags;
            return true;
        }
        log_info("render: flip-discard swap chain unavailable (0x%08lx); using the discard model",
                 static_cast<unsigned long>(hr));
    }

    // Legacy blit model (Windows 7/8, some remote sessions).
    g_d3d.tearing = false;
    DXGI_SWAP_CHAIN_DESC d{};
    d.BufferDesc.Width = static_cast<UINT>(width);
    d.BufferDesc.Height = static_cast<UINT>(height);
    d.BufferDesc.Format = g_d3d.format;
    d.SampleDesc.Count = 1;
    d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    d.BufferCount = 1;
    d.OutputWindow = g_d3d.hwnd;
    d.Windowed = TRUE;
    d.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    const HRESULT hr = g_d3d.factory->CreateSwapChain(g_d3d.device, &d, &g_d3d.swapchain);
    if (FAILED(hr) || !g_d3d.swapchain) {
        log_error("render: CreateSwapChain failed (0x%08lx)", static_cast<unsigned long>(hr));
        return false;
    }
    g_d3d.flip_model = false;
    g_d3d.swap_flags = 0;
    return true;
}

}  // namespace

bool backend_init(const RenderConfig& config, sg_environment* env, BackendInfo* info) {
    g_d3d = D3dState{};
    g_d3d.hwnd = static_cast<HWND>(window_native_handle());
    if (!g_d3d.hwnd) {
        log_error("render: no native window handle for D3D11");
        return false;
    }
    i32 width = 0, height = 0;
    window_drawable_size(&width, &height);
    if (width <= 0) width = 1;
    if (height <= 0) height = 1;

    UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT | D3D11_CREATE_DEVICE_SINGLETHREADED;
    HRESULT hr = E_FAIL;
    bool debug_layer = false;
    if (gfx_debug_requested()) {
        hr = create_device(D3D_DRIVER_TYPE_HARDWARE, flags | D3D11_CREATE_DEVICE_DEBUG);
        debug_layer = SUCCEEDED(hr);
        if (!debug_layer) {
            log_warn(
                "render: D3D11 debug layer unavailable (0x%08lx; install the Windows \"Graphics Tools\" "
                "optional feature); graphics API validation is off",
                static_cast<unsigned long>(hr));
        }
    }
    if (FAILED(hr)) hr = create_device(D3D_DRIVER_TYPE_HARDWARE, flags);
    bool warp = false;
    if (FAILED(hr)) {
        log_warn("render: no hardware D3D11 device (0x%08lx); trying WARP", static_cast<unsigned long>(hr));
        hr = create_device(D3D_DRIVER_TYPE_WARP, flags);
        warp = true;
    }
    if (FAILED(hr)) {
        log_error("render: D3D11CreateDevice failed (0x%08lx); a Direct3D 11 (feature level 11_0) GPU is required",
                  static_cast<unsigned long>(hr));
        return false;
    }
    if (debug_layer) {
        setup_info_queue();
        if (g_d3d.info_queue) log_info("render: D3D11 debug layer on (-gfxdebug)");
    }
    if (FAILED(g_d3d.context->QueryInterface(__uuidof(ID3DUserDefinedAnnotation),
                                             reinterpret_cast<void**>(&g_d3d.annotation)))) {
        g_d3d.annotation = nullptr;
    }

    // Adapter and factory of the device.
    IDXGIDevice* dxgi_device = nullptr;
    IDXGIAdapter* adapter = nullptr;
    hr = g_d3d.device->QueryInterface(__uuidof(IDXGIDevice), reinterpret_cast<void**>(&dxgi_device));
    if (SUCCEEDED(hr)) hr = dxgi_device->GetAdapter(&adapter);
    if (SUCCEEDED(hr)) hr = adapter->GetParent(__uuidof(IDXGIFactory1), reinterpret_cast<void**>(&g_d3d.factory));
    DXGI_ADAPTER_DESC adesc{};
    if (adapter) adapter->GetDesc(&adesc);
    safe_release(adapter);
    safe_release(dxgi_device);
    if (FAILED(hr) || !g_d3d.factory) {
        log_error("render: cannot get the DXGI factory (0x%08lx)", static_cast<unsigned long>(hr));
        backend_shutdown();
        return false;
    }
    wide_to_utf8(adesc.Description, info->renderer, sizeof(info->renderer));
    if (warp) str_append(info->renderer, sizeof(info->renderer), " (WARP)");
    str_format(info->vendor, sizeof(info->vendor), "vendor 0x%04x device 0x%04x, %u MB VRAM",
               static_cast<unsigned>(adesc.VendorId), static_cast<unsigned>(adesc.DeviceId),
               static_cast<unsigned>(adesc.DedicatedVideoMemory / (1024 * 1024)));
    str_format(info->version, sizeof(info->version), "feature level %s",
               g_d3d.feature_level == D3D_FEATURE_LEVEL_11_1 ? "11_1" : "11_0");

    // MSAA support for the colour and depth formats.
    i32 samples = config.msaa_samples > 1 ? config.msaa_samples : 1;
    while (samples > 1) {
        UINT q_color = 0, q_depth = 0;
        g_d3d.device->CheckMultisampleQualityLevels(g_d3d.format, static_cast<UINT>(samples), &q_color);
        g_d3d.device->CheckMultisampleQualityLevels(DXGI_FORMAT_D24_UNORM_S8_UINT, static_cast<UINT>(samples),
                                                    &q_depth);
        if (q_color > 0 && q_depth > 0) break;
        log_warn("render: %dx MSAA unsupported; trying %dx", samples, samples / 2);
        samples /= 2;
    }
    g_d3d.samples = samples;

    if (!create_swapchain(width, height)) {
        backend_shutdown();
        return false;
    }
    // SDL owns fullscreen switching; keep DXGI from reacting to Alt+Enter.
    g_d3d.factory->MakeWindowAssociation(g_d3d.hwnd, DXGI_MWA_NO_ALT_ENTER | DXGI_MWA_NO_WINDOW_CHANGES);
    if (!create_targets(width, height)) {
        backend_shutdown();
        return false;
    }
    g_d3d.vsync = config.vsync;

    env->d3d11.device = g_d3d.device;
    env->d3d11.device_context = g_d3d.context;
    env->defaults.color_format = SG_PIXELFORMAT_BGRA8;
    env->defaults.depth_format = SG_PIXELFORMAT_DEPTH_STENCIL;
    env->defaults.sample_count = g_d3d.samples;
    str_copy(info->name, sizeof(info->name), "D3D11");
    info->depth_zero_to_one = true;
    log_info("render: D3D11 swap chain %dx%d, %s model%s, msaa %d", width, height,
             g_d3d.flip_model ? "flip-discard" : "discard", g_d3d.tearing ? ", tearing allowed" : "", g_d3d.samples);
    return true;
}

void backend_post_setup(BackendInfo* info) { GRIM_UNUSED(info); }

void backend_shutdown() {
    if (g_d3d.context) {
        g_d3d.context->ClearState();
        g_d3d.context->Flush();
    }
    drain_info_queue();
    release_queries();
    safe_release(g_d3d.annotation);
    safe_release(g_d3d.info_queue);
    release_targets();
    safe_release(g_d3d.swapchain);
    safe_release(g_d3d.factory);
    safe_release(g_d3d.context);
    safe_release(g_d3d.device);
    g_d3d = D3dState{};
}

void backend_resize(i32 width, i32 height) {
    if (!g_d3d.swapchain || width <= 0 || height <= 0) return;
    if (width == g_d3d.width && height == g_d3d.height) return;
    // All references to the back buffers must be gone before ResizeBuffers.
    g_d3d.context->OMSetRenderTargets(0, nullptr, nullptr);
    release_targets();
    g_d3d.context->Flush();
    const HRESULT hr = g_d3d.swapchain->ResizeBuffers(0, static_cast<UINT>(width), static_cast<UINT>(height),
                                                      DXGI_FORMAT_UNKNOWN, g_d3d.swap_flags);
    if (FAILED(hr))
        log_error("render: ResizeBuffers(%d, %d) failed (0x%08lx)", width, height, static_cast<unsigned long>(hr));
    create_targets(width, height);
    sg_reset_state_cache();
}

bool backend_swapchain(i32 width, i32 height, sg_swapchain* out) {
    if (!g_d3d.rtv || !g_d3d.dsv || width <= 0 || height <= 0) return false;
    if (width != g_d3d.width || height != g_d3d.height) backend_resize(width, height);
    if (!g_d3d.rtv) return false;
    *out = sg_swapchain{};
    out->width = g_d3d.width;
    out->height = g_d3d.height;
    out->sample_count = g_d3d.samples;
    out->color_format = SG_PIXELFORMAT_BGRA8;
    out->depth_format = SG_PIXELFORMAT_DEPTH_STENCIL;
    if (g_d3d.samples > 1) {
        out->d3d11.render_view = g_d3d.msaa_rtv;
        out->d3d11.resolve_view = g_d3d.rtv;
    } else {
        out->d3d11.render_view = g_d3d.rtv;
    }
    out->d3d11.depth_stencil_view = g_d3d.dsv;
    return true;
}

bool backend_present(bool vsync) {
    if (!g_d3d.swapchain) return true;
    const UINT interval = vsync ? 1u : 0u;
    const UINT flags = (!vsync && g_d3d.tearing) ? DXGI_PRESENT_ALLOW_TEARING : 0u;
    const HRESULT hr = g_d3d.swapchain->Present(interval, flags);
    if (hr != DXGI_ERROR_DEVICE_REMOVED && hr != DXGI_ERROR_DEVICE_RESET) return true;
    log_error("render: D3D11 device lost (0x%08lx, reason 0x%08lx)", static_cast<unsigned long>(hr),
              static_cast<unsigned long>(g_d3d.device->GetDeviceRemovedReason()));
    return false;
}

u32 backend_gpu_begin(u32 ring, u64 (&ns)[kMaxGpuMarks]) {
    GpuClock& c = g_clock;
    c.ring = ring;
    if (!c.disjoint[ring] && !create_queries(ring)) {
        release_queries();
        return 0;
    }
    u32 count = c.used[ring];
    c.used[ring] = 0;
    D3D11_QUERY_DATA_TIMESTAMP_DISJOINT clock{};
    constexpr UINT kNoWait = D3D11_ASYNC_GETDATA_DONOTFLUSH;
    if (count > 0 && (g_d3d.context->GetData(c.disjoint[ring], &clock, sizeof(clock), kNoWait) != S_OK ||
                      clock.Disjoint || clock.Frequency == 0)) {
        count = 0;
    }
    for (u32 i = 0; i < count; ++i) {
        UINT64 ticks = 0;
        if (g_d3d.context->GetData(c.marks[ring][i], &ticks, sizeof(ticks), kNoWait) != S_OK) count = 0;
        ns[i] = static_cast<u64>(static_cast<f64>(ticks) * 1e9 / static_cast<f64>(clock.Frequency));
    }
    g_d3d.context->Begin(c.disjoint[ring]);
    return count;
}

void backend_gpu_mark() {
    GpuClock& c = g_clock;
    if (!c.disjoint[c.ring] || c.used[c.ring] == kMaxGpuMarks) return;
    g_d3d.context->End(c.marks[c.ring][c.used[c.ring]++]);
}

void backend_gpu_end() {
    if (g_clock.disjoint[g_clock.ring]) g_d3d.context->End(g_clock.disjoint[g_clock.ring]);
}

void backend_set_vsync(bool vsync) { g_d3d.vsync = vsync; }

bool backend_read_pixels(i32 width, i32 height, u8* out) {
    if (!out || !g_d3d.swapchain || width != g_d3d.width || height != g_d3d.height) return false;
    ID3D11Texture2D* back = nullptr;
    HRESULT hr = g_d3d.swapchain->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&back));
    if (FAILED(hr) || !back) return false;
    D3D11_TEXTURE2D_DESC td{};
    back->GetDesc(&td);
    td.Usage = D3D11_USAGE_STAGING;
    td.BindFlags = 0;
    td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    td.MiscFlags = 0;
    td.SampleDesc.Count = 1;
    td.SampleDesc.Quality = 0;
    ID3D11Texture2D* staging = nullptr;
    hr = g_d3d.device->CreateTexture2D(&td, nullptr, &staging);
    if (FAILED(hr)) {
        safe_release(back);
        return false;
    }
    g_d3d.context->CopyResource(staging, back);
    safe_release(back);
    D3D11_MAPPED_SUBRESOURCE mapped{};
    hr = g_d3d.context->Map(staging, 0, D3D11_MAP_READ, 0, &mapped);
    if (FAILED(hr)) {
        safe_release(staging);
        return false;
    }
    const bool bgra = td.Format == DXGI_FORMAT_B8G8R8A8_UNORM || td.Format == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
    for (i32 y = 0; y < height; ++y) {
        const u8* src = static_cast<const u8*>(mapped.pData) + static_cast<usize>(y) * mapped.RowPitch;
        u8* dst = out + static_cast<usize>(y) * static_cast<usize>(width) * 4;
        for (i32 x = 0; x < width; ++x) {
            dst[x * 4 + 0] = src[x * 4 + (bgra ? 2 : 0)];
            dst[x * 4 + 1] = src[x * 4 + 1];
            dst[x * 4 + 2] = src[x * 4 + (bgra ? 0 : 2)];
            dst[x * 4 + 3] = 255;
        }
    }
    g_d3d.context->Unmap(staging, 0);
    safe_release(staging);
    sg_reset_state_cache();
    return true;
}

u32 backend_texture_binds(const sg_frame_stats& stats) {
    return stats.d3d11.bindings.num_ps_set_shader_resources + stats.d3d11.bindings.num_vs_set_shader_resources;
}

bool backend_validation_active() { return g_d3d.info_queue != nullptr; }

void backend_poll_validation() { drain_info_queue(); }

void backend_gfx_selftest() {
    if (!g_d3d.device) return;
    // A zero-sized buffer is invalid: the debug layer reports CREATEBUFFER_INVALIDDIMENSIONS (the runtime may add its
    // generic CREATEBUFFER_INVALIDARG_RETURN follow-up) and the call returns E_INVALIDARG without creating anything or
    // touching pipeline state.
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = 0;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    ID3D11Buffer* buffer = nullptr;
    const HRESULT hr = g_d3d.device->CreateBuffer(&desc, nullptr, &buffer);
    if (SUCCEEDED(hr)) safe_release(buffer);
}

void backend_push_debug_group(const char* name) {
    if (!g_d3d.annotation) return;
    // Stage names are short ASCII; widen into a fixed buffer.
    WCHAR wide[64];
    usize n = 0;
    for (const char* c = name ? name : "?"; *c && n + 1 < GRIM_ARRAY_COUNT(wide); ++c) {
        wide[n++] = static_cast<WCHAR>(static_cast<unsigned char>(*c));
    }
    wide[n] = 0;
    g_d3d.annotation->BeginEvent(wide);
}

void backend_pop_debug_group() {
    if (g_d3d.annotation) g_d3d.annotation->EndEvent();
}

}  // namespace grim::render_detail
