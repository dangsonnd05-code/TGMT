#pragma once

#include <cstdint>
#include <vector>

namespace panorama {

struct RgbaBuffer {
    int width = 0;
    int height = 0;
    std::vector<uint8_t> data; // 4 * width * height bytes in RGBA8888
};

/// Return codes match Android native-lib.cpp:
/// 0 = success, -1/-2 = invalid inputs, 1 = failed to match/stitch
int stitchPanoramaRgba(
    const std::vector<RgbaBuffer>& inputs,
    int featureType,
    double confThresh,
    bool waveCorrection,
    RgbaBuffer& outRgba);

bool autoCropBlackBordersRgba(
    const RgbaBuffer& srcRgba,
    RgbaBuffer& outRgba);

bool applyPostProcessRgba(
    const RgbaBuffer& srcRgba,
    double brightness,
    double contrast,
    double sharpness,
    RgbaBuffer& outRgba);

} // namespace panorama
