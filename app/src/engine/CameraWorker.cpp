#include "CameraWorker.h"

#include "engine/FaceEngine.h"

#include <QElapsedTimer>

#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <vector>

CameraWorker::CameraWorker(FaceEngine *engine, QObject *parent)
    : QObject(parent)
    , m_engine(engine)
{
}

CameraWorker::~CameraWorker()
{
    stop();
}

bool CameraWorker::start()
{
    if (m_running.exchange(true)) {
        return true;
    }

    m_thread = std::thread(&CameraWorker::runLoop, this);
    emit runningChanged(true);
    return true;
}

void CameraWorker::stop()
{
    if (!m_running.exchange(false)) {
        return;
    }
    if (m_thread.joinable()) {
        m_thread.join();
    }
    emit runningChanged(false);
    emit statusChanged(QStringLiteral("摄像头已停止"));
}

bool CameraWorker::isRunning() const
{
    return m_running.load();
}

void CameraWorker::setInferenceFpsLimit(int fps)
{
    m_inferenceFpsLimit.store(std::clamp(fps, 1, 30));
}

int CameraWorker::inferenceFpsLimit() const
{
    return m_inferenceFpsLimit.load();
}

bool CameraWorker::latestFrameCopy(cv::Mat &outBgr, cv::Mat *outRawBgr) const
{
    std::lock_guard<std::mutex> lock(m_frameMutex);
    if (m_latestFrame.empty()) {
        return false;
    }
    outBgr = m_latestFrame.clone();
    if (outRawBgr) {
        *outRawBgr = m_latestRawFrame.empty() ? outBgr : m_latestRawFrame.clone();
    }
    return true;
}

bool CameraWorker::encodeLatestJpeg(QByteArray &outJpeg, int quality) const
{
    cv::Mat bgr;
    if (!latestFrameCopy(bgr)) {
        return false;
    }

    std::vector<uchar> buffer;
    std::vector<int> params{cv::IMWRITE_JPEG_QUALITY, std::clamp(quality, 30, 95)};
    if (!cv::imencode(".jpg", bgr, buffer, params)) {
        return false;
    }

    outJpeg = QByteArray(reinterpret_cast<const char *>(buffer.data()), static_cast<qsizetype>(buffer.size()));
    return true;
}

void CameraWorker::updateIspLut(const cv::Mat &frameBgr)
{
    if ((m_lutCounter++ % 15) != 0 && !m_ispLut.empty()) {
        return;
    }

    cv::Mat thumb;
    cv::resize(frameBgr, thumb, cv::Size(160, 90), 0, 0, cv::INTER_NEAREST);
    const cv::Scalar m = cv::mean(thumb);
    const double avg = (m[0] + m[1] + m[2]) / 3.0;

    if (avg >= 95.0) {
        m_ispLut.release();
        return;
    }

    const double gamma = avg < 60.0 ? (1.0 / 2.2) : (1.0 / 1.6);
    cv::Mat lut(1, 256, CV_8UC3);
    for (int c = 0; c < 3; ++c) {
        const double wb = std::clamp(avg / std::max(1.0, m[c]), 0.65, 1.85);
        for (int i = 0; i < 256; ++i) {
            const double val = std::pow(static_cast<double>(i) / 255.0, gamma) * 255.0 * wb;
            lut.at<cv::Vec3b>(0, i)[c] = static_cast<uchar>(std::clamp(std::lround(val), 0L, 255L));
        }
    }
    m_ispLut = std::move(lut);
}

bool CameraWorker::openCamera(cv::VideoCapture &cap, QString &sourceLabel)
{
    const QString customPipeline = qEnvironmentVariable("FACESENTINEL_CAMERA_PIPELINE");
    if (!customPipeline.isEmpty()) {
        if (cap.open(customPipeline.toStdString(), cv::CAP_GSTREAMER)) {
            sourceLabel = QStringLiteral("自定义 GStreamer 流水线");
            return true;
        }
    }

#ifdef Q_OS_LINUX
    const QString videoDev = qEnvironmentVariable("FACESENTINEL_VIDEO_DEV", QStringLiteral("/dev/video0"));
    const QStringList pipes = {
        QStringLiteral("v4l2src device=%1 ! video/x-raw,format=YUY2,width=1280,height=960 ! "
                       "videoconvert ! video/x-raw,format=BGR ! appsink drop=1 sync=false").arg(videoDev),
        QStringLiteral("v4l2src device=%1 ! video/x-raw,format=YUY2 ! "
                       "videoconvert ! video/x-raw,format=BGR ! appsink drop=1 sync=false").arg(videoDev),
        QStringLiteral("v4l2src device=%1 ! video/x-raw,format=YUY2,width=1280,height=720 ! "
                       "videoconvert ! video/x-raw,format=BGR ! appsink drop=1 sync=false").arg(videoDev),
        QStringLiteral("v4l2src device=%1 ! video/x-raw,format=YUY2,width=1920,height=1080 ! "
                       "videoconvert ! video/x-raw,format=BGR ! appsink drop=1 sync=false").arg(videoDev),
    };
    for (const QString &pipe : pipes) {
        if (cap.open(pipe.toStdString(), cv::CAP_GSTREAMER)) {
            const int actualW = static_cast<int>(cap.get(cv::CAP_PROP_FRAME_WIDTH));
            const int actualH = static_cast<int>(cap.get(cv::CAP_PROP_FRAME_HEIGHT));
            sourceLabel = (actualW > 0 && actualH > 0)
                ? QStringLiteral("%1 (%2x%3 GStreamer)").arg(videoDev).arg(actualW).arg(actualH)
                : QStringLiteral("%1 (GStreamer)").arg(videoDev);
            return true;
        }
    }

    if (cap.open(videoDev.toStdString(), cv::CAP_V4L2)) {
        const int actualW = static_cast<int>(cap.get(cv::CAP_PROP_FRAME_WIDTH));
        const int actualH = static_cast<int>(cap.get(cv::CAP_PROP_FRAME_HEIGHT));
        sourceLabel = QStringLiteral("%1 (%2x%3 V4L2)").arg(videoDev).arg(actualW).arg(actualH);
        return true;
    }
#else
    bool ok = false;
    const int camIndex = qEnvironmentVariableIntValue("FACESENTINEL_CAMERA_INDEX", &ok);
    const int idx = ok ? camIndex : 0;

    if (cap.open(idx, cv::CAP_DSHOW) || cap.open(idx, cv::CAP_ANY)) {
        cap.set(cv::CAP_PROP_FOURCC, cv::VideoWriter::fourcc('M', 'J', 'P', 'G'));
        cap.set(cv::CAP_PROP_FRAME_WIDTH, 1280);
        cap.set(cv::CAP_PROP_FRAME_HEIGHT, 720);
        const int actualW = static_cast<int>(cap.get(cv::CAP_PROP_FRAME_WIDTH));
        const int actualH = static_cast<int>(cap.get(cv::CAP_PROP_FRAME_HEIGHT));
        sourceLabel = QStringLiteral("Camera #%1 (%2x%3)").arg(idx).arg(actualW).arg(actualH);
        return true;
    }
#endif

    return false;
}

void CameraWorker::runLoop()
{
    emit statusChanged(QStringLiteral("正在打开摄像头..."));

    cv::VideoCapture cap;
    QString sourceLabel;
    if (!openCamera(cap, sourceLabel)) {
        emit statusChanged(QStringLiteral("未检测到可用摄像头设备"));
        m_running.store(false);
        emit runningChanged(false);
        return;
    }

    emit statusChanged(QStringLiteral("已连接: %1").arg(sourceLabel));

    QElapsedTimer inferTimer;
    inferTimer.start();

    const bool enableIspEnhance = qEnvironmentVariable("FACESENTINEL_ISP_ENHANCE", QStringLiteral("1")) != QStringLiteral("0");

    cv::Mat frame;
    cv::Mat enhanced;
    cv::Mat rgb;
    while (m_running.load()) {
        if (!cap.read(frame) || frame.empty()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(15));
            continue;
        }

        const cv::Mat *activeFrame = &frame;
#ifdef Q_OS_LINUX
        if (enableIspEnhance) {
            updateIspLut(frame);
            if (!m_ispLut.empty()) {
                cv::LUT(frame, m_ispLut, enhanced);
                activeFrame = &enhanced;
            }
        }
#else
        Q_UNUSED(enableIspEnhance);
#endif

        {
            std::lock_guard<std::mutex> lock(m_frameMutex);
            m_latestFrame = activeFrame->clone();
            if (activeFrame != &frame) {
                m_latestRawFrame = frame.clone();
            } else {
                m_latestRawFrame.release();
            }
        }

        cv::cvtColor(*activeFrame, rgb, cv::COLOR_BGR2RGB);
        QImage qimg(rgb.data, rgb.cols, rgb.rows, static_cast<int>(rgb.step), QImage::Format_RGB888);
        emit frameReady(qimg.copy());

        const qint64 minIntervalMs = std::max<qint64>(30, 1000 / std::max(1, m_inferenceFpsLimit.load()));
        if (m_engine && inferTimer.elapsed() >= minIntervalMs) {
            inferTimer.restart();
            const FaceEngine::AnalysisResult res = m_engine->analyzeFrame(*activeFrame, true, 0.363, frame);
            if (res.faceFound) {
                const double fw = static_cast<double>(activeFrame->cols);
                const double fh = static_cast<double>(activeFrame->rows);
                const bool qualityOk = (res.quality == FaceEngine::FaceQuality::Ok);
                emit analysisReady(
                    true,
                    qualityOk,
                    res.qualityHint,
                    res.box.x / fw,
                    res.box.y / fh,
                    res.box.width / fw,
                    res.box.height / fh,
                    res.liveness.statusCode(),
                    res.liveness.paperScore,
                    res.liveness.realScore,
                    res.liveness.screenScore,
                    res.liveness.bestConfidence(),
                    res.matchedPersonId,
                    res.matchedName,
                    res.similarity,
                    res.elapsedMs);
            } else {
                emit analysisReady(
                    false,
                    false,
                    QString(),
                    0.0,
                    0.0,
                    0.0,
                    0.0,
                    QStringLiteral("NONE"),
                    0.0,
                    0.0,
                    0.0,
                    0.0,
                    0,
                    QString(),
                    0.0,
                    res.elapsedMs);
            }
        }
    }

    cap.release();
}
