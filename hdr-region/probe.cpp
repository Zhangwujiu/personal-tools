#include "capture.h"
int main() {
    try {
        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        POINT pt{};
        GetCursorPos(&pt);
        Display d(MonitorFromPoint(pt, MONITOR_DEFAULTTOPRIMARY));
        auto rc=d.info.DesktopCoordinates;
        printf("HDR=%d ReferenceWhite=%.1f nits (scale %.3f) Peak=%.1f size=%ldx%ld\n",d.hdr,80*d.scale,d.scale,d.info.MaxLuminance,rc.right-rc.left,rc.bottom-rc.top);
        auto t=GetTickCount64();
        auto img=grab(d);
        // 仅检查捕获格式与像素数量，不保存或打印任何桌面内容。
        printf("Frame %ux%u format=%s elapsed=%llu ms\n",img.width,img.height,d.hdr?"FP16":"BGRA8",GetTickCount64()-t);
        return 0;
    } catch (const std::exception& e) { fprintf(stderr,"%s\n",e.what()); return 1; }
}
