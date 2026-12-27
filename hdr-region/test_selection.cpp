// 直接复用程序里的绘图与裁剪代码。测试使用合成色阶图，不操作用户的鼠标和剪贴板。
#include "HdrRegion.cpp"
#include "test_pattern.h"
#include <chrono>

int main() {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    Selection s;
    s.image=test_pattern();
    HWND win=CreateWindowW(L"STATIC",L"Preview test",WS_POPUP,0,0,960,310,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    s.prepare(win);
    HDC dc=CreateCompatibleDC(nullptr);
    auto w=s.image.width,h=s.image.height;
    BITMAPINFO bi{};bi.bmiHeader=bitmap_header(w,h);bi.bmiHeader.biHeight=-LONG(h);
    void* bits=nullptr;
    auto surface=CreateDIBSection(dc,&bi,DIB_RGB_COLORS,&bits,nullptr,0);
    auto base=SelectObject(dc,surface);
    uint32_t* p=static_cast<uint32_t*>(bits);
    int all_errors=0;
    // 正向、反向、顶部贴边、跨满整幅和窄条选区。每次重绘把预览像素与真实裁剪位置比较。
    const RECT boxes[]={{247,41,703,181},{781,289,338,137},{102,0,435,120},{0,0,960,310},{643,41,749,63}};
    for(int i=0;i<5;i++){
        auto b=boxes[i];
        s.dragging=true;
        s.from={b.left,b.top};s.to={b.right,b.bottom};
        auto r=s.rect();
        s.draw(dc);
        GdiFlush();
        int err=0,n=0;
        for(int y=r.top;y<r.bottom;++y)for(int x=r.left;x<r.right;++x){
            int k=y*w+x;
            if((p[k]&0xffffff)!=(s.image.pixels[k]&0xffffff))++err;
            ++n;
        }
        printf("case %d: visible pixel mismatch=%d/%d (%.2f%%)\n",i,err,n,100.*err/n);
        all_errors+=err;
        if(i==0||i==1||i==3){
            Image preview{w,h,std::vector<uint32_t>(p,p+size_t(w)*h)};
            for(auto& v:preview.pixels)v|=0xff000000;
            auto png=encode_png(preview);
            char filename[128];sprintf_s(filename,"preview_test_%d.png",i);
            FILE* f=nullptr;fopen_s(&f,filename,"wb");
            if(f){fwrite(png.data(),1,png.size(),f);fclose(f);}
        }
    }
    SelectObject(dc,base);DeleteObject(surface);

    // 4K 下在同一画布连续拖动。检查每个选中像素，并逐点抽检已移出选框的位置是否恢复遮罩。
    Selection moving;
    moving.image.width=3840;moving.image.height=2160;
    moving.image.pixels.resize(size_t(3840)*2160);
    for(int y=0;y<2160;++y)for(int x=0;x<3840;++x)
        moving.image.pixels[y*3840+x]=s.image.pixels[(y%h)*w+x%w];
    moving.prepare(win);
    moving.dragging=true;
    bi.bmiHeader=bitmap_header(3840,2160);bi.bmiHeader.biHeight=-2160;
    surface=CreateDIBSection(dc,&bi,DIB_RGB_COLORS,&bits,nullptr,0);
    base=SelectObject(dc,surface);
    p=static_cast<uint32_t*>(bits);
    double draw_ms=0;
    size_t samples=0,shaded=0,bad_selection=0,bad_shadow=0;
    constexpr int frames=84;
    for(int i=0;i<frames;++i){
        moving.from={1789,984};
        moving.to={LONG(1870+1800*std::cos(0.12*i)),LONG(1080+1020*std::sin(0.17*i))};
        RECT r=moving.rect();
        auto t=std::chrono::steady_clock::now();
        moving.draw(dc);GdiFlush();
        draw_ms+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t).count();
        for(int y=r.top;y<r.bottom;++y)for(int x=r.left;x<r.right;++x) {
            int k=y*3840+x;
            if((p[k]&0xffffff)!=(moving.image.pixels[k]&0xffffff))++bad_selection;
            ++samples;
        }
        for(int y=0;y<2160;y+=17)for(int x=0;x<3840;x+=13) {
            // 外侧边框与尺寸标签是预期绘制的区域，跳过它们。
            if(x>=r.left-6 && x<r.right+6 && y>=r.top-6 && y<r.bottom+6)continue;
            if(x>=r.left-8 && x<=r.left+moving.px(150) && (abs(y-r.top)<moving.px(48)||abs(y-r.bottom)<moving.px(48)))continue;
            int k=y*3840+x;
            uint32_t v=moving.image.pixels[k];
            uint32_t dark=((v&0xfefefeu)>>1)+((v&0xfcfcfcu)>>2);
            if((p[k]&0xffffff)!=dark)++bad_shadow;
            ++shaded;
        }
    }
    printf("3840x2160 DPI=%d frames=%d selected_errors=%zu/%zu outside_errors=%zu/%zu mean_draw_ms=%.2f\n",
        moving.dpi,frames,bad_selection,samples,bad_shadow,shaded,draw_ms/frames);
    if(bad_selection||bad_shadow)++all_errors;
    SelectObject(dc,base);DeleteObject(surface);DeleteDC(dc);DestroyWindow(win);
    return all_errors==0?0:1;
}
