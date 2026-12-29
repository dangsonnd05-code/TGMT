#import "PanoramaBridge.h"
#include "panorama_core.hpp"
#include <chrono>

@implementation PanoramaResult
@end

static UIImage *normalizeAndDownscaleImage(UIImage *image, CGFloat maxDim) {
    if (!image || image.size.width <= 0 || image.size.height <= 0) return nil;
    CGFloat w = image.size.width;
    CGFloat h = image.size.height;
    CGFloat scale = 1.0;
    if (maxDim > 0 && MAX(w, h) > maxDim) {
        scale = maxDim / MAX(w, h);
    }
    CGSize targetSize = CGSizeMake(MAX(1.0, floor(w * scale)), MAX(1.0, floor(h * scale)));
    UIGraphicsImageRendererFormat *fmt = [[UIGraphicsImageRendererFormat alloc] init];
    fmt.scale = 1.0;
    fmt.opaque = YES;
    UIGraphicsImageRenderer *renderer = [[UIGraphicsImageRenderer alloc] initWithSize:targetSize format:fmt];
    return [renderer imageWithActions:^(UIGraphicsImageRendererContext * _Nonnull ctx) {
        [image drawInRect:CGRectMake(0, 0, targetSize.width, targetSize.height)];
    }];
}

static BOOL uiImageToRgbaBuffer(UIImage *image, panorama::RgbaBuffer &outBuf) {
    UIImage *norm = normalizeAndDownscaleImage(image, 1600.0);
    if (!norm) return NO;
    CGImageRef cgImg = norm.CGImage;
    if (!cgImg) return NO;

    size_t width = CGImageGetWidth(cgImg);
    size_t height = CGImageGetHeight(cgImg);
    if (width == 0 || height == 0) return NO;

    outBuf.width = (int)width;
    outBuf.height = (int)height;
    outBuf.data.assign(width * height * 4, 0);

    CGColorSpaceRef colorSpace = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(
        outBuf.data.data(),
        width,
        height,
        8,
        width * 4,
        colorSpace,
        kCGImageAlphaNoneSkipLast | kCGBitmapByteOrder32Big);
    CGColorSpaceRelease(colorSpace);
    if (!ctx) return NO;

    CGContextDrawImage(ctx, CGRectMake(0, 0, width, height), cgImg);
    CGContextRelease(ctx);
    return YES;
}

static UIImage *rgbaBufferToUIImage(const panorama::RgbaBuffer &buf) {
    if (buf.width <= 0 || buf.height <= 0 || buf.data.empty()) return nil;

    CGDataProviderRef provider = CGDataProviderCreateWithData(NULL, buf.data.data(), buf.data.size(), NULL);
    CGColorSpaceRef colorSpace = CGColorSpaceCreateDeviceRGB();
    CGImageRef cgImg = CGImageCreate(
        buf.width,
        buf.height,
        8,
        32,
        buf.width * 4,
        colorSpace,
        kCGImageAlphaNoneSkipLast | kCGBitmapByteOrder32Big,
        provider,
        NULL,
        NO,
        kCGRenderingIntentDefault);

    UIImage *img = nil;
    if (cgImg) {
        UIGraphicsImageRendererFormat *fmt = [[UIGraphicsImageRendererFormat alloc] init];
        fmt.scale = 1.0;
        fmt.opaque = YES;
        UIGraphicsImageRenderer *renderer = [[UIGraphicsImageRenderer alloc]
            initWithSize:CGSizeMake(buf.width, buf.height) format:fmt];
        UIImage *temp = [UIImage imageWithCGImage:cgImg];
        img = [renderer imageWithActions:^(UIGraphicsImageRendererContext * _Nonnull ctx) {
            [temp drawAtPoint:CGPointZero];
        }];
        CGImageRelease(cgImg);
    }
    CGColorSpaceRelease(colorSpace);
    CGDataProviderRelease(provider);
    return img;
}

@implementation PanoramaBridge

+ (PanoramaResult *)stitchImages:(NSArray<UIImage *> *)images
                        autoCrop:(BOOL)autoCrop
                  waveCorrection:(BOOL)waveCorrection {
    PanoramaResult *res = [[PanoramaResult alloc] init];
    auto t0 = std::chrono::steady_clock::now();

    std::vector<panorama::RgbaBuffer> inputs;
    inputs.reserve(images.count);
    for (UIImage *im in images) {
        panorama::RgbaBuffer buf;
        if (uiImageToRgbaBuffer(im, buf)) {
            inputs.push_back(std::move(buf));
        }
    }

    panorama::RgbaBuffer rawOut;
    int code = panorama::stitchPanoramaRgba(inputs, 0, 1.0, waveCorrection == YES, rawOut);
    auto t1 = std::chrono::steady_clock::now();
    res.durationMs = (NSInteger)std::chrono::duration_cast<std::chrono::milliseconds>(t1 - t0).count();
    res.statusCode = code;

    if (code == 0) {
        res.rawImage = rgbaBufferToUIImage(rawOut);
        if (autoCrop) {
            panorama::RgbaBuffer croppedOut;
            if (panorama::autoCropBlackBordersRgba(rawOut, croppedOut)) {
                res.croppedImage = rgbaBufferToUIImage(croppedOut);
            }
        }
        if (!res.croppedImage) {
            res.croppedImage = res.rawImage;
        }
    }
    return res;
}

+ (nullable UIImage *)applyPostProcess:(UIImage *)image
                            brightness:(double)brightness
                              contrast:(double)contrast
                             sharpness:(double)sharpness {
    if (!image) return nil;
    panorama::RgbaBuffer srcBuf, outBuf;
    // Preserve full resolution up to max canvas size 2600px
    UIImage *norm = normalizeAndDownscaleImage(image, 2600.0);
    if (!norm || !norm.CGImage) return nil;

    size_t w = CGImageGetWidth(norm.CGImage);
    size_t h = CGImageGetHeight(norm.CGImage);
    srcBuf.width = (int)w;
    srcBuf.height = (int)h;
    srcBuf.data.assign(w * h * 4, 0);
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(srcBuf.data.data(), w, h, 8, w * 4, cs,
                                             kCGImageAlphaNoneSkipLast | kCGBitmapByteOrder32Big);
    CGColorSpaceRelease(cs);
    if (!ctx) return nil;
    CGContextDrawImage(ctx, CGRectMake(0, 0, w, h), norm.CGImage);
    CGContextRelease(ctx);

    if (!panorama::applyPostProcessRgba(srcBuf, brightness, contrast, sharpness, outBuf)) {
        return nil;
    }
    return rgbaBufferToUIImage(outBuf);
}

@end
