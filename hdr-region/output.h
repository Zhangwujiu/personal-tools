#pragma once
#include "capture.h"
#include <shlobj.h>
#include <wincodec.h>
#include <cstring>
#pragma comment(lib,"uuid.lib")

// 选区使用屏幕的物理像素坐标，右、下边界不属于选区；复制时不做缩放。
inline Image crop_image(const Image& source, RECT box) {
    const UINT width=box.right-box.left, height=box.bottom-box.top;
    if(!width || !height || box.left<0 || box.top<0 || box.right>LONG(source.width) || box.bottom>LONG(source.height))
        throw std::runtime_error("invalid crop");
    Image crop{width,height,std::vector<uint32_t>(size_t(width)*height)};
    for(UINT row=0;row<height;++row)
        memcpy(crop.pixels.data()+size_t(row)*width,
               source.pixels.data()+size_t(row+box.top)*source.width+box.left,width*4ull);
    return crop;
}

// 用 Windows 自带的 WIC 无损编码，只对用户框选部分生成 PNG。
inline std::vector<BYTE> encode_png(const Image& img) {
    ComPtr<IWICImagingFactory> factory;
    check(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory)),"WIC");
    ComPtr<IStream> stream;
    check(CreateStreamOnHGlobal(nullptr,TRUE,&stream),"PNG buffer");
    ComPtr<IWICBitmapEncoder> encoder;
    check(factory->CreateEncoder(GUID_ContainerFormatPng,nullptr,&encoder),"PNG encoder");
    check(encoder->Initialize(stream.Get(),WICBitmapEncoderNoCache),"PNG initialization");
    ComPtr<IWICBitmapFrameEncode> frame;
    check(encoder->CreateNewFrame(&frame,nullptr),"PNG frame");
    check(frame->Initialize(nullptr),"PNG initialize");
    check(frame->SetSize(img.width,img.height),"image size");
    WICPixelFormatGUID format=GUID_WICPixelFormat32bppBGRA;
    check(frame->SetPixelFormat(&format),"PNG format");
    if(format!=GUID_WICPixelFormat32bppBGRA) throw std::runtime_error("PNG format substitution");
    ComPtr<IWICMetadataQueryWriter> metadata;
    if(SUCCEEDED(frame->GetMetadataQueryWriter(&metadata))) {
        PROPVARIANT value{}; value.vt=VT_UI1;value.bVal=0;
        metadata->SetMetadataByName(L"/sRGB/RenderingIntent",&value);
    }
    check(frame->WritePixels(img.height,img.width*4,img.width*img.height*4,
        reinterpret_cast<BYTE*>(const_cast<uint32_t*>(img.pixels.data()))),"write pixels");
    check(frame->Commit(),"PNG frame commit");
    check(encoder->Commit(),"PNG commit");
    STATSTG info{};
    check(stream->Stat(&info,STATFLAG_NONAME),"PNG size");
    std::vector<BYTE> data(info.cbSize.LowPart);
    check(stream->Seek({},STREAM_SEEK_SET,nullptr),"PNG seek");
    ULONG count=0;
    check(stream->Read(data.data(),info.cbSize.LowPart,&count),"read PNG");
    if(count!=data.size())throw std::runtime_error("incomplete PNG");
    return data;
}

// 使用图片库的系统截图文件夹，不覆盖同一秒内的已有文件。
inline std::wstring save_png(const std::vector<BYTE>& data) {
    PWSTR dir=nullptr;
    if(FAILED(SHGetKnownFolderPath(FOLDERID_Screenshots,KF_FLAG_CREATE,nullptr,&dir)))return {};
    std::wstring folder=dir;
    CoTaskMemFree(dir);
    SYSTEMTIME t{};
    GetLocalTime(&t);
    wchar_t label[96];
    swprintf_s(label,L"\\屏幕截图 %04u-%02u-%02u %02u%02u%02u",t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond);
    for(int i=0;i<100;++i){
        const auto path=folder+label+(i?L" ("+std::to_wstring(i)+L")":L"")+L".png";
        HANDLE file=CreateFileW(path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(file==INVALID_HANDLE_VALUE){
            if(GetLastError()==ERROR_FILE_EXISTS)continue;
            return {};
        }
        DWORD written=0;
        bool ok=WriteFile(file,data.data(),DWORD(data.size()),&written,nullptr) && written==data.size();
        CloseHandle(file);
        if(ok)return path;
        DeleteFileW(path.c_str()); // 仅回收本次创建但未写完整的文件。
        return {};
    }
    return {};
}

inline BITMAPINFOHEADER bitmap_header(UINT w,UINT h) {
    BITMAPINFOHEADER head{};
    head.biSize=sizeof(head);head.biPlanes=1;head.biBitCount=32;
    head.biWidth=LONG(w);head.biHeight=LONG(h);head.biSizeImage=w*h*4;
    return head;
}

// DIB 自下而上。兼容只读取传统位图的软件，同时提供原始 PNG。
inline std::vector<BYTE> make_dib(const Image& img) {
    auto h=bitmap_header(img.width,img.height);
    std::vector<BYTE> buf(sizeof(h)+h.biSizeImage);
    memcpy(buf.data(),&h,sizeof(h));
    for(UINT y=0;y<img.height;++y)
        memcpy(buf.data()+sizeof(h)+size_t(y)*img.width*4,
               img.pixels.data()+size_t(img.height-1-y)*img.width,img.width*4ull);
    return buf;
}

inline HGLOBAL global_copy(const std::vector<BYTE>& data) {
    HGLOBAL h=GlobalAlloc(GMEM_MOVEABLE,data.size());
    if(!h)return nullptr;
    void* p=GlobalLock(h);
    if(!p){GlobalFree(h);return nullptr;}
    memcpy(p,data.data(),data.size());GlobalUnlock(h);
    return h;
}

inline bool copy_image(HWND owner,const Image& img,const std::vector<BYTE>& png) {
    const UINT format=RegisterClipboardFormatW(L"PNG");
    HGLOBAL bitmap=global_copy(make_dib(img));
    if(!bitmap)return false;
    HGLOBAL encoded=format?global_copy(png):nullptr;
    for(int i=0;i<15;++i) {
        if(OpenClipboard(owner)){
            if(EmptyClipboard()) {
                if(SetClipboardData(CF_DIB,bitmap))bitmap=nullptr;
                if(encoded && SetClipboardData(format,encoded))encoded=nullptr;
            }
            CloseClipboard();
            break;
        }
        Sleep(20);
    }
    if(encoded)GlobalFree(encoded);
    const bool success=!bitmap;
    if(bitmap)GlobalFree(bitmap);
    return success;
}
