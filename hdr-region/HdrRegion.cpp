#include "output.h"
#include <windowsx.h>
#include <shellapi.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.System.h>
#include <cwctype>
#pragma comment(lib,"windowsapp.lib")

// 仅在系统请求截图时运行。选区与输出共用同一份已校正的像素。
struct Selection {
    Image image;
    HBITMAP background=nullptr;
    HDC canvas=nullptr;
    HGDIOBJ old=nullptr;
    HFONT font=nullptr;
    bool dragging=false,done=false;
    POINT from{},to{};
    int dpi=96;

    int px(int n) const {return MulDiv(n,dpi,96);}
    RECT rect() const {return {std::min(from.x,to.x),std::min(from.y,to.y),
                                std::max(from.x,to.x),std::max(from.y,to.y)};}
    POINT clamp_pos(LPARAM p)const{
        return {std::clamp(GET_X_LPARAM(p),0,int(image.width)),std::clamp(GET_Y_LPARAM(p),0,int(image.height))};
    }
    void prepare(HWND window) {
        dpi=GetDpiForWindow(window);
        font=CreateFontW(-px(14),0,0,0,FW_MEDIUM,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Microsoft YaHei UI");
        BITMAPINFO bi{};bi.bmiHeader=bitmap_header(image.width,image.height);
        bi.bmiHeader.biHeight=-LONG(image.height);
        canvas=CreateCompatibleDC(nullptr);
        void* ptr=nullptr;
        background=CreateDIBSection(canvas,&bi,DIB_RGB_COLORS,&ptr,nullptr,0);
        if(!canvas||!background||!ptr)throw std::runtime_error("screen preview");
        old=SelectObject(canvas,background);
        // 仅将预览的未选区域调暗，选中区域和文件使用未加遮罩的数据。
        auto* out=static_cast<uint32_t*>(ptr);
        for(auto p:image.pixels)*out++=0xff000000u+((p&0xfefefeu)>>1)+((p&0xfcfcfcu)>>2);
    }
    ~Selection() {
        if(canvas && old)SelectObject(canvas,old);
        if(background)DeleteObject(background);
        if(canvas)DeleteDC(canvas);
        if(font)DeleteObject(font);
    }
    void paint(HWND hwnd) {
        PAINTSTRUCT ps{};
        HDC dc=BeginPaint(hwnd,&ps);
        draw(dc);
        EndPaint(hwnd,&ps);
    }
    void draw(HDC dc) {
        int w=int(image.width),h=int(image.height);
        RECT r=rect();
        const int cw=r.right-r.left,ch=r.bottom-r.top;
        // 亮区单独绘制，避免拖动时同一位置被反复涂暗、再提亮。
        int saved=SaveDC(dc);
        if(saved && dragging && cw && ch)ExcludeClipRect(dc,r.left,r.top,r.right,r.bottom);
        BitBlt(dc,0,0,w,h,canvas,0,0,SRCCOPY);
        if(saved)RestoreDC(dc,saved);
        wchar_t status[100];
        int bar_w=px(376),bar_h=px(37),left=(w-bar_w)/2,top=px(21);
        if(dragging) {
            BITMAPINFO bi{};
            bi.bmiHeader=bitmap_header(w,h);bi.bmiHeader.biHeight=-h;
            if(cw&&ch) {
                // 预览与裁剪统一使用左上角原点。GDI 取局部 DIB 的源 Y 以底部为基准，
                // 必须用整图高度减去选区下边界，否则向下拖动会看到上方的内容。
                StretchDIBits(dc,r.left,r.top,cw,ch,r.left,h-r.bottom,cw,ch,image.pixels.data(),&bi,DIB_RGB_COLORS,SRCCOPY);
                HBRUSH stroke=CreateSolidBrush(RGB(25,185,216));
                for(int n=0;n<px(2);n++){InflateRect(&r,1,1);FrameRect(dc,&r,stroke);}
                DeleteObject(stroke);
            }
            swprintf_s(status,L"%d × %d px",cw,ch);
            bar_w=px(146);bar_h=px(30);
            left=std::clamp(int(r.left),0,std::max(0,w-bar_w));
            // 尺寸标签只放在选区外。上下都放不下时尝试左右，整屏框选时隐藏。
            if(r.top>=bar_h+px(6))top=r.top-bar_h-px(6);
            else if(r.bottom+bar_h+px(6)<=h)top=r.bottom+px(6);
            else if(r.right+bar_w+px(6)<=w){left=r.right+px(6);top=px(7);}
            else if(r.left>=bar_w+px(6)){left=r.left-bar_w-px(6);top=px(7);}
            else return;
        } else {
            wcscpy_s(status,L"拖动框选，松开复制并保存    ·    Esc 或右键取消");
        }
        RECT badge{left,top,left+bar_w,top+bar_h};
        HBRUSH brush=CreateSolidBrush(RGB(24,37,52));
        auto oldBrush=SelectObject(dc,brush);auto oldPen=SelectObject(dc,GetStockObject(NULL_PEN));
        RoundRect(dc,badge.left,badge.top,badge.right,badge.bottom,px(12),px(12));
        SelectObject(dc,oldPen);SelectObject(dc,oldBrush);DeleteObject(brush);
        auto prev=SelectObject(dc,font);
        SetTextColor(dc,RGB(255,255,255));SetBkMode(dc,TRANSPARENT);
        DrawTextW(dc,status,-1,&badge,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
        SelectObject(dc,prev);
    }
};

static LRESULT CALLBACK on_event(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
    if(msg==WM_NCCREATE)SetWindowLongPtrW(hwnd,GWLP_USERDATA,
        reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams));
    auto* s=reinterpret_cast<Selection*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
    if(!s)return DefWindowProcW(hwnd,msg,wp,lp);
    switch(msg){
        case WM_ERASEBKGND:return 1;
        case WM_PAINT:if(s->canvas)s->paint(hwnd);else ValidateRect(hwnd,nullptr);return 0;
        case WM_LBUTTONDOWN:
            s->from=s->to=s->clamp_pos(lp);s->dragging=true;
            SetCapture(hwnd);InvalidateRect(hwnd,nullptr,FALSE);return 0;
        case WM_MOUSEMOVE:
            if(s->dragging){s->to=s->clamp_pos(lp);InvalidateRect(hwnd,nullptr,FALSE);}
            return 0;
        case WM_LBUTTONUP:
            if(s->dragging){
                s->to=s->clamp_pos(lp);s->dragging=false;ReleaseCapture();
                const RECT r=s->rect();
                if(r.right-r.left>=2 && r.bottom-r.top>=2){
                    s->done=true; PostQuitMessage(0);
                }else InvalidateRect(hwnd,nullptr,FALSE);
            }
            return 0;
        case WM_KEYDOWN:if(wp!=VK_ESCAPE)return 0;[[fallthrough]];
        case WM_RBUTTONDOWN:case WM_CLOSE:case WM_TIMER:case WM_DISPLAYCHANGE:
            PostQuitMessage(0);return 0;
        case WM_ACTIVATE:
            if(LOWORD(wp)==WA_INACTIVE && !s->done)PostQuitMessage(0);
            return 0;
        case WM_CAPTURECHANGED:
            if(s->dragging)PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd,msg,wp,lp);
}

static void capture_rect(HINSTANCE instance){
    POINT pt{};
    GetCursorPos(&pt);
    Display display(MonitorFromPoint(pt,MONITOR_DEFAULTTOPRIMARY));
    const RECT bounds=display.info.DesktopCoordinates;
    Selection s;
    s.image=grab(display);
    WNDCLASSW wc{};
    wc.lpfnWndProc=on_event;wc.hInstance=instance;wc.hCursor=LoadCursorW(nullptr,IDC_CROSS);
    wc.lpszClassName=L"HdrRegionSelection";
    if(!RegisterClassW(&wc))throw std::runtime_error("register capture window");
    HWND hwnd=CreateWindowExW(WS_EX_TOPMOST|WS_EX_TOOLWINDOW,wc.lpszClassName,L"HDR Region",WS_POPUP,
        bounds.left,bounds.top,s.image.width,s.image.height,nullptr,nullptr,instance,&s);
    if(!hwnd)throw std::runtime_error("selection window");
    s.prepare(hwnd);
    // 无点击就不写入剪贴板或磁盘。切走窗口、右键、Esc、90 秒超时均可退出。
    if(!SetTimer(hwnd,1,90000,nullptr))throw std::runtime_error("cancel timer");
    ShowWindow(hwnd,SW_SHOW);SetForegroundWindow(hwnd);UpdateWindow(hwnd);
    MSG msg{};
    while(GetMessageW(&msg,nullptr,0,0)>0){TranslateMessage(&msg);DispatchMessageW(&msg);}
    KillTimer(hwnd,1);ShowWindow(hwnd,SW_HIDE);
    if(s.done) {
        const auto crop=crop_image(s.image,s.rect());
        const auto png=encode_png(crop);
        const auto saved=save_png(png);
        const bool copied=copy_image(hwnd,crop,png);
        if(!copied || saved.empty()){
            std::wstring text = copied ? L"截图已复制，但无法保存到图片文件夹。" :
                (saved.empty()?L"无法保存或复制截图，请重试。":L"剪贴板正被占用，截图已保存到\n"+saved);
            MessageBoxW(nullptr,text.c_str(),L"HDR Region",MB_OK|MB_ICONWARNING);
        }
    }
    DestroyWindow(hwnd);
}

// 录像和其他程序的专用请求仍交由微软截图工具，避免丢失原有的录屏功能。
static void launch_native(const std::wstring& uri) {
    using namespace winrt::Windows;
    System::LauncherOptions options;
    options.TargetApplicationPackageFamilyName(L"Microsoft.ScreenSketch_8wekyb3d8bbwe");
    if(!System::Launcher::LaunchUriAsync(Foundation::Uri(uri),options).get())
        throw std::runtime_error("Windows Snipping Tool");
}

int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,LPWSTR,int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32);
    try {
        winrt::init_apartment(winrt::apartment_type::multi_threaded);
        int count=0;
        auto args=CommandLineToArgvW(GetCommandLineW(),&count);
        std::wstring uri=args && count==2?args[1]:L"";
        LocalFree(args);
        if(count<1 || count>2)return 2;
        std::wstring lower=uri;
        std::transform(lower.begin(),lower.end(),lower.begin(),[](wchar_t ch){return wchar_t(towlower(ch));});
        if(!lower.empty() && lower.rfind(L"ms-screenclip:",0)!=0)return 2;
        // URI 只决定是否调用系统工具，不能指定保存路径、执行命令或无交互截图。
        if(lower.find(L"video")!=std::wstring::npos || lower.find(L"record")!=std::wstring::npos ||
           lower.find(L"discover")!=std::wstring::npos || lower.find(L"redirect-uri")!=std::wstring::npos ||
           lower.find(L"enabledmodes")!=std::wstring::npos){
            launch_native(uri);return 0;
        }
        HANDLE guard=CreateMutexW(nullptr,FALSE,L"Local\\HdrRegion.Selection");
        if(!guard || GetLastError()==ERROR_ALREADY_EXISTS)return 0;
        capture_rect(instance);CloseHandle(guard);
        return 0;
    }catch(const std::exception& e){
        std::string error=e.what();
        MessageBoxW(nullptr,(L"截图未完成，请从开始菜单打开系统截图工具。\n"+std::wstring(error.begin(),error.end())).c_str(),
            L"HDR Region",MB_OK|MB_ICONWARNING);
    }catch(...){MessageBoxW(nullptr,L"请从开始菜单打开系统截图工具。",L"HDR Region",MB_OK|MB_ICONWARNING);}
    return 1;
}
