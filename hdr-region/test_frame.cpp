#include "output.h"
#include "test_pattern.h"
#include <wincodec.h>
#include <dwmapi.h>

// 在测试窗口显示已知像素，再检查 FP16 读回、PNG 和剪贴板 DIB 的像素。
static void run() {
    using namespace DirectX::PackedVector;
    Display screen(MonitorFromPoint({0,0},MONITOR_DEFAULTTOPRIMARY));
    if (!screen.hdr) throw std::runtime_error("not HDR");
    auto sample=test_pattern();
    auto r=screen.info.DesktopCoordinates;
    int px=(r.left+r.right-int(sample.width))/2, py=(r.top+r.bottom-int(sample.height))/2;
    HWND window=CreateWindowExW(WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW,L"STATIC",L"HDR color test",
        WS_POPUP,px,py,sample.width,sample.height,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    if (!window) throw std::runtime_error("test window");
    ComPtr<IDXGIFactory2> factory;
    check(CreateDXGIFactory1(IID_PPV_ARGS(&factory)), "factory");
    DXGI_SWAP_CHAIN_DESC1 desc{};
    desc.Width=sample.width;desc.Height=sample.height;
    desc.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;
    desc.SampleDesc.Count=1;desc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount=2; desc.SwapEffect=DXGI_SWAP_EFFECT_FLIP_DISCARD;
    ComPtr<IDXGISwapChain1> chain;
    check(factory->CreateSwapChainForHwnd(screen.device.Get(),window,&desc,nullptr,nullptr,&chain),"test swap chain");
    ComPtr<IDXGISwapChain3> swap;
    check(chain.As(&swap),"chain3");
    check(swap->SetColorSpace1(DXGI_COLOR_SPACE_RGB_FULL_G10_NONE_P709),"scRGB");
    std::vector<uint16_t> texture;
    texture.reserve(sample.pixels.size()*4);
    for(auto color:sample.pixels) {
        for(int shift:{16,8,0}) {
            float s=((color>>shift)&255)/255.f;
            float linear=s<=0.04045f?s/12.92f:std::pow((s+0.055f)/1.055f,2.4f);
            texture.push_back(XMConvertFloatToHalf(linear*screen.scale));
        }
        texture.push_back(XMConvertFloatToHalf(1.f));
    }
    ComPtr<ID3D11Texture2D> buffer;
    check(chain->GetBuffer(0,IID_PPV_ARGS(&buffer)),"surface");
    ShowWindow(window,SW_SHOWNOACTIVATE);
    for(int k=0;k<3;k++){
        screen.context->UpdateSubresource(buffer.Get(),0,nullptr,texture.data(),sample.width*8,0);
        check(chain->Present(1,0),"present");
        DwmFlush();
    }
    Sleep(160);
    auto actual=grab(screen);
    // 同一片显示区域再用 GDI 取样，作为普通 8 位读取的对照。
    HDC dc=GetDC(nullptr), mem=CreateCompatibleDC(dc);
    HBITMAP bmp=CreateCompatibleBitmap(dc,sample.width,sample.height);
    auto old=SelectObject(mem,bmp);
    BOOL ok=BitBlt(mem,0,0,sample.width,sample.height,dc,px,py,SRCCOPY);
    SelectObject(mem,old);
    BITMAPINFO bi{};
    bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth=sample.width;bi.bmiHeader.biHeight=-LONG(sample.height);
    bi.bmiHeader.biPlanes=1;bi.bmiHeader.biBitCount=32;
    std::vector<uint32_t> gdi(sample.pixels.size());
    ok=ok && GetDIBits(dc,bmp,0,sample.height,gdi.data(),&bi,DIB_RGB_COLORS);
    DeleteObject(bmp);DeleteDC(mem);ReleaseDC(nullptr,dc);
    DestroyWindow(window);
    if (!ok) throw std::runtime_error("GDI capture");
    // 校验真实捕获区域经过裁剪、PNG 编解码及剪贴板位图打包后的逐像素误差。测试不写入剪贴板或文件。
    LONG x0=px-r.left+11,y0=py-r.top+9;
    RECT area{x0,y0,x0+LONG(sample.width)-32,y0+LONG(sample.height)-25};
    auto crop=crop_image(actual,area);
    auto png=encode_png(crop);
    const auto dib=make_dib(crop);
    ComPtr<IWICImagingFactory> reader;
    check(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&reader)),"WIC read");
    ComPtr<IWICStream> stream;
    check(reader->CreateStream(&stream),"test stream");
    check(stream->InitializeFromMemory(png.data(),DWORD(png.size())),"input");
    ComPtr<IWICBitmapDecoder> reader_png;
    check(reader->CreateDecoderFromStream(stream.Get(),nullptr,WICDecodeMetadataCacheOnLoad,&reader_png),"PNG decoder");
    ComPtr<IWICBitmapFrameDecode> image;
    check(reader_png->GetFrame(0,&image),"decode");
    std::vector<uint32_t> decoded(crop.pixels.size());
    check(image->CopyPixels(nullptr,crop.width*4,UINT(decoded.size()*4),reinterpret_cast<BYTE*>(decoded.data())),"PNG pixels");
    int mismatch=0,png_errors=0;
    for(UINT y=0;y<crop.height;++y)for(UINT x=0;x<crop.width;++x) {
        uint32_t word;
        memcpy(&word,dib.data()+sizeof(BITMAPINFOHEADER)+4*(size_t(crop.height-1-y)*crop.width+x),4);
        auto expected=sample.pixels[(y+9)*sample.width+x+11];
        if(word!=expected)++mismatch;
        if(decoded[y*crop.width+x]!=expected)++png_errors;
    }
    printf("Compared pixels=%zu, clipboard DIB mismatches=%d, PNG mismatches=%d\n",crop.pixels.size(),mismatch,png_errors);
    if(mismatch||png_errors)throw std::runtime_error("crop mismatches");
    double total[2]{};
    int clipped[2]{},within[2]{},peak[2]{},count=0;
    for(UINT y=6;y<sample.height-6;++y) for(UINT x=6;x<sample.width-6;++x) {
        const size_t index=size_t(y)*sample.width+x;
        auto source=sample.pixels[index];
        uint32_t values[]={gdi[index],actual.pixels[size_t(py-r.top+y)*actual.width+px-r.left+x]};
        for (int n:{0,1}) {
            int max_error=0;
            for(int shift:{0,8,16}) {
                int err=std::abs(int((source>>shift)&255)-int((values[n]>>shift)&255));
                total[n]+=err;max_error=std::max(max_error,err);
            }
            if(max_error<=2) within[n]++;
            peak[n]=std::max(max_error,peak[n]);
            if((values[n]&0xffffff)==0xffffff) clipped[n]++;
        }
        ++count;
    }
    printf("White=%.1f nits sample=%ux%u count=%d\n",screen.scale*80,sample.width,sample.height,count);
    for(int n:{0,1}) printf("%s white=%.3f%% MAE=%.4f maxError=%d within2=%.3f%%\n",
        n?"FP16":"GDI",100.*clipped[n]/count,total[n]/(3*count),peak[n],100.*within[n]/count);
    if(total[1]/(3*count)>1.0 || within[1]<.98*count) throw std::runtime_error("color tolerance failed");
}
int main() {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    try {run(); CoUninitialize();return 0;}
    catch (const std::exception& ex) {fprintf(stderr,"%s\n",ex.what());return 1;}
}
