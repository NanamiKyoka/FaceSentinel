#pragma once

#include "engine/FaceEngine.h"

#include <opencv2/core.hpp>
#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <cmath>
#include <mutex>
#include <vector>

class InferenceGate
{
public:
    enum class Mode {
        Active = 0,
        Standby,
        CooldownHold,
        SleepScreen,
        WakeVerify
    };

    enum class TickAction {
        SkipStandby = 0,
        FullAnalyze,
        DetectOnly,
        SkipSleep,
        WakeVerifyFace
    };

    enum class HoldEvaluation {
        ContinueHold = 0,
        DisarmNoFace,
        DisarmMultiFace,
        DisarmMoved
    };

    static constexpr int kThumbW = 96;
    static constexpr int kThumbH = 54;
    static constexpr int kStandbyNoFaceStreak = 3;
    static constexpr qint64 kStandbyProbeIntervalMs = 1500;
    static constexpr int kMotionPixelThreshold = 16;
    static constexpr double kMotionChangedRatioThreshold = 0.025;
    static constexpr double kMotionMeanDiffThreshold = 3.5;
    static constexpr int kHoldMissLimit = 2;
    static constexpr qint64 kDefaultScreenOffDelayMs = 15000;
    static constexpr qint64 kSleepGraceMs = 1200;
    static constexpr int kWakeMotionPixelThreshold = 22;
    static constexpr double kWakeMotionChangedRatioThreshold = 0.06;
    static constexpr double kWakeMotionMeanDiffThreshold = 6.0;
    static constexpr int kWakeMotionStreakRequired = 2;
    static constexpr int kWakeVerifyMaxAttempts = 3;
    static constexpr qint64 kWakeVerifyCooldownMs = 1500;
    static constexpr float kWakeMinFaceScore = 0.68f;
    static constexpr double kWakeMinFaceWidthRatio = 0.075;
    static constexpr int kWakeMinFacePx = 36;

    static cv::Mat makeGrayThumb(const cv::Mat &frameBgr)
    {
        if (frameBgr.empty()) {
            return {};
        }
        cv::Mat smallBgr;
        cv::resize(frameBgr, smallBgr, cv::Size(kThumbW, kThumbH), 0, 0, cv::INTER_NEAREST);
        cv::Mat gray;
        if (smallBgr.channels() == 1) {
            gray = smallBgr;
        } else {
            cv::cvtColor(smallBgr, gray, cv::COLOR_BGR2GRAY);
        }
        return gray;
    }

    static cv::Mat computeNormalizedDiff(const cv::Mat &prevGray, const cv::Mat &curGray)
    {
        const double delta = cv::mean(curGray)[0] - cv::mean(prevGray)[0];
        cv::Mat curAligned;
        curGray.convertTo(curAligned, CV_8U, 1.0, -delta);
        cv::Mat diff;
        cv::absdiff(curAligned, prevGray, diff);
        return diff;
    }

    static cv::Rect wakeRoi(const cv::Size &sz)
    {
        const int x = sz.width / 5;
        const int y = sz.height / 10;
        const int w = std::max(1, sz.width * 3 / 5);
        const int h = std::max(1, sz.height * 65 / 100);
        return cv::Rect(x, y, std::min(w, sz.width - x), std::min(h, sz.height - y));
    }

    static bool hasSignificantMotion(const cv::Mat &prevGrayThumb, const cv::Mat &curGrayThumb)
    {
        if (prevGrayThumb.empty() || curGrayThumb.empty() || prevGrayThumb.size() != curGrayThumb.size()) {
            return true;
        }
        const cv::Mat diff = computeNormalizedDiff(prevGrayThumb, curGrayThumb);
        const double meanDiff = cv::mean(diff)[0];
        if (meanDiff >= kMotionMeanDiffThreshold) {
            return true;
        }
        cv::Mat mask;
        cv::threshold(diff, mask, kMotionPixelThreshold, 255, cv::THRESH_BINARY);
        const double changedRatio = static_cast<double>(cv::countNonZero(mask)) / static_cast<double>(diff.total());
        return changedRatio >= kMotionChangedRatioThreshold;
    }

    static bool hasWakeMotion(const cv::Mat &prevGrayThumb, const cv::Mat &curGrayThumb, double *outMeanDiff = nullptr)
    {
        if (prevGrayThumb.empty() || curGrayThumb.empty() || prevGrayThumb.size() != curGrayThumb.size()) {
            return false;
        }
        const cv::Rect roi = wakeRoi(curGrayThumb.size());
        const cv::Mat diff = computeNormalizedDiff(prevGrayThumb(roi), curGrayThumb(roi));
        const double meanDiff = cv::mean(diff)[0];
        if (outMeanDiff) {
            *outMeanDiff = meanDiff;
        }
        if (meanDiff >= kWakeMotionMeanDiffThreshold) {
            return true;
        }
        cv::Mat mask;
        cv::threshold(diff, mask, kWakeMotionPixelThreshold, 255, cv::THRESH_BINARY);
        const double changedRatio = static_cast<double>(cv::countNonZero(mask)) / static_cast<double>(diff.total());
        return changedRatio >= kWakeMotionChangedRatioThreshold;
    }

    static bool hasQualifyingWakeFace(const std::vector<FaceEngine::DetectedFace> &detected, int frameW, int frameH)
    {
        Q_UNUSED(frameH);
        const int minW = std::max(kWakeMinFacePx, static_cast<int>(std::lround(static_cast<double>(frameW) * kWakeMinFaceWidthRatio)));
        for (const auto &face : detected) {
            if (face.score >= kWakeMinFaceScore && face.box.width >= minW && face.box.height >= kWakeMinFacePx) {
                return true;
            }
        }
        return false;
    }

    void setScreenOffDelayMs(qint64 delayMs)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_screenOffDelayMs = delayMs <= 0 ? 0 : std::clamp<qint64>(delayMs, 5000, 600000);
        if (m_screenOffDelayMs == 0 && (m_sleepScreen || m_wakeVerify)) {
            m_sleepScreen = false;
            m_wakeVerify = false;
            m_standby = false;
            m_noFaceStreak = 0;
            m_wakeMotionStreak = 0;
            m_wakeVerifyAttempts = 0;
            m_wakeCooldownUntilMs = 0;
        }
    }

    qint64 screenOffDelayMs() const
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_screenOffDelayMs;
    }

    bool isSleepScreen() const
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_sleepScreen;
    }

    bool isScreenSleeping() const
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_sleepScreen || m_wakeVerify;
    }

    void wakeFromSleep(qint64 nowMs)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_sleepScreen = false;
        m_wakeVerify = false;
        m_standby = false;
        m_noFaceStreak = 0;
        m_wakeMotionStreak = 0;
        m_wakeVerifyAttempts = 0;
        m_wakeCooldownUntilMs = 0;
        m_lastActivityMs = nowMs;
        m_sleepThumb.release();
    }

    void enterSleepNow(qint64 nowMs)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_holdActive = false;
        m_holdMissCount = 0;
        m_standby = false;
        m_sleepScreen = true;
        m_wakeVerify = false;
        m_sleepStartMs = nowMs;
        m_wakeMotionStreak = 0;
        m_wakeVerifyAttempts = 0;
        m_wakeCooldownUntilMs = 0;
        m_sleepThumb.release();
    }

    void reset()
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_standby = false;
        m_noFaceStreak = 0;
        m_lastProbeMs = 0;
        m_lastActivityMs = 0;
        m_standbyThumb.release();
        m_sleepScreen = false;
        m_wakeVerify = false;
        m_sleepStartMs = 0;
        m_wakeMotionStreak = 0;
        m_wakeVerifyAttempts = 0;
        m_wakeCooldownUntilMs = 0;
        m_sleepThumb.release();
        m_holdActive = false;
        m_holdMissCount = 0;
        m_holdStartMs = 0;
        m_holdDurationMs = 0;
        m_holdCx = 0.0;
        m_holdCy = 0.0;
        m_holdW = 0.0;
        m_holdH = 0.0;
    }

    Mode mode() const
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_wakeVerify) {
            return Mode::WakeVerify;
        }
        if (m_sleepScreen) {
            return Mode::SleepScreen;
        }
        if (m_holdActive) {
            return Mode::CooldownHold;
        }
        if (m_standby) {
            return Mode::Standby;
        }
        return Mode::Active;
    }

    TickAction evaluateTick(const cv::Mat &frameBgr, qint64 nowMs)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_wakeVerify) {
            return TickAction::WakeVerifyFace;
        }
        if (m_sleepScreen) {
            const cv::Mat thumb = makeGrayThumb(frameBgr);
            if ((nowMs - m_sleepStartMs) < kSleepGraceMs || nowMs < m_wakeCooldownUntilMs || m_sleepThumb.empty()) {
                if (!thumb.empty()) {
                    m_sleepThumb = thumb;
                }
                m_wakeMotionStreak = 0;
                return TickAction::SkipSleep;
            }
            double meanDiff = 0.0;
            if (hasWakeMotion(m_sleepThumb, thumb, &meanDiff)) {
                if (++m_wakeMotionStreak >= kWakeMotionStreakRequired) {
                    m_wakeVerify = true;
                    m_wakeVerifyAttempts = 0;
                    m_wakeMotionStreak = 0;
                    return TickAction::WakeVerifyFace;
                }
            } else {
                m_wakeMotionStreak = 0;
                if (meanDiff < 2.5 && !thumb.empty()) {
                    m_sleepThumb = thumb;
                }
            }
            return TickAction::SkipSleep;
        }

        if (m_holdActive) {
            if ((nowMs - m_holdStartMs) >= m_holdDurationMs) {
                m_holdActive = false;
                m_holdMissCount = 0;
                m_standby = false;
                m_noFaceStreak = 0;
                return TickAction::FullAnalyze;
            }
            return TickAction::DetectOnly;
        }

        if (m_lastActivityMs == 0) {
            m_lastActivityMs = nowMs;
        }

        if (m_screenOffDelayMs > 0 && m_standby && (nowMs - m_lastActivityMs) >= m_screenOffDelayMs) {
            m_sleepScreen = true;
            m_standby = false;
            m_sleepStartMs = nowMs;
            m_wakeMotionStreak = 0;
            m_sleepThumb = makeGrayThumb(frameBgr);
            return TickAction::SkipSleep;
        }

        if (!m_standby) {
            return TickAction::FullAnalyze;
        }

        const cv::Mat thumb = makeGrayThumb(frameBgr);
        if (hasSignificantMotion(m_standbyThumb, thumb)) {
            m_standby = false;
            m_noFaceStreak = 0;
            m_standbyThumb = thumb;
            return TickAction::FullAnalyze;
        }

        if ((nowMs - m_lastProbeMs) >= kStandbyProbeIntervalMs) {
            m_lastProbeMs = nowMs;
            m_standbyThumb = thumb;
            return TickAction::FullAnalyze;
        }

        return TickAction::SkipStandby;
    }

    bool onWakeVerifyResult(const cv::Mat &frameBgr,
                            const std::vector<FaceEngine::DetectedFace> &detected,
                            int frameW,
                            int frameH,
                            qint64 nowMs)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (hasQualifyingWakeFace(detected, frameW, frameH)) {
            m_wakeVerify = false;
            m_sleepScreen = false;
            m_standby = false;
            m_noFaceStreak = 0;
            m_wakeMotionStreak = 0;
            m_wakeVerifyAttempts = 0;
            m_wakeCooldownUntilMs = 0;
            m_lastActivityMs = nowMs;
            m_sleepThumb.release();
            return true;
        }
        if (++m_wakeVerifyAttempts >= kWakeVerifyMaxAttempts) {
            m_wakeVerify = false;
            m_wakeVerifyAttempts = 0;
            m_wakeMotionStreak = 0;
            m_sleepScreen = true;
            m_sleepThumb = makeGrayThumb(frameBgr);
            m_wakeCooldownUntilMs = nowMs + kWakeVerifyCooldownMs;
        }
        return false;
    }

    void onFullAnalysisDone(const cv::Mat &frameBgr, bool faceFound, qint64 nowMs)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (faceFound) {
            m_sleepScreen = false;
            m_wakeVerify = false;
            m_standby = false;
            m_noFaceStreak = 0;
            m_wakeMotionStreak = 0;
            m_wakeVerifyAttempts = 0;
            m_lastActivityMs = nowMs;
            return;
        }

        if (m_lastActivityMs == 0) {
            m_lastActivityMs = nowMs;
        }

        if (m_standby) {
            m_standbyThumb = makeGrayThumb(frameBgr);
            m_lastProbeMs = nowMs;
            return;
        }

        if (++m_noFaceStreak >= kStandbyNoFaceStreak) {
            m_standby = true;
            m_standbyThumb = makeGrayThumb(frameBgr);
            m_lastProbeMs = nowMs;
        }
    }

    void armCooldownHold(double cx, double cy, double w, double h, qint64 durationMs, qint64 nowMs)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_standby = false;
        m_noFaceStreak = 0;
        m_holdActive = true;
        m_holdMissCount = 0;
        m_holdCx = cx;
        m_holdCy = cy;
        m_holdW = w;
        m_holdH = h;
        m_holdDurationMs = std::clamp<qint64>(durationMs, 500, 60000);
        m_holdStartMs = nowMs;
    }

    void clearCooldownHold()
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_holdActive = false;
        m_holdMissCount = 0;
    }

    HoldEvaluation evaluateDetectOnlyResult(const std::vector<FaceEngine::DetectedFace> &detected,
                                            int frameW,
                                            int frameH)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (detected.empty()) {
            if (++m_holdMissCount >= kHoldMissLimit) {
                m_holdActive = false;
                m_holdMissCount = 0;
                m_standby = false;
                m_noFaceStreak = kHoldMissLimit;
                return HoldEvaluation::DisarmNoFace;
            }
            return HoldEvaluation::ContinueHold;
        }

        if (detected.size() > 1) {
            m_holdActive = false;
            m_holdMissCount = 0;
            return HoldEvaluation::DisarmMultiFace;
        }

        m_holdMissCount = 0;
        const double fw = static_cast<double>(std::max(1, frameW));
        const double fh = static_cast<double>(std::max(1, frameH));
        const cv::Rect &box = detected[0].box;
        const double nw = box.width / fw;
        const double nh = box.height / fh;
        const double cx = (box.x / fw) + nw * 0.5;
        const double cy = (box.y / fh) + nh * 0.5;

        const double maxDx = std::max(0.22, m_holdW * 0.75);
        const double maxDy = std::max(0.22, m_holdH * 0.75);
        if (std::abs(cx - m_holdCx) > maxDx || std::abs(cy - m_holdCy) > maxDy) {
            m_holdActive = false;
            return HoldEvaluation::DisarmMoved;
        }

        m_holdCx = cx;
        m_holdCy = cy;
        m_holdW = nw;
        m_holdH = nh;
        return HoldEvaluation::ContinueHold;
    }

private:
    mutable std::mutex m_mutex;
    bool m_standby = false;
    int m_noFaceStreak = 0;
    qint64 m_lastProbeMs = 0;
    qint64 m_lastActivityMs = 0;
    cv::Mat m_standbyThumb;

    bool m_sleepScreen = false;
    bool m_wakeVerify = false;
    qint64 m_screenOffDelayMs = kDefaultScreenOffDelayMs;
    qint64 m_sleepStartMs = 0;
    int m_wakeMotionStreak = 0;
    int m_wakeVerifyAttempts = 0;
    qint64 m_wakeCooldownUntilMs = 0;
    cv::Mat m_sleepThumb;

    bool m_holdActive = false;
    int m_holdMissCount = 0;
    qint64 m_holdStartMs = 0;
    qint64 m_holdDurationMs = 0;
    double m_holdCx = 0.0;
    double m_holdCy = 0.0;
    double m_holdW = 0.0;
    double m_holdH = 0.0;
};
