#pragma once

#include <QByteArray>
#include <QImage>
#include <QObject>
#include <QString>

#include <atomic>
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

    bool latestFrameCopy(cv::Mat &outBgr, cv::Mat *outRawBgr = nullptr) const;
    bool encodeLatestJpeg(QByteArray &outJpeg, int quality = 80) const;

signals:
    void runningChanged(bool running);
    void statusChanged(const QString &statusText);
    void frameReady(const QImage &frame);
    void analysisReady(bool faceFound,
                       bool qualityOk,
                       const QString &qualityHint,
                       double normX,
                       double normY,
                       double normW,
                       double normH,
                       const QString &livenessStatus,
                       double paperScore,
                       double realScore,
                       double screenScore,
                       double livenessScore,
                       int matchedPersonId,
                       const QString &matchedName,
                       double similarity,
                       double elapsedMs);

private:
    void runLoop();
    bool openCamera(cv::VideoCapture &cap, QString &sourceLabel);
    void updateIspLut(const cv::Mat &frameBgr);

    FaceEngine *m_engine = nullptr;
    std::atomic<bool> m_running{false};
    std::atomic<int> m_inferenceFpsLimit{8};
    std::thread m_thread;

    mutable std::mutex m_frameMutex;
    cv::Mat m_latestFrame;
    cv::Mat m_latestRawFrame;
    cv::Mat m_ispLut;
    int m_lutCounter = 0;
};
