#pragma once
#include "capture.h"

// 构造固定的 960 × 310 sRGB 图案。三通道包含渐变、色块和非周期行标志，便于检查裁剪方向。
inline Image test_pattern() {
    Image sample{960,310,{}};
    sample.pixels.reserve(size_t(sample.width)*sample.height);
    for (UINT y=0; y<sample.height; ++y) {
        for (UINT x=0; x<sample.width; ++x) {
            const UINT red=x*255/(sample.width-1);
            const UINT green=y*255/(sample.height-1);
            const UINT blue=(x/30*17+y/19*23+y)%256;
            sample.pixels.push_back(0xff000000u | (red<<16) | (green<<8) | blue);
        }
    }
    return sample;
}
