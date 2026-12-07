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
        CooldownHold
    };

    enum class TickAction {
        SkipStandby = 0,
        FullAnalyze,
        DetectOnly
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

    static bool hasSignificantMotion(const cv::Mat &prevGrayThumb, const cv::Mat &curGrayThumb)
    {
        if (prevGrayThumb.empty() || curGrayThumb.empty() || prevGrayThumb.size() != curGrayThumb.size()) {
            return true;
        }
        cv::Mat diff;
        cv::absdiff(curGrayThumb, prevGrayThumb, diff);
        const double meanDiff = cv::mean(diff)[0];
        if (meanDiff >= kMotionMeanDiffThreshold) {
            return true;
        }
        cv::Mat mask;
        cv::threshold(diff, mask, kMotionPixelThreshold, 255, cv::THRESH_BINARY);
        const double changedRatio = static_cast<double>(cv::countNonZero(mask)) / static_cast<double>(diff.total());
        return changedRatio >= kMotionChangedRatioThreshold;
    }

    void reset()
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_standby = false;
        m_noFaceStreak = 0;
        m_lastProbeMs = 0;
        m_standbyThumb.release();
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

    void onFullAnalysisDone(const cv::Mat &frameBgr, bool faceFound, qint64 nowMs)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (faceFound) {
            m_standby = false;
            m_noFaceStreak = 0;
            return;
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
    cv::Mat m_standbyThumb;

    bool m_holdActive = false;
    int m_holdMissCount = 0;
    qint64 m_holdStartMs = 0;
    qint64 m_holdDurationMs = 0;
    double m_holdCx = 0.0;
    double m_holdCy = 0.0;
    double m_holdW = 0.0;
    double m_holdH = 0.0;
};
