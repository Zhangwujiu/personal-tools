#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <dxgi1_6.h>
#include <d3d11.h>
#include <wrl/client.h>
#include <DirectXPackedVector.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <stdexcept>
#include <vector>
#include <string>

using Microsoft::WRL::ComPtr;

inline void check(HRESULT hr, const char* stage) {
    if (FAILED(hr)) {
        char text[180];
        sprintf_s(text, "%s (0x%08lX)", stage, static_cast<unsigned long>(hr));
        throw std::runtime_error(text);
    }
}

// 匹配当前输出的显示路径。系统白电平以 80 尼特为单位再乘 1000。
inline float sdr_white_scale(const wchar_t* device_name) {
    UINT32 np = 0, nm = 0;
    if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &np, &nm) != ERROR_SUCCESS)
        throw std::runtime_error("display path count");
    std::vector<DISPLAYCONFIG_PATH_INFO> paths(np);
    std::vector<DISPLAYCONFIG_MODE_INFO> modes(nm);
    if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &np, paths.data(), &nm, modes.data(), nullptr) != ERROR_SUCCESS)
        throw std::runtime_error("display paths");
    for (UINT i=0; i<np; ++i) {
        const auto& src = paths[i].sourceInfo;
        const auto& dst = paths[i].targetInfo;
        DISPLAYCONFIG_SOURCE_DEVICE_NAME name{};
        name.header = {DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME, sizeof(name), src.adapterId, src.id};
        if (DisplayConfigGetDeviceInfo(&name.header) || _wcsicmp(name.viewGdiDeviceName, device_name)) continue;
        DISPLAYCONFIG_SDR_WHITE_LEVEL white{};
        white.header = {DISPLAYCONFIG_DEVICE_INFO_GET_SDR_WHITE_LEVEL, sizeof(white), dst.adapterId, dst.id};
        if (!DisplayConfigGetDeviceInfo(&white.header) && white.SDRWhiteLevel)
            return white.SDRWhiteLevel / 1000.0f;
    }
    throw std::runtime_error("missing SDR white level");
}

struct Display {
    DXGI_OUTPUT_DESC1 info{};
    ComPtr<IDXGIOutput6> output;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    bool hdr = false;
    float scale = 1;
    // 按鼠标所在屏选择其实际输出显卡，兼容笔记本的独显和核显。
    explicit Display(HMONITOR monitor) {
        ComPtr<IDXGIFactory1> factory;
        check(CreateDXGIFactory1(IID_PPV_ARGS(&factory)), "DXGI factory");
        for (UINT a=0;;++a) {
            ComPtr<IDXGIAdapter1> adapter;
            HRESULT hr = factory->EnumAdapters1(a, &adapter);
            if (hr==DXGI_ERROR_NOT_FOUND) break;
            check(hr, "adapter");
            for (UINT b=0;;++b) {
                ComPtr<IDXGIOutput> candidate;
                hr = adapter->EnumOutputs(b,&candidate);
                if (hr==DXGI_ERROR_NOT_FOUND) break;
                check(hr, "output");
                DXGI_OUTPUT_DESC desc{};
                check(candidate->GetDesc(&desc), "output description");
                if (!desc.AttachedToDesktop || desc.Monitor!=monitor) continue;
                check(candidate.As(&output), "output interface");
                check(output->GetDesc1(&info), "color space");
                hdr = info.ColorSpace==DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020;
                if (hdr) scale=sdr_white_scale(info.DeviceName);
                check(D3D11CreateDevice(adapter.Get(),D3D_DRIVER_TYPE_UNKNOWN,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                    nullptr,0,D3D11_SDK_VERSION,&device,nullptr,&context), "D3D11 device");
                return;
            }
        }
        throw std::runtime_error("no desktop output");
    }
};

struct Image {
    UINT width=0, height=0;
    std::vector<uint32_t> pixels;
};

// sRGB 编码表只做一次。HDR 的线性像素先除以当前屏的实际 SDR 白电平，再编码到 8 位。
inline uint8_t encode_srgb(float linear) {
    if (!(linear > 0)) return 0;
    if (linear >= 1) return 255;
    float coded = linear <= 0.0031308f ? 12.92f * linear : 1.055f * std::pow(linear,1.0f/2.4f)-0.055f;
    return static_cast<uint8_t>(coded*255.f+0.5f);
}

inline Image grab(Display& display) {
    ComPtr<IDXGIOutputDuplication> duplication;
    DXGI_FORMAT fmt = display.hdr ? DXGI_FORMAT_R16G16B16A16_FLOAT : DXGI_FORMAT_B8G8R8A8_UNORM;
    check(display.output->DuplicateOutput1(display.device.Get(),0,1,&fmt,&duplication), "DuplicateOutput1");
    DXGI_OUTDUPL_FRAME_INFO frame_info{};
    ComPtr<IDXGIResource> resource;
    // 拒绝只有鼠标更新的空帧，最长等待 1.5 秒。
    const ULONGLONG deadline = GetTickCount64()+1500;
    for (;;) {
        if (GetTickCount64()>=deadline) throw std::runtime_error("no desktop frame");
        HRESULT hr = duplication->AcquireNextFrame(120,&frame_info,&resource);
        if (hr == DXGI_ERROR_WAIT_TIMEOUT) continue;
        check(hr, "desktop frame");
        if (frame_info.LastPresentTime.QuadPart && resource) break;
        resource.Reset();
        duplication->ReleaseFrame();
    }
    ComPtr<ID3D11Texture2D> input, stage;
    check(resource.As(&input), "desktop texture");
    D3D11_TEXTURE2D_DESC desc{};
    input->GetDesc(&desc);
    if (desc.Format != fmt) throw std::runtime_error("unexpected desktop pixel format");
    auto rect=display.info.DesktopCoordinates;
    if (LONG(desc.Width)!=rect.right-rect.left || LONG(desc.Height)!=rect.bottom-rect.top)
        throw std::runtime_error("rotated desktop");
    desc.BindFlags=0;
    desc.MiscFlags=0;
    desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    desc.Usage=D3D11_USAGE_STAGING;
    check(display.device->CreateTexture2D(&desc,nullptr,&stage), "readback buffer");
    display.context->CopyResource(stage.Get(),input.Get());
    check(duplication->ReleaseFrame(), "release frame");
    D3D11_MAPPED_SUBRESOURCE mapped{};
    check(display.context->Map(stage.Get(),0,D3D11_MAP_READ,0,&mapped), "readback");
    Image image{desc.Width,desc.Height,{}};
    image.pixels.resize(size_t(desc.Width)*desc.Height);
    uint8_t lut[65536]{};
    if (display.hdr) {
        for (int i=0; i<32768; ++i)
            lut[i]=encode_srgb(DirectX::PackedVector::XMConvertHalfToFloat(static_cast<uint16_t>(i))/display.scale);
    }
    for (UINT y=0; y<desc.Height; ++y) {
        const BYTE* src = static_cast<const BYTE*>(mapped.pData)+size_t(mapped.RowPitch)*y;
        uint32_t* out = image.pixels.data()+size_t(y)*desc.Width;
        if (display.hdr) {
            const uint16_t* rgb=reinterpret_cast<const uint16_t*>(src);
            for (UINT x=0;x<desc.Width;++x,rgb+=4)
                out[x]=0xff000000u|(uint32_t(lut[rgb[0]])<<16)|(uint32_t(lut[rgb[1]])<<8)|lut[rgb[2]];
        } else {
            const auto* bgra = reinterpret_cast<const uint32_t*>(src);
            for (UINT x=0;x<desc.Width;++x) out[x]=bgra[x]|0xff000000u;
        }
    }
    display.context->Unmap(stage.Get(),0);
    return image;
}
