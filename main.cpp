#define XR_USE_GRAPHICS_API_D3D11
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <dxgi1_2.h>
#include <wrl/client.h>
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <cstring>
#include <cstdlib>
#include <stdexcept>
#include <string>
#include <vector>
#include <filesystem>
#include <cwctype>

using Microsoft::WRL::ComPtr;
static void check(XrResult r, const char* what) {
    if (XR_FAILED(r)) { std::cerr << what << " failed: " << r << "\n"; throw std::runtime_error(what); }
}
static void hrcheck(HRESULT hr, const char* what) {
    if (FAILED(hr)) { std::cerr << what << " failed: 0x" << std::hex << hr << "\n"; throw std::runtime_error(what); }
}

static float wrapRadians(float value) {
    constexpr float pi = 3.14159265358979323846f;
    while (value > pi) value -= 2.0f * pi;
    while (value < -pi) value += 2.0f * pi;
    return value;
}
static bool foregroundBelongsToGame(HWND gameWindow) {
    if (!gameWindow || !IsWindow(gameWindow)) return false;
    const HWND foreground = GetForegroundWindow();
    if (!foreground) return false;
    DWORD foregroundPid = 0, gamePid = 0;
    GetWindowThreadProcessId(foreground, &foregroundPid);
    GetWindowThreadProcessId(gameWindow, &gamePid);
    return foregroundPid != 0 && foregroundPid == gamePid;
}
static bool sendRelativeMouse(HWND gameWindow, LONG dx, LONG dy) {
    if ((dx == 0 && dy == 0) || !foregroundBelongsToGame(gameWindow)) return false;
    INPUT input{};
    input.type = INPUT_MOUSE;
    input.mi.dx = dx;
    input.mi.dy = dy;
    input.mi.dwFlags = MOUSEEVENTF_MOVE;
    return SendInput(1, &input, sizeof(input)) == 1;
}
struct EyeSwapchain {
    XrSwapchain handle{XR_NULL_HANDLE};
    uint32_t width{}, height{};
    std::vector<XrSwapchainImageD3D11KHR> images;
    std::vector<ComPtr<ID3D11RenderTargetView>> rtvs;
};
struct TheaterSwapchain {
    XrSwapchain handle{XR_NULL_HANDLE};
    uint32_t width{1024}, height{576};
    std::vector<XrSwapchainImageD3D11KHR> images;
    std::vector<ComPtr<ID3D11RenderTargetView>> rtvs;
};
static ComPtr<ID3DBlob> compileShader(const char* source, const char* entry, const char* target) {
    ComPtr<ID3DBlob> code, errors;
    const HRESULT hr = D3DCompile(source, std::strlen(source), nullptr, nullptr, nullptr,
        entry, target, D3DCOMPILE_ENABLE_STRICTNESS, 0, &code, &errors);
    if (FAILED(hr)) {
        if (errors) std::cerr << static_cast<const char*>(errors->GetBufferPointer()) << "\n";
        hrcheck(hr, "compile theater test shader");
    }
    return code;
}


struct WindowCapture {
    HWND hwnd{};
    HMONITOR monitor{};
    RECT clientScreen{};
    RECT outputRect{};
    DXGI_MODE_ROTATION rotation{DXGI_MODE_ROTATION_UNSPECIFIED};
    ComPtr<IDXGIOutputDuplication> duplication;
    ComPtr<ID3D11Texture2D> frameTexture;
    ComPtr<ID3D11ShaderResourceView> frameSrv;
    std::wstring processName;
    uint32_t outputWidth{}, outputHeight{};
    uint64_t lastWindowRefresh{};
    bool announced{};
};
static std::wstring lowerWide(std::wstring v) {
    std::transform(v.begin(), v.end(), v.begin(), [](wchar_t c){ return static_cast<wchar_t>(std::towlower(c)); });
    return v;
}
static HWND findProcessWindow(const std::wstring& wanted) {
    struct Search { std::wstring wanted; HWND found{}; } search{lowerWide(wanted), nullptr};
    EnumWindows([](HWND w, LPARAM lp)->BOOL {
        auto* s = reinterpret_cast<Search*>(lp);
        if (!IsWindowVisible(w) || GetWindow(w, GW_OWNER) != nullptr) return TRUE;
        wchar_t title[1024]{};
        const int length = GetWindowTextW(w, title, static_cast<int>(std::size(title)));
        if (length <= 0) return TRUE;
        if (lowerWide(title).find(s->wanted) == std::wstring::npos) return TRUE;
        RECT r{};
        if (!GetClientRect(w, &r) || (r.right-r.left)<160 || (r.bottom-r.top)<90) return TRUE;
        s->found = w;
        return FALSE;
    }, reinterpret_cast<LPARAM>(&search));
    return search.found;
}
static bool refreshWindowCapture(WindowCapture& cap, ID3D11Device* device, IDXGIAdapter1* adapter) {
    HWND w = findProcessWindow(cap.processName);
    if (!w) return false;
    const HMONITOR newMonitor = MonitorFromWindow(w,MONITOR_DEFAULTTONEAREST);
    if (cap.monitor && cap.monitor != newMonitor) {
        cap.duplication.Reset(); cap.frameSrv.Reset(); cap.frameTexture.Reset();
    }
    RECT client{}; if (!GetClientRect(w, &client)) return false;
    POINT tl{client.left,client.top}, br{client.right,client.bottom};
    if (!ClientToScreen(w,&tl) || !ClientToScreen(w,&br)) return false;
    cap.hwnd=w; cap.clientScreen={tl.x,tl.y,br.x,br.y}; cap.monitor=MonitorFromWindow(w,MONITOR_DEFAULTTONEAREST);
    ComPtr<IDXGIOutput> chosen;
    for (UINT i=0;;++i) {
        ComPtr<IDXGIOutput> out;
        if (adapter->EnumOutputs(i,&out)==DXGI_ERROR_NOT_FOUND) break;
        DXGI_OUTPUT_DESC d{}; if (FAILED(out->GetDesc(&d))) continue;
        if (d.Monitor==cap.monitor) { chosen=out; cap.outputRect=d.DesktopCoordinates; cap.rotation=d.Rotation; break; }
    }
    if (!chosen) return false;
    ComPtr<IDXGIOutput1> out1;
    if (FAILED(chosen.As(&out1))) return false;
    if (!cap.duplication) {
        HRESULT hr=out1->DuplicateOutput(device,&cap.duplication);
        if (FAILED(hr)) { std::cerr << "Desktop Duplication unavailable for game monitor: 0x" << std::hex << hr << std::dec << "\n"; return false; }
    }
    cap.outputWidth=static_cast<uint32_t>(cap.outputRect.right-cap.outputRect.left);
    cap.outputHeight=static_cast<uint32_t>(cap.outputRect.bottom-cap.outputRect.top);
    return cap.outputWidth>0 && cap.outputHeight>0;
}
static XrRect2Di captureCrop(const WindowCapture& cap);
static bool updateWindowCapture(WindowCapture& cap, ID3D11Device* device, ID3D11DeviceContext* context, IDXGIAdapter1* adapter) {
    const ULONGLONG now = GetTickCount64();
    if (!cap.duplication || !cap.hwnd || !IsWindow(cap.hwnd) || now-cap.lastWindowRefresh>250) {
        if (!cap.hwnd || !IsWindow(cap.hwnd)) {
            cap.duplication.Reset(); cap.frameSrv.Reset(); cap.frameTexture.Reset(); cap.hwnd=nullptr;
        }
        if (!refreshWindowCapture(cap,device,adapter)) { cap.lastWindowRefresh=now; return false; }
        cap.lastWindowRefresh=now;
    }
    DXGI_OUTDUPL_FRAME_INFO fi{}; ComPtr<IDXGIResource> resource;
    HRESULT hr=cap.duplication->AcquireNextFrame(0,&fi,&resource);
    if (hr==DXGI_ERROR_WAIT_TIMEOUT) return cap.frameSrv!=nullptr;
    if (FAILED(hr)) {
        if (hr==DXGI_ERROR_ACCESS_LOST) { cap.duplication.Reset(); cap.frameSrv.Reset(); cap.frameTexture.Reset(); }
        return cap.frameSrv!=nullptr;
    }
    ComPtr<ID3D11Texture2D> source;
    hr=resource.As(&source);
    if (SUCCEEDED(hr)) {
        D3D11_TEXTURE2D_DESC sourceDesc{}; source->GetDesc(&sourceDesc);
        const XrRect2Di crop = captureCrop(cap);
        if (crop.extent.width <= 0 || crop.extent.height <= 0) {
            cap.duplication->ReleaseFrame();
            return cap.frameSrv != nullptr;
        }
        // Keep only the game client area in VRAM instead of copying the entire
        // monitor every frame. This reduces copy bandwidth substantially.
        D3D11_TEXTURE2D_DESC desc = sourceDesc;
        desc.Width = static_cast<UINT>(crop.extent.width);
        desc.Height = static_cast<UINT>(crop.extent.height);
        bool recreate = !cap.frameTexture || !cap.frameSrv;
        if (cap.frameTexture) {
            D3D11_TEXTURE2D_DESC oldDesc{}; cap.frameTexture->GetDesc(&oldDesc);
            recreate = recreate || oldDesc.Width!=desc.Width || oldDesc.Height!=desc.Height || oldDesc.Format!=desc.Format;
        }
        if (recreate) {
            cap.frameSrv.Reset(); cap.frameTexture.Reset();
            desc.Usage=D3D11_USAGE_DEFAULT; desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
            desc.CPUAccessFlags=0; desc.MiscFlags=0;
            hr=device->CreateTexture2D(&desc,nullptr,&cap.frameTexture);
            if (SUCCEEDED(hr)) hr=device->CreateShaderResourceView(cap.frameTexture.Get(),nullptr,&cap.frameSrv);
        }
        if (SUCCEEDED(hr) && cap.frameTexture && cap.frameSrv) {
            D3D11_BOX sourceBox{};
            sourceBox.left = static_cast<UINT>(crop.offset.x);
            sourceBox.top = static_cast<UINT>(crop.offset.y);
            sourceBox.front = 0;
            sourceBox.right = sourceBox.left + static_cast<UINT>(crop.extent.width);
            sourceBox.bottom = sourceBox.top + static_cast<UINT>(crop.extent.height);
            sourceBox.back = 1;
            context->CopySubresourceRegion(cap.frameTexture.Get(), 0, 0, 0, 0, source.Get(), 0, &sourceBox);
        }
    }
    cap.duplication->ReleaseFrame();
    if (FAILED(hr)) { std::cerr << "Game capture frame copy failed: 0x" << std::hex << hr << std::dec << "\n"; return cap.frameSrv!=nullptr; }
    return cap.frameSrv!=nullptr;
}
static XrRect2Di captureCrop(const WindowCapture& cap) {
    const int l=std::max(cap.clientScreen.left,cap.outputRect.left)-cap.outputRect.left;
    const int t=std::max(cap.clientScreen.top,cap.outputRect.top)-cap.outputRect.top;
    const int r=std::min(cap.clientScreen.right,cap.outputRect.right)-cap.outputRect.left;
    const int b=std::min(cap.clientScreen.bottom,cap.outputRect.bottom)-cap.outputRect.top;
    return {{l,t},{std::max(0,r-l),std::max(0,b-t)}};
}
struct CaptureConstants { float crop[4]; float flags[4]; };

int main(int argc, char** argv) try {
    const std::string requestedProcess = argc > 1 ? argv[1] : "VIctory-NVIDIA";
    WindowCapture gameCapture;
    gameCapture.processName.assign(requestedProcess.begin(), requestedProcess.end());
    std::cout << "VIctory VR / OpenXR D3D11 game-window theater\n"
              << "Monoscopic source policy: one captured game image shared by both eyes.\n"
              << "Target window title contains: " << requestedProcess << "\n"
              << "Press Ctrl+C in this console to exit.\n";

    uint32_t extCount = 0;
    check(xrEnumerateInstanceExtensionProperties(nullptr, 0, &extCount, nullptr), "enumerate extensions");
    std::vector<XrExtensionProperties> exts(extCount, {XR_TYPE_EXTENSION_PROPERTIES});
    check(xrEnumerateInstanceExtensionProperties(nullptr, extCount, &extCount, exts.data()), "read extensions");
    auto hasExt = [&](const char* n) { return std::any_of(exts.begin(), exts.end(), [&](const auto& e){ return std::strcmp(e.extensionName,n)==0; }); };
    if (!hasExt(XR_KHR_D3D11_ENABLE_EXTENSION_NAME)) throw std::runtime_error("OpenXR runtime does not expose XR_KHR_D3D11_enable.");

    XrInstanceCreateInfo ici{XR_TYPE_INSTANCE_CREATE_INFO};
    std::strncpy(ici.applicationInfo.applicationName, "VIctory VR Theater", XR_MAX_APPLICATION_NAME_SIZE-1);
    ici.applicationInfo.applicationVersion = 1;
    std::strncpy(ici.applicationInfo.engineName, "VIctory-NVIDIA", XR_MAX_ENGINE_NAME_SIZE-1);
    ici.applicationInfo.engineVersion = 1;
    // Some installed OpenXR runtimes (including older SteamVR builds) expose
    // OpenXR 1.0 but reject the newer API version advertised by recent headers.
    // Try the header's current version first, then retry with the 1.0 baseline.
    const char* enabledExts[] = { XR_KHR_D3D11_ENABLE_EXTENSION_NAME };
    ici.enabledExtensionCount = 1; ici.enabledExtensionNames = enabledExts;
    XrInstance instance{XR_NULL_HANDLE};
    ici.applicationInfo.apiVersion = XR_CURRENT_API_VERSION;
    XrResult createResult = xrCreateInstance(&ici, &instance);
    if (createResult == XR_ERROR_API_VERSION_UNSUPPORTED) {
        std::cout << "Runtime rejected OpenXR API "
                  << XR_VERSION_MAJOR(XR_CURRENT_API_VERSION) << "."
                  << XR_VERSION_MINOR(XR_CURRENT_API_VERSION) << "."
                  << XR_VERSION_PATCH(XR_CURRENT_API_VERSION)
                  << "; retrying with OpenXR 1.0.0 compatibility.\n";
        ici.applicationInfo.apiVersion = XR_MAKE_VERSION(1, 0, 0);
        createResult = xrCreateInstance(&ici, &instance);
    }
    if (XR_FAILED(createResult)) {
        std::cerr << "xrCreateInstance failed for requested API "
                  << XR_VERSION_MAJOR(ici.applicationInfo.apiVersion) << "."
                  << XR_VERSION_MINOR(ici.applicationInfo.apiVersion) << "."
                  << XR_VERSION_PATCH(ici.applicationInfo.apiVersion)
                  << " with result " << createResult << "\n";
    }
    check(createResult, "create OpenXR instance");

    XrSystemGetInfo sgi{XR_TYPE_SYSTEM_GET_INFO}; sgi.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
    XrSystemId system{XR_NULL_SYSTEM_ID}; check(xrGetSystem(instance, &sgi, &system), "find HMD");
    XrSystemProperties props{XR_TYPE_SYSTEM_PROPERTIES}; check(xrGetSystemProperties(instance, system, &props), "get HMD properties");
    std::cout << "Headset/runtime system: " << props.systemName << "\n";

    PFN_xrGetD3D11GraphicsRequirementsKHR getReq{};
    check(xrGetInstanceProcAddr(instance, "xrGetD3D11GraphicsRequirementsKHR", reinterpret_cast<PFN_xrVoidFunction*>(&getReq)), "load D3D11 requirements function");
    XrGraphicsRequirementsD3D11KHR req{XR_TYPE_GRAPHICS_REQUIREMENTS_D3D11_KHR};
    check(getReq(instance, system, &req), "query D3D11 requirements");

    ComPtr<IDXGIFactory1> factory; hrcheck(CreateDXGIFactory1(IID_PPV_ARGS(&factory)), "create DXGI factory");
    ComPtr<IDXGIAdapter1> adapter;
    for (UINT i=0; factory->EnumAdapters1(i, &adapter) != DXGI_ERROR_NOT_FOUND; ++i) {
        DXGI_ADAPTER_DESC1 d{}; adapter->GetDesc1(&d);
        if (d.AdapterLuid.LowPart == req.adapterLuid.LowPart && d.AdapterLuid.HighPart == req.adapterLuid.HighPart) break;
        adapter.Reset();
    }
    if (!adapter) throw std::runtime_error("Could not find the GPU adapter required by the active OpenXR runtime.");
    ComPtr<ID3D11Device> device; ComPtr<ID3D11DeviceContext> context;
    D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_12_1,D3D_FEATURE_LEVEL_12_0,D3D_FEATURE_LEVEL_11_1,D3D_FEATURE_LEVEL_11_0}; D3D_FEATURE_LEVEL chosen{};
    hrcheck(D3D11CreateDevice(adapter.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
        levels, static_cast<UINT>(std::size(levels)), D3D11_SDK_VERSION, &device, &chosen, &context), "create D3D11 device");
    if (chosen < req.minFeatureLevel) throw std::runtime_error("D3D11 device feature level is below the OpenXR runtime minimum.");

    XrGraphicsBindingD3D11KHR binding{XR_TYPE_GRAPHICS_BINDING_D3D11_KHR}; binding.device = device.Get();
    XrSessionCreateInfo sci{XR_TYPE_SESSION_CREATE_INFO}; sci.next = &binding; sci.systemId = system;
    XrSession session{XR_NULL_HANDLE}; check(xrCreateSession(instance, &sci, &session), "create D3D11 OpenXR session");
    XrReferenceSpaceCreateInfo rsci{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
    rsci.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL;
    rsci.poseInReferenceSpace.orientation.w = 1.0f;
    XrSpace space{XR_NULL_HANDLE}; check(xrCreateReferenceSpace(session, &rsci, &space), "create LOCAL tracking space");
    // VIEW space makes the theater quad head-locked: it stays at the same
    // position and orientation relative to the headset, including translation.
    XrReferenceSpaceCreateInfo viewRsci{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
    viewRsci.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_VIEW;
    viewRsci.poseInReferenceSpace.orientation.w = 1.0f;
    XrSpace viewSpace{XR_NULL_HANDLE};
    check(xrCreateReferenceSpace(session, &viewRsci, &viewSpace), "create VIEW theater space");

    uint32_t viewCount=0;
    check(xrEnumerateViewConfigurationViews(instance, system, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, 0, &viewCount, nullptr), "count views");
    std::vector<XrViewConfigurationView> viewCfg(viewCount, {XR_TYPE_VIEW_CONFIGURATION_VIEW});
    check(xrEnumerateViewConfigurationViews(instance, system, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, viewCount, &viewCount, viewCfg.data()), "read view config");
    uint32_t fmtCount=0; check(xrEnumerateSwapchainFormats(session,0,&fmtCount,nullptr), "count formats");
    std::vector<int64_t> formats(fmtCount); check(xrEnumerateSwapchainFormats(session,fmtCount,&fmtCount,formats.data()), "read formats");
    // Select a color format actually advertised by this OpenXR runtime.
    // SteamVR/ALVR and Oculus runtimes commonly expose BGRA8 rather than RGBA8.
    const std::array<int64_t, 4> preferredFormats = {
        DXGI_FORMAT_R8G8B8A8_UNORM,
        DXGI_FORMAT_B8G8R8A8_UNORM,
        DXGI_FORMAT_R8G8B8A8_UNORM_SRGB,
        DXGI_FORMAT_B8G8R8A8_UNORM_SRGB
    };
    int64_t colorFormat = 0;
    for (const auto candidate : preferredFormats) {
        if (std::find(formats.begin(), formats.end(), candidate) != formats.end()) {
            colorFormat = candidate;
            break;
        }
    }
    if (colorFormat == 0) {
        std::cerr << "Runtime-advertised swapchain formats:";
        for (const auto format : formats) std::cerr << " " << format;
        std::cerr << "\n";
        throw std::runtime_error("Runtime exposes no supported 8-bit RGBA/BGRA swapchain format. See the numeric format list above.");
    }
    const char* formatName = "unknown";
    switch (colorFormat) {
        case DXGI_FORMAT_R8G8B8A8_UNORM: formatName = "DXGI_FORMAT_R8G8B8A8_UNORM"; break;
        case DXGI_FORMAT_B8G8R8A8_UNORM: formatName = "DXGI_FORMAT_B8G8R8A8_UNORM"; break;
        case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB: formatName = "DXGI_FORMAT_R8G8B8A8_UNORM_SRGB"; break;
        case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB: formatName = "DXGI_FORMAT_B8G8R8A8_UNORM_SRGB"; break;
    }
    std::cout << "Selected OpenXR swapchain format: " << formatName << " (" << colorFormat << ")\n";

    std::vector<EyeSwapchain> eyes(viewCount);
    for(uint32_t i=0;i<viewCount;++i){
        auto& e=eyes[i]; e.width=viewCfg[i].recommendedImageRectWidth; e.height=viewCfg[i].recommendedImageRectHeight;
        XrSwapchainCreateInfo ci{XR_TYPE_SWAPCHAIN_CREATE_INFO}; ci.usageFlags=XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_SAMPLED_BIT;
        ci.format=colorFormat; ci.sampleCount=viewCfg[i].recommendedSwapchainSampleCount; ci.width=e.width; ci.height=e.height;
        ci.faceCount=1; ci.arraySize=1; ci.mipCount=1;
        check(xrCreateSwapchain(session,&ci,&e.handle),"create eye swapchain");
        uint32_t n=0; check(xrEnumerateSwapchainImages(e.handle,0,&n,nullptr),"count swapchain images");
        e.images.resize(n); for(auto& im:e.images) im={XR_TYPE_SWAPCHAIN_IMAGE_D3D11_KHR};
        check(xrEnumerateSwapchainImages(e.handle,n,&n,reinterpret_cast<XrSwapchainImageBaseHeader*>(e.images.data())),"get swapchain images");
        for(auto& im:e.images){
            D3D11_TEXTURE2D_DESC texDesc{};
            im.texture->GetDesc(&texDesc);
            if ((texDesc.BindFlags & D3D11_BIND_RENDER_TARGET) == 0) {
                std::cerr << "OpenXR image lacks D3D11_BIND_RENDER_TARGET; bindFlags=0x"
                          << std::hex << texDesc.BindFlags << std::dec << "\n";
                throw std::runtime_error("OpenXR swapchain texture is not render-target capable.");
            }
            D3D11_RENDER_TARGET_VIEW_DESC rtvDesc{};
            // OpenXR may expose the underlying D3D11 texture as TYPELESS (27)
            // even though the negotiated swapchain format is typed (for example
            // R8G8B8A8_UNORM_SRGB = 29). RTVs must use the negotiated typed view
            // format, not the resource's typeless storage format.
            rtvDesc.Format = static_cast<DXGI_FORMAT>(colorFormat);
            if (texDesc.SampleDesc.Count > 1) {
                rtvDesc.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2DMS;
            } else {
                rtvDesc.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
                rtvDesc.Texture2D.MipSlice = 0;
            }
            ComPtr<ID3D11RenderTargetView> rtv;
            HRESULT rtvHr = device->CreateRenderTargetView(im.texture, &rtvDesc, &rtv);
            if (FAILED(rtvHr)) {
                std::cerr << "OpenXR texture details: " << texDesc.Width << "x" << texDesc.Height
                          << " resourceFormat=" << texDesc.Format << " rtvFormat=" << rtvDesc.Format
                          << " sampleCount=" << texDesc.SampleDesc.Count
                          << " bindFlags=0x" << std::hex << texDesc.BindFlags << std::dec << "\n";
                // Some runtimes expose compatible view formats but reject an explicit
                // descriptor. Try D3D11's resource-inferred default as a compatibility fallback.
                rtvHr = device->CreateRenderTargetView(im.texture, nullptr, &rtv);
            }
            hrcheck(rtvHr,"create swapchain RTV");
            e.rtvs.push_back(rtv);
        }
    }

    // A separate, single-image swapchain backs the monoscopic theater screen.
    // OpenXR's quad composition layer keeps this screen fixed in LOCAL space
    // while the runtime handles per-eye projection and head motion.
    TheaterSwapchain theater;
    XrSwapchainCreateInfo theaterCi{XR_TYPE_SWAPCHAIN_CREATE_INFO};
    theaterCi.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_SAMPLED_BIT;
    theaterCi.format = colorFormat;
    theaterCi.sampleCount = 1;
    theaterCi.width = theater.width;
    theaterCi.height = theater.height;
    theaterCi.faceCount = 1; theaterCi.arraySize = 1; theaterCi.mipCount = 1;
    check(xrCreateSwapchain(session, &theaterCi, &theater.handle), "create theater screen swapchain");
    uint32_t theaterImageCount = 0;
    check(xrEnumerateSwapchainImages(theater.handle, 0, &theaterImageCount, nullptr), "count theater screen images");
    theater.images.resize(theaterImageCount);
    for (auto& im : theater.images) im = {XR_TYPE_SWAPCHAIN_IMAGE_D3D11_KHR};
    check(xrEnumerateSwapchainImages(theater.handle, theaterImageCount, &theaterImageCount,
        reinterpret_cast<XrSwapchainImageBaseHeader*>(theater.images.data())), "get theater screen images");
    for (auto& im : theater.images) {
        D3D11_RENDER_TARGET_VIEW_DESC desc{};
        desc.Format = static_cast<DXGI_FORMAT>(colorFormat);
        desc.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
        desc.Texture2D.MipSlice = 0;
        ComPtr<ID3D11RenderTargetView> rtv;
        hrcheck(device->CreateRenderTargetView(im.texture, &desc, &rtv), "create theater screen RTV");
        theater.rtvs.push_back(rtv);
    }

    // Full-screen triangle shader: color bars, fine grid, center crosshair and border.
    // This is an intentionally obvious calibration image, not game capture.
    static constexpr char vsSource[] = R"HLSL(
struct VOut { float4 position : SV_POSITION; float2 uv : TEXCOORD0; };
VOut VSMain(uint id : SV_VertexID) {
    VOut o;
    float2 p = id == 0 ? float2(-1.0, -1.0) : (id == 1 ? float2(-1.0, 3.0) : float2(3.0, -1.0));
    o.position = float4(p, 0.0, 1.0);
    o.uv = float2((p.x + 1.0) * 0.5, (1.0 - p.y) * 0.5);
    return o;
}
)HLSL";
    static constexpr char psSource[] = R"HLSL(
Texture2D gameImage : register(t0);
SamplerState gameSampler : register(s0);
cbuffer CaptureParams : register(b0) { float4 crop; float4 flags; };
float4 PSMain(float4 position : SV_POSITION, float2 uv : TEXCOORD0) : SV_TARGET {
    if (flags.x > 0.5) return float4(gameImage.Sample(gameSampler, lerp(crop.xy, crop.zw, uv)).rgb, 1.0);
    float3 c;
    if (uv.x < 0.166) c = float3(0.95, 0.12, 0.10);
    else if (uv.x < 0.333) c = float3(0.10, 0.85, 0.20);
    else if (uv.x < 0.500) c = float3(0.10, 0.30, 0.98);
    else if (uv.x < 0.666) c = float3(0.95, 0.82, 0.10);
    else if (uv.x < 0.833) c = float3(0.85, 0.12, 0.85);
    else c = float3(0.10, 0.85, 0.88);
    float2 cell = abs(frac(uv * float2(24.0, 14.0)) - 0.5);
    float grid = step(0.485, max(cell.x, cell.y));
    c = lerp(c * 0.72, c, grid);
    float crossX = 1.0 - step(0.0025, abs(uv.x - 0.5));
    float crossY = 1.0 - step(0.0040, abs(uv.y - 0.5));
    c = lerp(c, float3(1.0, 1.0, 1.0), max(crossX, crossY));
    float edge = min(min(uv.x, 1.0-uv.x), min(uv.y, 1.0-uv.y));
    c = lerp(c, float3(1.0, 1.0, 1.0), 1.0 - step(0.008, edge));
    return float4(c, 1.0);
}
)HLSL";
    auto vsCode = compileShader(vsSource, "VSMain", "vs_5_0");
    auto psCode = compileShader(psSource, "PSMain", "ps_5_0");
    ComPtr<ID3D11VertexShader> theaterVs;
    ComPtr<ID3D11PixelShader> theaterPs;
    hrcheck(device->CreateVertexShader(vsCode->GetBufferPointer(), vsCode->GetBufferSize(), nullptr, &theaterVs), "create theater vertex shader");
    hrcheck(device->CreatePixelShader(psCode->GetBufferPointer(), psCode->GetBufferSize(), nullptr, &theaterPs), "create theater pixel shader");
    D3D11_SAMPLER_DESC samplerDesc{}; samplerDesc.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    samplerDesc.AddressU=D3D11_TEXTURE_ADDRESS_CLAMP; samplerDesc.AddressV=D3D11_TEXTURE_ADDRESS_CLAMP;
    samplerDesc.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP; samplerDesc.MaxLOD=D3D11_FLOAT32_MAX;
    ComPtr<ID3D11SamplerState> gameSampler;
    hrcheck(device->CreateSamplerState(&samplerDesc,&gameSampler), "create game capture sampler");
    D3D11_BUFFER_DESC cbDesc{}; cbDesc.ByteWidth=sizeof(CaptureConstants); cbDesc.Usage=D3D11_USAGE_DEFAULT;
    cbDesc.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
    ComPtr<ID3D11Buffer> captureConstants;
    hrcheck(device->CreateBuffer(&cbDesc,nullptr,&captureConstants), "create capture constants");
    D3D11_RASTERIZER_DESC rasterDesc{};
    rasterDesc.FillMode = D3D11_FILL_SOLID;
    rasterDesc.CullMode = D3D11_CULL_NONE;
    rasterDesc.DepthClipEnable = TRUE;
    ComPtr<ID3D11RasterizerState> theaterRaster;
    hrcheck(device->CreateRasterizerState(&rasterDesc, &theaterRaster), "create theater rasterizer");

    XrCompositionLayerQuad theaterLayer{XR_TYPE_COMPOSITION_LAYER_QUAD};
    theaterLayer.space = viewSpace;
    theaterLayer.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
    theaterLayer.pose.orientation.w = 1.0f; // Replaced with the initial HMD pose below.
    theaterLayer.pose.position = {0.0f, 0.0f, 0.0f};
    float screenDistance = 2.5f;
    float screenHeightOffset = 0.0f;
    float screenWidth = 2.4f;
    float screenHeight = screenWidth * 9.0f / 16.0f;
    theaterLayer.size = {screenWidth, screenHeight};
    // The theater quad is head-locked in XR_REFERENCE_SPACE_TYPE_VIEW.
    bool headMouseEnabled = false;
    bool headMouseNeedsBaseline = true;
    bool mouseInjectionWarningShown = false;
    float previousHeadYaw = 0.0f, previousHeadPitch = 0.0f;
    float mouseRemainderX = 0.0f, mouseRemainderY = 0.0f;
    // Increased default sensitivity; override with VICTORY_VR_MOUSE_SCALE (50-2000).
    float headMousePixelsPerRadian = 800.0f;
    if (const char* scale = std::getenv("VICTORY_VR_MOUSE_SCALE")) {
        try {
            const float parsed = std::stof(scale);
            if (std::isfinite(parsed) && parsed >= 50.0f && parsed <= 2000.0f) headMousePixelsPerRadian = parsed;
        } catch (...) {}
    }
    bool invertHorizontalMouseLook = false;
    if (const char* invert = std::getenv("VICTORY_VR_INVERT_X")) {
        invertHorizontalMouseLook = (std::string(invert) != "0" && std::string(invert) != "false" && std::string(invert) != "off");
    }
    theaterLayer.subImage.swapchain = theater.handle;
    theaterLayer.subImage.imageRect.offset = {0, 0};
    theaterLayer.subImage.imageRect.extent = {static_cast<int32_t>(theater.width), static_cast<int32_t>(theater.height)};
    theaterLayer.subImage.imageArrayIndex = 0;
    std::cout << "Theater screen ready: " << screenWidth << "m x " << screenHeight
              << ", " << screenDistance << "m ahead.\n"
              << "Hotkeys: F8 toggle headset mouse-look (while game is focused) | Ctrl+Alt+H recenter mouse-look.\n"
              << "Theater controls (Ctrl+Alt): R recenter screen | arrows move screen | PgUp/PgDn resize.\n"
              << "Mouse-look starts OFF. Enable VIctory F1 > MOUSE AND KEYBOARD and restart the game first.\n"
              << "Mouse-look scale: " << headMousePixelsPerRadian << " pixels/radian (Ctrl+Alt+[ / ] adjust; VICTORY_VR_MOUSE_SCALE can tune it).\n"
              << "Horizontal inversion: " << (invertHorizontalMouseLook ? "ON" : "OFF") << " (Ctrl+Alt+I toggles).\n"
              << "Audio: route Windows/game playback to the ALVR/SteamVR headset audio device.\n";

    enum : int { HK_RECENTER=1, HK_UP=2, HK_DOWN=3, HK_LEFT=4, HK_RIGHT=5, HK_LARGER=6, HK_SMALLER=7, HK_HEAD_MOUSE_RECENTER=9, HK_MOUSE_SENS_DOWN=10, HK_MOUSE_SENS_UP=11, HK_INVERT_X=12 };
    const UINT mods = MOD_CONTROL | MOD_ALT | MOD_NOREPEAT;
    auto addHotkey = [&](int id, UINT key, const char* label) {
        if (!RegisterHotKey(nullptr, id, mods, key))
            std::cerr << "Could not register hotkey " << label << " (Windows error " << GetLastError() << ").\n";
    };
    addHotkey(HK_RECENTER, 'R', "Ctrl+Alt+R");
    addHotkey(HK_UP, VK_UP, "Ctrl+Alt+Up");
    addHotkey(HK_DOWN, VK_DOWN, "Ctrl+Alt+Down");
    addHotkey(HK_LEFT, VK_LEFT, "Ctrl+Alt+Left");
    addHotkey(HK_RIGHT, VK_RIGHT, "Ctrl+Alt+Right");
    addHotkey(HK_LARGER, VK_PRIOR, "Ctrl+Alt+PageUp");
    addHotkey(HK_SMALLER, VK_NEXT, "Ctrl+Alt+PageDown");
    addHotkey(HK_HEAD_MOUSE_RECENTER, 'H', "Ctrl+Alt+H");
    addHotkey(HK_MOUSE_SENS_DOWN, VK_OEM_4, "Ctrl+Alt+[ (lower mouse sensitivity)");
    addHotkey(HK_MOUSE_SENS_UP, VK_OEM_6, "Ctrl+Alt+] (raise mouse sensitivity)");
    addHotkey(HK_INVERT_X, 'I', "Ctrl+Alt+I (toggle horizontal inversion)");
    XrSessionState state=XR_SESSION_STATE_UNKNOWN; bool running=true, sessionBegun=false; uint64_t frameNo=0;
    bool f8WasDown = false;
    while(running){
        // F8 toggles mouse-look only when the game window is focused.
        const bool f8Down = (GetAsyncKeyState(VK_F8) & 0x8000) != 0;
        const bool gameFocused = foregroundBelongsToGame(gameCapture.hwnd);
        if (gameFocused && f8Down && !f8WasDown) {
            headMouseEnabled = !headMouseEnabled;
            headMouseNeedsBaseline = true;
            mouseRemainderX = mouseRemainderY = 0.0f;
            std::cout << "Headset mouse-look "
                      << (headMouseEnabled ? "ENABLED" : "DISABLED")
                      << " (F8).\n";
        }
        f8WasDown = f8Down;

        MSG hotkeyMessage{};
        while (PeekMessageW(&hotkeyMessage, nullptr, WM_HOTKEY, WM_HOTKEY, PM_REMOVE)) {
            switch (hotkeyMessage.wParam) {
                case HK_RECENTER:
                    screenDistance = 2.5f;
                    screenHeightOffset = 0.0f;
                    std::cout << "Head-locked theater position reset.\n";
                    break;
                case HK_UP: screenHeightOffset += 0.10f; break;
                case HK_DOWN: screenHeightOffset -= 0.10f; break;
                case HK_LEFT: screenDistance = std::max(0.75f, screenDistance - 0.20f); break;
                case HK_RIGHT: screenDistance = std::min(8.0f, screenDistance + 0.20f); break;
                case HK_LARGER: screenWidth = std::min(5.0f, screenWidth + 0.20f); break;
                case HK_SMALLER: screenWidth = std::max(0.60f, screenWidth - 0.20f); break;
                case HK_HEAD_MOUSE_RECENTER:
                    headMouseNeedsBaseline = true;
                    mouseRemainderX = mouseRemainderY = 0.0f;
                    std::cout << "Headset mouse-look recentered. Hold your head facing the desired forward direction.\n";
                    break;
                case HK_MOUSE_SENS_DOWN:
                    headMousePixelsPerRadian = std::max(50.0f, headMousePixelsPerRadian - 100.0f);
                    std::cout << "Headset mouse sensitivity: " << headMousePixelsPerRadian << " px/rad\n";
                    break;
                case HK_MOUSE_SENS_UP:
                    headMousePixelsPerRadian = std::min(2000.0f, headMousePixelsPerRadian + 100.0f);
                    std::cout << "Headset mouse sensitivity: " << headMousePixelsPerRadian << " px/rad\n";
                    break;
                case HK_INVERT_X:
                    invertHorizontalMouseLook = !invertHorizontalMouseLook;
                    headMouseNeedsBaseline = true;
                    mouseRemainderX = mouseRemainderY = 0.0f;
                    std::cout << "Horizontal mouse-look inversion " << (invertHorizontalMouseLook ? "ON" : "OFF") << "\n";
                    break;
            }
            screenHeight = screenWidth * 9.0f / 16.0f;
            theaterLayer.size = {screenWidth, screenHeight};
            if (hotkeyMessage.wParam <= HK_SMALLER) {
                std::cout << "Theater: " << screenWidth << "m wide x " << screenHeight
                          << "m high, distance " << screenDistance << "m, height offset "
                          << screenHeightOffset << "m\n";
            }
        }
        XrEventDataBuffer ev{XR_TYPE_EVENT_DATA_BUFFER};
        while(xrPollEvent(instance,&ev)==XR_SUCCESS){
            if(ev.type==XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED){auto* s=reinterpret_cast<XrEventDataSessionStateChanged*>(&ev);state=s->state;
                if(state==XR_SESSION_STATE_READY&&!sessionBegun){XrSessionBeginInfo bi{XR_TYPE_SESSION_BEGIN_INFO};bi.primaryViewConfigurationType=XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;check(xrBeginSession(session,&bi),"begin headset session");sessionBegun=true;std::cout<<"Headset session ACTIVE.\n";}
                if(state==XR_SESSION_STATE_STOPPING&&sessionBegun){check(xrEndSession(session),"end session");sessionBegun=false;}
                if(state==XR_SESSION_STATE_EXITING||state==XR_SESSION_STATE_LOSS_PENDING)running=false;
            } else if(ev.type==XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING) running=false;
            ev={XR_TYPE_EVENT_DATA_BUFFER};
        }
        if(!sessionBegun){Sleep(10);continue;}
        XrFrameWaitInfo wi{XR_TYPE_FRAME_WAIT_INFO}; XrFrameState fs{XR_TYPE_FRAME_STATE}; check(xrWaitFrame(session,&wi,&fs),"wait frame");
        XrFrameBeginInfo fbi{XR_TYPE_FRAME_BEGIN_INFO}; check(xrBeginFrame(session,&fbi),"begin frame");
        XrViewState vs{XR_TYPE_VIEW_STATE}; std::vector<XrView> views(viewCount,{XR_TYPE_VIEW});
        XrViewLocateInfo vli{XR_TYPE_VIEW_LOCATE_INFO};vli.viewConfigurationType=XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;vli.displayTime=fs.predictedDisplayTime;vli.space=space;
        uint32_t outCount=0; check(xrLocateViews(session,&vli,&vs,viewCount,&outCount,views.data()),"locate eye views");
        const bool poseValid = outCount > 0 &&
            (vs.viewStateFlags & XR_VIEW_STATE_POSITION_VALID_BIT) &&
            (vs.viewStateFlags & XR_VIEW_STATE_ORIENTATION_VALID_BIT);
        if (poseValid) {
            const auto& a=views[0].pose; const auto& b=views[outCount-1].pose;
            XrVector3f p{(a.position.x+b.position.x)*0.5f,(a.position.y+b.position.y)*0.5f,(a.position.z+b.position.z)*0.5f};
            const auto q=a.orientation;
            if (headMouseEnabled) {
                // Derive yaw/pitch from the headset forward vector, then send only the
                // frame-to-frame angular delta as relative mouse movement. The game's
                // existing MNK layer converts this cursor delta into its camera/right-stick input.
                const float fx = -2.0f * (q.x*q.z + q.w*q.y);
                const float fy = -2.0f * (q.y*q.z - q.w*q.x);
                const float fz = -(1.0f - 2.0f * (q.x*q.x + q.y*q.y));
                const float yaw = std::atan2(-fx, -fz);
                const float pitch = std::atan2(fy, std::sqrt(fx*fx + fz*fz));
                if (!foregroundBelongsToGame(gameCapture.hwnd)) {
                    headMouseNeedsBaseline = true;
                    mouseRemainderX = mouseRemainderY = 0.0f;
                } else if (headMouseNeedsBaseline) {
                    previousHeadYaw = yaw;
                    previousHeadPitch = pitch;
                    mouseRemainderX = mouseRemainderY = 0.0f;
                    headMouseNeedsBaseline = false;
                } else {
                    const float yawDelta = wrapRadians(yaw - previousHeadYaw);
                    const float pitchDelta = pitch - previousHeadPitch;
                    previousHeadYaw = yaw;
                    previousHeadPitch = pitch;
                    // Preserve fractional pixels so very slow, smooth head turns do not vanish.
                    const float horizontalSign = invertHorizontalMouseLook ? 1.0f : -1.0f;
                    const float requestedX = horizontalSign * yawDelta * headMousePixelsPerRadian + mouseRemainderX;
                    const float requestedY = -pitchDelta * headMousePixelsPerRadian + mouseRemainderY;
                    const LONG dx = static_cast<LONG>(std::clamp(std::lround(requestedX), -80L, 80L));
                    const LONG dy = static_cast<LONG>(std::clamp(std::lround(requestedY), -80L, 80L));
                    mouseRemainderX = requestedX - static_cast<float>(dx);
                    mouseRemainderY = requestedY - static_cast<float>(dy);
                    if ((dx != 0 || dy != 0) && !sendRelativeMouse(gameCapture.hwnd, dx, dy)) {
                        headMouseNeedsBaseline = true;
                        mouseRemainderX = mouseRemainderY = 0.0f;
                        if (!mouseInjectionWarningShown) {
                            std::cerr << "Headset mouse-look could not inject mouse movement (Windows error "
                                      << GetLastError() << "). Check game/helper privilege levels and game focus.\n";
                            mouseInjectionWarningShown = true;
                        }
                    }
                }
            }
            // VIEW-space quad follows headset yaw, pitch, roll and translation.
            // Negative Z is forward in OpenXR view space; identity orientation
            // keeps the screen squarely in front of the user's gaze.
            theaterLayer.pose.position = {0.0f, screenHeightOffset, -screenDistance};
            theaterLayer.pose.orientation = {0.0f, 0.0f, 0.0f, 1.0f};
            if (frameNo % 120 == 0)
                std::cout<<"6DoF HMD-center approx m: ["<<p.x<<", "<<p.y<<", "<<p.z<<"] quat ["<<q.x<<", "<<q.y<<", "<<q.z<<", "<<q.w<<"]\n";
        }
        std::vector<XrCompositionLayerProjectionView> proj(viewCount,{XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW});
        const float clear[4]={0.012f,0.018f,0.032f,1.0f};
        for(uint32_t i=0;i<viewCount;++i){
            auto& e=eyes[i]; uint32_t idx=0; XrSwapchainImageAcquireInfo ai{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};check(xrAcquireSwapchainImage(e.handle,&ai,&idx),"acquire eye image");
            XrSwapchainImageWaitInfo swi{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};swi.timeout=XR_INFINITE_DURATION;check(xrWaitSwapchainImage(e.handle,&swi),"wait eye image");
            context->ClearRenderTargetView(e.rtvs[idx].Get(),clear);
            XrSwapchainImageReleaseInfo ri{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};check(xrReleaseSwapchainImage(e.handle,&ri),"release eye image");
            proj[i].pose=views[i].pose;proj[i].fov=views[i].fov;proj[i].subImage.swapchain=e.handle;
            proj[i].subImage.imageRect.offset={0,0};proj[i].subImage.imageRect.extent={(int32_t)e.width,(int32_t)e.height};proj[i].subImage.imageArrayIndex=0;
        }
        // Render one shared calibration image, then present it as a world-locked
        // OpenXR quad. The runtime projects the same source image to both eyes.
        uint32_t theaterIndex = 0;
        XrSwapchainImageAcquireInfo theaterAi{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
        check(xrAcquireSwapchainImage(theater.handle, &theaterAi, &theaterIndex), "acquire theater screen image");
        XrSwapchainImageWaitInfo theaterWi{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
        theaterWi.timeout = XR_INFINITE_DURATION;
        check(xrWaitSwapchainImage(theater.handle, &theaterWi), "wait theater screen image");
        const float theaterClear[4] = {0.015f, 0.020f, 0.030f, 1.0f};
        context->OMSetRenderTargets(1, theater.rtvs[theaterIndex].GetAddressOf(), nullptr);
        D3D11_VIEWPORT viewport{};
        viewport.Width = static_cast<float>(theater.width);
        viewport.Height = static_cast<float>(theater.height);
        viewport.MinDepth = 0.0f; viewport.MaxDepth = 1.0f;
        context->RSSetViewports(1, &viewport);
        context->RSSetState(theaterRaster.Get());
        context->ClearRenderTargetView(theater.rtvs[theaterIndex].Get(), theaterClear);
        context->IASetInputLayout(nullptr);
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->VSSetShader(theaterVs.Get(), nullptr, 0);
        context->PSSetShader(theaterPs.Get(), nullptr, 0);
        const bool hasGameFrame = updateWindowCapture(gameCapture, device.Get(), context.Get(), adapter.Get());
        CaptureConstants cp{};
        if (hasGameFrame && gameCapture.frameSrv) {
            cp.crop[0]=0.0f; cp.crop[1]=0.0f; cp.crop[2]=1.0f; cp.crop[3]=1.0f;
            cp.flags[0]=1.0f;
            ID3D11ShaderResourceView* srv=gameCapture.frameSrv.Get();
            context->PSSetShaderResources(0,1,&srv);
            ID3D11SamplerState* sampler=gameSampler.Get(); context->PSSetSamplers(0,1,&sampler);
            if (!gameCapture.announced) {
                std::wcout << L"Capturing window title match: " << gameCapture.processName << L"\n";
                gameCapture.announced=true;
            }
        } else if (frameNo % 180 == 0) {
            std::cout << "Waiting for window title containing: " << requestedProcess << "; showing calibration pattern meanwhile.\n";
        }
        context->UpdateSubresource(captureConstants.Get(),0,nullptr,&cp,0,0);
        ID3D11Buffer* cb=captureConstants.Get(); context->PSSetConstantBuffers(0,1,&cb);
        context->Draw(3, 0);
        ID3D11ShaderResourceView* nullSrv=nullptr; context->PSSetShaderResources(0,1,&nullSrv);
        context->OMSetRenderTargets(0, nullptr, nullptr);
        XrSwapchainImageReleaseInfo theaterRi{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
        check(xrReleaseSwapchainImage(theater.handle, &theaterRi), "release theater screen image");

        XrCompositionLayerProjection layer{XR_TYPE_COMPOSITION_LAYER_PROJECTION};layer.space=space;layer.viewCount=viewCount;layer.views=proj.data();
        XrCompositionLayerBaseHeader* layers[]={
            reinterpret_cast<XrCompositionLayerBaseHeader*>(&layer),
            reinterpret_cast<XrCompositionLayerBaseHeader*>(&theaterLayer)
        };
        XrFrameEndInfo fei{XR_TYPE_FRAME_END_INFO};fei.displayTime=fs.predictedDisplayTime;fei.environmentBlendMode=XR_ENVIRONMENT_BLEND_MODE_OPAQUE;fei.layerCount=2;fei.layers=layers;
        check(xrEndFrame(session,&fei),"submit headset frame"); ++frameNo;
    }
    UnregisterHotKey(nullptr, HK_RECENTER); UnregisterHotKey(nullptr, HK_UP);
    UnregisterHotKey(nullptr, HK_DOWN); UnregisterHotKey(nullptr, HK_LEFT);
    UnregisterHotKey(nullptr, HK_RIGHT); UnregisterHotKey(nullptr, HK_LARGER);
    UnregisterHotKey(nullptr, HK_SMALLER);
    UnregisterHotKey(nullptr, HK_HEAD_MOUSE_RECENTER);
    UnregisterHotKey(nullptr, HK_MOUSE_SENS_DOWN);
    UnregisterHotKey(nullptr, HK_MOUSE_SENS_UP);
    UnregisterHotKey(nullptr, HK_INVERT_X);
    if (gameCapture.duplication) gameCapture.duplication.Reset();
    if (theater.handle) xrDestroySwapchain(theater.handle);
    for(auto& e:eyes) if(e.handle) xrDestroySwapchain(e.handle);
    if(viewSpace) xrDestroySpace(viewSpace); if(space) xrDestroySpace(space); if(session) xrDestroySession(session); if(instance) xrDestroyInstance(instance);
    std::cout<<"OpenXR session closed cleanly.\n"; return 0;
} catch(const std::exception& e){std::cerr<<"VIctory VR headset startup failed: "<<e.what()<<"\n";MessageBoxA(nullptr,e.what(),"VIctory VR — OpenXR startup failed",MB_OK|MB_ICONERROR);return 1;}
