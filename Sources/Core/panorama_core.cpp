#include "panorama_core.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

#include <opencv2/calib3d.hpp>
#include <opencv2/core.hpp>
#include <opencv2/features2d.hpp>
#include <opencv2/imgproc.hpp>

namespace panorama {
namespace {

constexpr int kMaxCanvasDim = 2600;
constexpr int kMinGoodMatches = 10;
constexpr int kMinInliers = 8;

struct PairEdge {
    int to;
    cv::Mat hToFrom;
    int inliers;
};

cv::Rect findLargestInteriorRectangle(const cv::Mat& validMask) {
    int rows = validMask.rows;
    int cols = validMask.cols;
    if (rows == 0 || cols == 0) return cv::Rect(0, 0, 0, 0);

    std::vector<int> heights(cols, 0);
    int maxArea = 0;
    cv::Rect maxRect(0, 0, cols, rows);

    for (int r = 0; r < rows; ++r) {
        const uchar* rowPtr = validMask.ptr<uchar>(r);
        for (int c = 0; c < cols; ++c) {
            heights[c] = (rowPtr[c] != 0) ? heights[c] + 1 : 0;
        }

        std::vector<std::pair<int, int>> stack;
        stack.reserve(cols + 1);
        for (int c = 0; c <= cols; ++c) {
            int curH = (c < cols) ? heights[c] : 0;
            int start = c;
            while (!stack.empty() && stack.back().second > curH) {
                int idx = stack.back().first;
                int h = stack.back().second;
                stack.pop_back();
                int w = c - idx;
                int area = w * h;
                if (area > maxArea) {
                    maxArea = area;
                    maxRect = cv::Rect(idx, r - h + 1, w, h);
                }
                start = idx;
            }
            if (stack.empty() || stack.back().second < curH) {
                stack.emplace_back(start, curH);
            }
        }
    }

    return (maxArea > 0) ? maxRect : cv::Rect(0, 0, cols, rows);
}

cv::Rect computeAutoCropRect(const cv::Mat& srcMat, double minAreaFrac = 0.25) {
    int cols = srcMat.cols;
    int rows = srcMat.rows;
    if (rows <= 16 || cols <= 16) return cv::Rect(0, 0, cols, rows);

    double scale = std::min(1.0, 400.0 / std::max(cols, rows));
    int sw = std::max(1, static_cast<int>(std::lround(cols * scale)));
    int sh = std::max(1, static_cast<int>(std::lround(rows * scale)));

    cv::Mat small, gray, isBlack, padded, ffMask, exterior;
    cv::resize(srcMat, small, cv::Size(sw, sh), 0, 0, cv::INTER_AREA);

    if (small.channels() == 4) {
        cv::cvtColor(small, gray, cv::COLOR_RGBA2GRAY);
    } else if (small.channels() == 3) {
        cv::cvtColor(small, gray, cv::COLOR_BGR2GRAY);
    } else {
        gray = small;
    }

    cv::threshold(gray, isBlack, 6.0, 255.0, cv::THRESH_BINARY_INV);
    cv::copyMakeBorder(isBlack, padded, 1, 1, 1, 1, cv::BORDER_CONSTANT, cv::Scalar(255));
    ffMask = cv::Mat::zeros(padded.rows + 2, padded.cols + 2, CV_8UC1);
    cv::floodFill(padded, ffMask, cv::Point(0, 0), cv::Scalar(128));

    cv::Mat inner = padded(cv::Rect(1, 1, sw, sh));
    exterior = (inner == 128);
    if (cv::countNonZero(exterior) == 0) {
        return cv::Rect(0, 0, cols, rows);
    }

    cv::Mat kernel = cv::getStructuringElement(cv::MORPH_CROSS, cv::Size(3, 3));
    cv::dilate(exterior, exterior, kernel);
    cv::Mat validMask = (exterior == 0);

    cv::Rect smallRect = findLargestInteriorRectangle(validMask);
    int rx1 = std::min(cols - 1, std::max(0, static_cast<int>(std::ceil(smallRect.x / scale))));
    int ry1 = std::min(rows - 1, std::max(0, static_cast<int>(std::ceil(smallRect.y / scale))));
    int rx2 = std::max(rx1 + 1, std::min(cols, static_cast<int>(std::floor((smallRect.x + smallRect.width) / scale))));
    int ry2 = std::max(ry1 + 1, std::min(rows, static_cast<int>(std::floor((smallRect.y + smallRect.height) / scale))));

    int cw = rx2 - rx1;
    int ch = ry2 - ry1;
    if (cw >= 32 && ch >= 32 && static_cast<double>(cw) * ch >= minAreaFrac * cols * rows) {
        return cv::Rect(rx1, ry1, cw, ch);
    }
    if (minAreaFrac <= 0.0) {
        return cv::Rect(0, 0, 0, 0);
    }
    return cv::Rect(0, 0, cols, rows);
}

double cropAreaRatio(const cv::Mat& mat) {
    if (mat.empty()) return 0.0;
    cv::Rect r = computeAutoCropRect(mat, 0.0);
    return static_cast<double>(r.width) * r.height /
           (static_cast<double>(mat.cols) * mat.rows);
}

void cylindricalWarp(const cv::Mat& src, double focal, cv::Mat& dst, cv::Mat& dstMask) {
    int h = src.rows;
    int w = src.cols;
    float cx = w * 0.5f;
    float cy = h * 0.5f;
    float f = static_cast<float>(focal);

    cv::Mat mapX(h, w, CV_32FC1);
    cv::Mat mapY(h, w, CV_32FC1);
    dstMask = cv::Mat::zeros(h, w, CV_8UC1);

    for (int y = 0; y < h; ++y) {
        float* mx = mapX.ptr<float>(y);
        float* my = mapY.ptr<float>(y);
        uchar* mk = dstMask.ptr<uchar>(y);
        float hCyl = (y - cy) / f;
        for (int x = 0; x < w; ++x) {
            float theta = (x - cx) / f;
            float cosT = std::cos(theta);
            if (cosT > 0.05f) {
                float sx = f * (std::sin(theta) / cosT) + cx;
                float sy = f * (hCyl / cosT) + cy;
                mx[x] = sx;
                my[x] = sy;
                if (sx >= 1.0f && sx <= w - 2.0f && sy >= 1.0f && sy <= h - 2.0f) {
                    mk[x] = 255;
                }
            } else {
                mx[x] = -1.0f;
                my[x] = -1.0f;
            }
        }
    }
    cv::remap(src, dst, mapX, mapY, cv::INTER_LINEAR, cv::BORDER_CONSTANT, cv::Scalar(0, 0, 0));
}

bool isHomographySane(const cv::Mat& H, const cv::Size& srcSize) {
    if (H.empty() || H.rows != 3 || H.cols != 3) return false;
    double det = cv::determinant(H);
    if (std::isnan(det) || std::isinf(det) || det <= 0.12 || det > 8.5) {
        return false;
    }

    double w = static_cast<double>(srcSize.width);
    double h = static_cast<double>(srcSize.height);
    std::vector<cv::Point2f> srcCorners = {
        {0.0f, 0.0f},
        {static_cast<float>(w), 0.0f},
        {static_cast<float>(w), static_cast<float>(h)},
        {0.0f, static_cast<float>(h)}
    };
    std::vector<cv::Point2f> dstCorners;
    cv::perspectiveTransform(srcCorners, dstCorners, H);
    if (dstCorners.size() != 4) return false;

    double sign = 0.0;
    for (int k = 0; k < 4; ++k) {
        const auto& a = dstCorners[k];
        const auto& b = dstCorners[(k + 1) % 4];
        const auto& c = dstCorners[(k + 2) % 4];
        double cross = static_cast<double>(b.x - a.x) * (c.y - b.y) -
                       static_cast<double>(b.y - a.y) * (c.x - b.x);
        if (std::abs(cross) < 1e-3) return false;
        if (sign == 0.0) sign = cross;
        else if (sign * cross <= 0.0) return false;
    }
    return true;
}

bool tryMatchPair(
        const std::vector<cv::KeyPoint>& kpI,
        const cv::Mat& descI,
        const std::vector<cv::KeyPoint>& kpJ,
        const cv::Mat& descJ,
        const cv::Size& sizeJ,
        const cv::Ptr<cv::DescriptorMatcher>& matcher,
        float ratioThresh,
        cv::Mat& outHToFrom,
        int& outInliers) {

    std::vector<std::vector<cv::DMatch>> knnMatches;
    matcher->knnMatch(descJ, descI, knnMatches, 2);

    std::vector<cv::Point2f> ptsI, ptsJ;
    ptsI.reserve(knnMatches.size());
    ptsJ.reserve(knnMatches.size());

    for (const auto& pair : knnMatches) {
        if (pair.size() >= 2 && pair[0].distance < ratioThresh * pair[1].distance) {
            ptsJ.push_back(kpJ[pair[0].queryIdx].pt);
            ptsI.push_back(kpI[pair[0].trainIdx].pt);
        }
    }

    if (static_cast<int>(ptsI.size()) < kMinGoodMatches) {
        return false;
    }

    cv::Mat mask;
    cv::Mat H = cv::findHomography(ptsJ, ptsI, cv::RANSAC, 3.5, mask);
    if (H.empty()) return false;

    int inliers = cv::countNonZero(mask);
    if (inliers < kMinInliers || inliers < static_cast<int>(ptsI.size() * 0.20)) {
        return false;
    }

    if (!isHomographySane(H, sizeJ)) {
        return false;
    }

    outHToFrom = H;
    outInliers = inliers;
    return true;
}

bool runStitchPass(
        const std::vector<cv::Mat>& bgrImages,
        bool useCylindrical,
        int featureType,
        float ratioThresh,
        bool waveCorrection,
        cv::Mat& outBgr) {

    const int n = static_cast<int>(bgrImages.size());
    std::vector<cv::Mat> workImages;
    std::vector<cv::Mat> workMasks;
    workImages.reserve(n);
    workMasks.reserve(n);

    if (useCylindrical) {
        int maxDim = 0;
        for (const auto& im : bgrImages) {
            maxDim = std::max(maxDim, std::max(im.cols, im.rows));
        }
        double focal = 0.85 * static_cast<double>(maxDim);
        for (const auto& im : bgrImages) {
            cv::Mat wIm, wMk;
            cylindricalWarp(im, focal, wIm, wMk);
            workImages.push_back(wIm);
            workMasks.push_back(wMk);
        }
    } else {
        for (const auto& im : bgrImages) {
            workImages.push_back(im);
            workMasks.emplace_back(im.rows, im.cols, CV_8UC1, cv::Scalar(255));
        }
    }

    cv::Ptr<cv::Feature2D> detector;
    cv::Ptr<cv::DescriptorMatcher> matcher;
    if (featureType == 1) {
        detector = cv::SIFT::create(1600);
        matcher = cv::DescriptorMatcher::create(cv::DescriptorMatcher::BRUTEFORCE);
    } else {
        detector = cv::ORB::create(2400);
        matcher = cv::DescriptorMatcher::create(cv::DescriptorMatcher::BRUTEFORCE_HAMMING);
    }

    std::vector<std::vector<cv::KeyPoint>> allKp(n);
    std::vector<cv::Mat> allDesc(n);
    cv::Mat erodeKernel = cv::Mat::ones(7, 7, CV_8UC1);

    for (int i = 0; i < n; ++i) {
        cv::Mat gray, detectMask;
        cv::cvtColor(workImages[i], gray, cv::COLOR_BGR2GRAY);
        if (useCylindrical) {
            cv::erode(workMasks[i], detectMask, erodeKernel);
        } else {
            detectMask = cv::Mat();
        }
        detector->detectAndCompute(gray, detectMask, allKp[i], allDesc[i]);
        if (allKp[i].size() < 12 || allDesc[i].empty()) {
            return false;
        }
        if (featureType == 1 && allDesc[i].type() != CV_32F) {
            allDesc[i].convertTo(allDesc[i], CV_32F);
        }
    }

    std::vector<std::vector<PairEdge>> adj(n);
    for (int i = 0; i < n; ++i) {
        for (int j = i + 1; j < n; ++j) {
            cv::Mat H;
            int inliers = 0;
            if (tryMatchPair(allKp[i], allDesc[i], allKp[j], allDesc[j],
                             workImages[j].size(), matcher, ratioThresh, H, inliers)) {
                cv::Mat invH;
                cv::invert(H, invH);
                adj[i].push_back({j, H, inliers});
                adj[j].push_back({i, invH, inliers});
            }
        }
    }

    int root = 0;
    int bestSum = -1;
    for (int i = 0; i < n; ++i) {
        int sum = 0;
        for (const auto& e : adj[i]) sum += e.inliers;
        if (sum > bestSum) {
            bestSum = sum;
            root = i;
        }
    }

    std::vector<cv::Mat> globalH(n);
    std::vector<bool> visited(n, false);
    std::vector<int> bfsOrder;
    bfsOrder.reserve(n);

    globalH[root] = cv::Mat::eye(3, 3, CV_64F);
    visited[root] = true;
    bfsOrder.push_back(root);

    for (int step = 1; step < n; ++step) {
        int bestParent = -1;
        const PairEdge* bestEdge = nullptr;
        for (int u = 0; u < n; ++u) {
            if (!visited[u]) continue;
            for (const auto& e : adj[u]) {
                if (!visited[e.to] && (!bestEdge || e.inliers > bestEdge->inliers)) {
                    bestParent = u;
                    bestEdge = &e;
                }
            }
        }
        if (!bestEdge || bestParent < 0) {
            return false;
        }
        globalH[bestEdge->to] = globalH[bestParent] * bestEdge->hToFrom;
        visited[bestEdge->to] = true;
        bfsOrder.push_back(bestEdge->to);
    }

    if (waveCorrection && n >= 2) {
        std::vector<cv::Point2f> centers;
        centers.reserve(n);
        for (int i = 0; i < n; ++i) {
            std::vector<cv::Point2f> cIn = {{workImages[i].cols * 0.5f, workImages[i].rows * 0.5f}};
            std::vector<cv::Point2f> cOut;
            cv::perspectiveTransform(cIn, cOut, globalH[i]);
            centers.push_back(cOut[0]);
        }
        auto minXIt = std::min_element(centers.begin(), centers.end(),
                                       [](const cv::Point2f& a, const cv::Point2f& b) { return a.x < b.x; });
        auto maxXIt = std::max_element(centers.begin(), centers.end(),
                                       [](const cv::Point2f& a, const cv::Point2f& b) { return a.x < b.x; });
        double dx = maxXIt->x - minXIt->x;
        double dy = maxXIt->y - minXIt->y;
        if (dx > 100.0 && std::abs(dy) / dx < 0.35) {
            double angleRad = std::atan2(dy, dx);
            double c = std::cos(-angleRad);
            double s = std::sin(-angleRad);
            cv::Mat R = (cv::Mat_<double>(3, 3) << c, -s, 0.0, s, c, 0.0, 0.0, 0.0, 1.0);
            for (int i = 0; i < n; ++i) {
                globalH[i] = R * globalH[i];
            }
        }
    }

    double minX = 1e12, minY = 1e12, maxX = -1e12, maxY = -1e12;
    for (int i = 0; i < n; ++i) {
        float w = static_cast<float>(workImages[i].cols);
        float h = static_cast<float>(workImages[i].rows);
        std::vector<cv::Point2f> corners = {{0, 0}, {w, 0}, {w, h}, {0, h}};
        std::vector<cv::Point2f> proj;
        cv::perspectiveTransform(corners, proj, globalH[i]);
        for (const auto& p : proj) {
            minX = std::min(minX, static_cast<double>(p.x));
            minY = std::min(minY, static_cast<double>(p.y));
            maxX = std::max(maxX, static_cast<double>(p.x));
            maxY = std::max(maxY, static_cast<double>(p.y));
        }
    }

    double rawW = std::ceil(maxX - minX);
    double rawH = std::ceil(maxY - minY);
    if (std::isnan(rawW) || std::isnan(rawH) || rawW <= 0 || rawH <= 0 || rawW > 20000 || rawH > 20000) {
        return false;
    }

    double scale = std::min(1.0, static_cast<double>(kMaxCanvasDim) / std::max(rawW, rawH));
    int canvasW = std::max(1, static_cast<int>(std::lround(rawW * scale)));
    int canvasH = std::max(1, static_cast<int>(std::lround(rawH * scale)));

    cv::Mat scaleTrans = (cv::Mat_<double>(3, 3) <<
        scale, 0.0, -std::floor(minX) * scale,
        0.0, scale, -std::floor(minY) * scale,
        0.0, 0.0, 1.0);

    cv::Mat accumBGR = cv::Mat::zeros(canvasH, canvasW, CV_32FC3);
    cv::Mat accumWeight = cv::Mat::zeros(canvasH, canvasW, CV_32FC1);
    cv::Size canvasSize(canvasW, canvasH);

    for (size_t stepIdx = 0; stepIdx < bfsOrder.size(); ++stepIdx) {
        int idx = bfsOrder[stepIdx];
        const cv::Mat& img = workImages[idx];
        const cv::Mat& srcMask = workMasks[idx];
        cv::Mat hAdj = scaleTrans * globalH[idx];

        cv::Mat warpedBGR, warpedMask;
        cv::warpPerspective(img, warpedBGR, hAdj, canvasSize, cv::INTER_LINEAR, cv::BORDER_CONSTANT, cv::Scalar(0, 0, 0));
        cv::warpPerspective(srcMask, warpedMask, hAdj, canvasSize, cv::INTER_NEAREST, cv::BORDER_CONSTANT, cv::Scalar(0));

        if (stepIdx > 0) {
            cv::Mat accumActive = (accumWeight > 0.0f);
            cv::Mat overlap;
            cv::bitwise_and(accumActive, warpedMask, overlap);
            if (cv::countNonZero(overlap) >= 200) {
                cv::Mat safeW = cv::max(accumWeight, 1e-5f);
                std::vector<cv::Mat> chs(3);
                cv::split(accumBGR, chs);
                for (int c = 0; c < 3; ++c) chs[c] /= safeW;
                cv::Mat refFloat, ref8u, refGray, curGray;
                cv::merge(chs, refFloat);
                refFloat.convertTo(ref8u, CV_8UC3);
                cv::cvtColor(ref8u, refGray, cv::COLOR_BGR2GRAY);
                cv::cvtColor(warpedBGR, curGray, cv::COLOR_BGR2GRAY);
                double refMean = cv::mean(refGray, overlap)[0];
                double curMean = cv::mean(curGray, overlap)[0];
                if (refMean > 5.0 && curMean > 5.0) {
                    double gain = std::clamp(refMean / curMean, 0.75, 1.35);
                    warpedBGR *= gain;
                }
            }
        }

        cv::Mat dist;
        cv::distanceTransform(warpedMask, dist, cv::DIST_L2, 3);
        cv::add(dist, cv::Scalar(1e-4), dist, warpedMask);

        cv::Mat warpedFloat;
        warpedBGR.convertTo(warpedFloat, CV_32FC3);
        std::vector<cv::Mat> chs(3);
        cv::split(warpedFloat, chs);
        for (int c = 0; c < 3; ++c) {
            cv::multiply(chs[c], dist, chs[c]);
        }
        cv::Mat weightedFloat;
        cv::merge(chs, weightedFloat);

        accumBGR += weightedFloat;
        accumWeight += dist;
    }

    cv::Mat safeWeight = cv::max(accumWeight, 1e-5f);
    std::vector<cv::Mat> outChs(3);
    cv::split(accumBGR, outChs);
    for (int c = 0; c < 3; ++c) {
        outChs[c] /= safeWeight;
    }
    cv::Mat normFloat;
    cv::merge(outChs, normFloat);
    normFloat.convertTo(outBgr, CV_8UC3);
    return true;
}

bool tryBestFeature(
        const std::vector<cv::Mat>& bgrImages,
        bool useCylindrical,
        int primaryFeature,
        float primaryRatio,
        bool waveCorrect,
        cv::Mat& outBgr) {

    if (runStitchPass(bgrImages, useCylindrical, primaryFeature, primaryRatio, waveCorrect, outBgr)) {
        return true;
    }
    if (primaryRatio < 0.80f &&
        runStitchPass(bgrImages, useCylindrical, primaryFeature, 0.80f, waveCorrect, outBgr)) {
        return true;
    }
    int altFeature = (primaryFeature == 1) ? 0 : 1;
    return runStitchPass(bgrImages, useCylindrical, altFeature, 0.78f, waveCorrect, outBgr);
}

bool rgbaToMat(const RgbaBuffer& buf, cv::Mat& outMat) {
    if (buf.width <= 0 || buf.height <= 0) return false;
    size_t expected = static_cast<size_t>(buf.width) * buf.height * 4;
    if (buf.data.size() < expected) return false;
    cv::Mat wrap(buf.height, buf.width, CV_8UC4, const_cast<uint8_t*>(buf.data.data()));
    outMat = wrap.clone();
    return true;
}

void matRgbaToBuffer(const cv::Mat& rgbaMat, RgbaBuffer& outBuf) {
    cv::Mat cont = rgbaMat.isContinuous() ? rgbaMat : rgbaMat.clone();
    outBuf.width = cont.cols;
    outBuf.height = cont.rows;
    size_t total = static_cast<size_t>(cont.cols) * cont.rows * 4;
    outBuf.data.resize(total);
    std::memcpy(outBuf.data.data(), cont.data, total);
}

} // namespace

int stitchPanoramaRgba(
    const std::vector<RgbaBuffer>& inputs,
    int featureType,
    double confThresh,
    bool waveCorrection,
    RgbaBuffer& outRgba) {

    if (inputs.size() < 2) return -1;
    std::vector<cv::Mat> bgrImages;
    bgrImages.reserve(inputs.size());

    for (const auto& buf : inputs) {
        cv::Mat rgba;
        if (!rgbaToMat(buf, rgba)) continue;
        cv::Mat bgr;
        cv::cvtColor(rgba, bgr, cv::COLOR_RGBA2BGR);
        bgrImages.push_back(bgr);
    }

    if (bgrImages.size() < 2) return -2;

    float primaryRatio = (confThresh < 0.8) ? 0.80f : 0.75f;
    cv::Mat planarBgr;
    bool planarOk = tryBestFeature(bgrImages, false, featureType, primaryRatio, waveCorrection, planarBgr);
    double planarRatio = planarOk ? cropAreaRatio(planarBgr) : 0.0;

    cv::Mat bestBgr = planarBgr;
    bool ok = planarOk;

    if (!planarOk || planarRatio < 0.65) {
        cv::Mat cylBgr;
        bool cylOk = tryBestFeature(bgrImages, true, featureType, primaryRatio, waveCorrection, cylBgr);
        if (cylOk) {
            double cylRatio = cropAreaRatio(cylBgr);
            if (!planarOk || cylRatio > planarRatio) {
                bestBgr = cylBgr;
                ok = true;
            }
        }
    }

    if (!ok || bestBgr.empty()) return 1;

    cv::Mat outMat;
    cv::cvtColor(bestBgr, outMat, cv::COLOR_BGR2RGBA);
    matRgbaToBuffer(outMat, outRgba);
    return 0;
}

bool autoCropBlackBordersRgba(const RgbaBuffer& srcRgba, RgbaBuffer& outRgba) {
    cv::Mat srcMat;
    if (!rgbaToMat(srcRgba, srcMat)) return false;

    cv::Rect cropRect = computeAutoCropRect(srcMat);
    cv::Mat cropped = (cropRect.width == srcMat.cols && cropRect.height == srcMat.rows)
        ? srcMat
        : srcMat(cropRect).clone();
    matRgbaToBuffer(cropped, outRgba);
    return true;
}

bool applyPostProcessRgba(
    const RgbaBuffer& srcRgba,
    double brightness,
    double contrast,
    double sharpness,
    RgbaBuffer& outRgba) {

    cv::Mat srcMat;
    if (!rgbaToMat(srcRgba, srcMat)) return false;

    cv::Mat bgr;
    cv::cvtColor(srcMat, bgr, cv::COLOR_RGBA2BGR);

    cv::Mat temp;
    bgr.convertTo(temp, -1, contrast, brightness);

    cv::Mat processedBgr;
    if (sharpness > 0.05) {
        cv::Mat blurred;
        cv::GaussianBlur(temp, blurred, cv::Size(0, 0), 1.5);
        cv::addWeighted(temp, 1.0 + sharpness, blurred, -sharpness, 0, processedBgr);
    } else {
        processedBgr = temp;
    }

    cv::Mat outMat;
    cv::cvtColor(processedBgr, outMat, cv::COLOR_BGR2RGBA);
    matRgbaToBuffer(outMat, outRgba);
    return true;
}

} // namespace panorama
