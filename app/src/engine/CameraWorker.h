#pragma once

#include "engine/InferenceGate.h"

#include <QByteArray>
#include <QImage>
#include <QObject>
#include <QString>
#include <QVariantList>

#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>

#include <opencv2/core.hpp>
#include <opencv2/videoio.hpp>

class FaceEngine;

class CameraWorker : public QObject
{
    Q_OBJECT

public:
    explicit CameraWorker(FaceEngine *engine, QObject *parent = nullptr);
    ~CameraWorker() override;

    bool start();
    void stop();
    bool isRunning() const;

    void setInferenceFpsLimit(int fps);
    int inferenceFpsLimit() const;
    void setMatchThreshold(double threshold);
    double matchThreshold() const;
    void setScreenOffDelaySec(int delaySec);
    int screenOffDelaySec() const;
    void setPreviewViewport(int width, int height, bool fillCrop);
    void wakeFromSleep();
    void enterSleepNow();
    void armCooldownHold(double cx, double cy, double w, double h, qint64 durationMs);
    void clearCooldownHold();

    bool latestFrameCopy(cv::Mat &outBgr, cv::Mat *outRawBgr = nullptr) const;
    bool encodeLatestJpeg(QByteArray &outJpeg, int quality = 80) const;

signals:
    void runningChanged(bool running);
    void statusChanged(const QString &statusText);
    void screenSleepChanged(bool sleeping);
    void frameReady(const QImage &frame);
    void analysisReady(bool faceFound,
                       int faceCount,
                       bool qualityOk,
                       const QString &qualityHint,
                       double normX,
                       double normY,
                       double normW,
                       double normH,
                       const QVariantList &normBoxes,
                       const QString &livenessStatus,
                       double paperScore,
                       double realScore,
                       double screenScore,
                       double livenessScore,
                       int matchedPersonId,
                       const QString &matchedPersonUuid,
                       const QString &matchedName,
                       const QString &matchedPersonType,
                       qint64 matchedValidFrom,
                       qint64 matchedValidTo,
                       const QString &matchedScheduleJson,
                       double similarity,
                       double elapsedMs,
                       const QString &inferenceMode);

private:
    void runLoop();
    void runInferenceLoop();
    void submitInferenceFrame(const cv::Mat &activeFrame, const cv::Mat &rawFrame);
    bool openCamera(cv::VideoCapture &cap,
                    cv::Mat &staticFrameOut,
                    bool &isSimulatedOut,
                    bool &isVideoFileOut,
                    bool &isHardwareIspManagedOut,
                    int &simFpsOut,
                    QString &sourceLabel);
    void updateIspLut(const cv::Mat &frameBgr);
    void initAutoExposure();
    void updateAutoExposure(const cv::Mat &frameBgr);
    void closeAutoExposure();

    FaceEngine *m_engine = nullptr;
    InferenceGate m_gate;
    std::atomic<bool> m_running{false};
    std::atomic<int> m_inferenceFpsLimit{8};
    std::atomic<double> m_matchThreshold{0.363};
    std::atomic<int> m_previewVpW{0};
    std::atomic<int> m_previewVpH{0};
    std::atomic<bool> m_previewFillCrop{false};
    bool m_preferRgb16Preview = false;
    std::thread m_thread;
    std::thread m_inferThread;

    mutable std::mutex m_frameMutex;
    cv::Mat m_latestFrame;
    cv::Mat m_latestRawFrame;

    std::mutex m_inferMutex;
    std::condition_variable m_inferCv;
    cv::Mat m_pendingInferFrame;
    cv::Mat m_pendingInferRawFrame;
    bool m_hasPendingInferFrame = false;

    cv::Mat m_ispLut;
    int m_lutCounter = 0;

    int m_aeSubdevFd = -1;
    int m_aeCounter = 0;
    int m_aeExpMin = 4;
    int m_aeExpMax = 1759;
    int m_aeExpVal = 1750;
    int m_aeAnaMin = 0;
    int m_aeAnaMax = 232;
    int m_aeAnaVal = 180;
    int m_aeDigMin = 256;
    int m_aeDigMax = 384;
    int m_aeDigVal = 256;
};
