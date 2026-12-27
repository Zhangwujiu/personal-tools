// 复用实际选区窗口的消息处理和绘图代码。只对本进程内的测试窗口设置选区，不向桌面发送输入。
#include "HdrRegion.cpp"
#include "test_pattern.h"
#include <dwmapi.h>

static void check_window() {
    Display display(MonitorFromPoint({0,0},MONITOR_DEFAULTTOPRIMARY));
    const RECT bounds=display.info.DesktopCoordinates;
    constexpr int w=3840,h=2160;
    if(!display.hdr || bounds.right-bounds.left!=w || bounds.bottom-bounds.top!=h)
        throw std::runtime_error("expected 4K HDR primary screen");

    // 用合成色阶图模拟顶部，底部使用按行变化的图案，能识别从底部取样的旧错误。
    const Image pattern=test_pattern();
    if(pattern.width!=960 || pattern.height!=310)throw std::runtime_error("test pattern size");
    Selection s;
    s.image={w,h,std::vector<uint32_t>(w*h)};
    for(int y=0;y<h;++y)for(int x=0;x<w;++x) {
        unsigned block=((x/48+y/31)%3)*18;
        s.image.pixels[y*w+x]=y<1240 ? pattern.pixels[(y/4)*960+x/4] :
            (0xff000000u | ((28+block)<<16) | ((35+(y&63))<<8) | (55+(y>>6)));
    }
    WNDCLASSW wc{};
    wc.hInstance=GetModuleHandleW(nullptr);
    wc.lpfnWndProc=on_event;
    wc.lpszClassName=L"HdrRegionPreviewCheck";
    if(!RegisterClassW(&wc))throw std::runtime_error("register");
    HWND win=CreateWindowExW(WS_EX_NOACTIVATE|WS_EX_TOPMOST|WS_EX_TOOLWINDOW,
        wc.lpszClassName,L"HDR Region preview check",WS_POPUP,bounds.left,bounds.top,w,h,
        nullptr,nullptr,wc.hInstance,&s);
    if(!win)throw std::runtime_error("test window");
    struct WindowGuard{HWND win;~WindowGuard(){DestroyWindow(win);}} guard{win};
    s.prepare(win);
    s.dragging=true;
    printf("Display %dx%d HDR white=%.1f nits DPI=%d\n",w,h,display.scale*80,s.dpi);
    // 上方三种尺寸、向左上反拖，以及靠近下沿的选区。首个尺寸用于回归测试取样方向。
    const RECT boxes[]={{500,118,3242,1050},{500,118,2544,789},{500,118,3838,1175},
                        {3242,1050,500,118},{3700,2120,1033,1636}};
    bool failed=false;
    for(const auto& box:boxes){
        s.from={box.left,box.top};
        on_event(win,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(box.right,box.bottom));
        if(!IsWindowVisible(win))ShowWindow(win,SW_SHOWNOACTIVATE);
        UpdateWindow(win);
        GdiFlush();
        check(DwmFlush(),"DWM");
        Sleep(45);
        const auto preview=grab(display);
        const auto r=s.rect();
        const auto crop=crop_image(s.image,r);
        int inside=0,wrong=0,oldMatches=0,outside=0,badMask=0;
        // 逐个像素对照预期裁剪结果，同时检查预览与旧版错行内容是否可区分。
        for(int y=r.top;y<r.bottom;++y)for(int x=r.left;x<r.right;++x){
            const auto pixel=preview.pixels[y*w+x];
            const auto previous=s.image.pixels[(h-r.bottom+y-r.top)*w+x];
            if((pixel^crop.pixels[inside])&0xffffff)++wrong;
            if(!((pixel^previous)&0xffffff))++oldMatches;
            ++inside;
        }
        // 跳过蓝色边框和尺寸牌所在的位置，检查原选区退回遮罩后的像素。
        for(int y=0;y<h;y+=7)for(int x=0;x<w;x+=7){
            if(x>=r.left-6&&x<r.right+6&&y>=r.top-6&&y<r.bottom+6)continue;
            if(x>=r.left-6&&x<=r.left+s.px(150)&&y<r.top&&y>=r.top-s.px(40))continue;
            const auto src=s.image.pixels[y*w+x];
            const auto dim=((src&0xfefefeu)>>1)+((src&0xfcfcfcu)>>2);
            if((preview.pixels[y*w+x]&0xffffff)!=dim)++badMask;
            ++outside;
        }
        printf("%ux%u %s inside_errors=%d/%d mask_errors=%d/%d old_row_matches=%.4f%%\n",
            crop.width,crop.height,box.left<box.right?"forward":"reverse",wrong,inside,
            badMask,outside,100.*oldMatches/inside);
        failed=failed||wrong||badMask;
    }
    if(failed)throw std::runtime_error("preview comparison failed");
}
int main(){
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    try{check_window();CoUninitialize();return 0;}
    catch(const std::exception& e){fprintf(stderr,"%s\n",e.what());CoUninitialize();return 1;}
}
