#include "CameraWorker.h"

#include "engine/FaceEngine.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QSize>

#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <vector>

#ifdef Q_OS_LINUX
#include <fcntl.h>
#include <linux/videodev2.h>
#include <sys/ioctl.h>
#include <unistd.h>
#endif

namespace {

qint64 steadyNowMs()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

QVariantList toNormBoxList(const std::vector<cv::Rect> &boxes, double fw, double fh)
{
    QVariantList out;
    out.reserve(static_cast<qsizetype>(boxes.size()));
    for (const cv::Rect &b : boxes) {
        QVariantMap boxMap;
        boxMap.insert(QStringLiteral("x"), b.x / fw);
        boxMap.insert(QStringLiteral("y"), b.y / fh);
        boxMap.insert(QStringLiteral("w"), b.width / fw);
        boxMap.insert(QStringLiteral("h"), b.height / fh);
        out.append(boxMap);
    }
    return out;
}

QString resolveMediaSource()
{
    if (QCoreApplication::instance()) {
        const QStringList args = QCoreApplication::arguments();
        for (int i = 1; i < args.size(); ++i) {
            if (args[i].startsWith(QStringLiteral("--camera-source="))) {
                return args[i].mid(16).trimmed();
            }
            if (args[i] == QStringLiteral("--camera-source") && (i + 1) < args.size()) {
                return args[i + 1].trimmed();
            }
        }
    }
    return qEnvironmentVariable("FACESENTINEL_CAMERA_SOURCE").trimmed();
}

bool isImageExtension(const QString &path)
{
    const QString ext = QFileInfo(path).suffix().toLower();
    return ext == QStringLiteral("jpg")
        || ext == QStringLiteral("jpeg")
        || ext == QStringLiteral("png")
        || ext == QStringLiteral("bmp")
        || ext == QStringLiteral("webp");
}

} // namespace

CameraWorker::CameraWorker(FaceEngine *engine, QObject *parent)
    : QObject(parent)
    , m_engine(engine)
{
    const QString rgb16Env = qEnvironmentVariable("FACESENTINEL_PREVIEW_RGB16").trimmed();
    if (rgb16Env == QStringLiteral("1")) {
        m_preferRgb16Preview = true;
    } else if (rgb16Env == QStringLiteral("0")) {
        m_preferRgb16Preview = false;
    } else {
        const QString quickBackend = qEnvironmentVariable("QT_QUICK_BACKEND").trimmed().toLower();
        const QString qpa = qEnvironmentVariable("QT_QPA_PLATFORM").trimmed().toLower();
        m_preferRgb16Preview = (quickBackend == QStringLiteral("software"))
            || qpa.startsWith(QStringLiteral("linuxfb"));
    }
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

    if (m_inferThread.joinable()) {
        m_inferThread.join();
    }
    if (m_thread.joinable()) {
        m_thread.join();
    }

    {
        std::lock_guard<std::mutex> lock(m_inferMutex);
        m_pendingInferFrame.release();
        m_pendingInferRawFrame.release();
        m_hasPendingInferFrame = false;
    }

    m_gate.reset();
    m_inferThread = std::thread(&CameraWorker::runInferenceLoop, this);
    m_thread = std::thread(&CameraWorker::runLoop, this);
    emit runningChanged(true);
    return true;
}

void CameraWorker::stop()
{
    const bool wasRunning = m_running.exchange(false);
    m_inferCv.notify_all();
    if (m_inferThread.joinable()) {
        m_inferThread.join();
    }
    if (m_thread.joinable()) {
        m_thread.join();
    }
    {
        std::lock_guard<std::mutex> lock(m_inferMutex);
        m_pendingInferFrame.release();
        m_pendingInferRawFrame.release();
        m_hasPendingInferFrame = false;
    }
    if (!wasRunning) {
        return;
    }
    m_gate.reset();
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

void CameraWorker::setMatchThreshold(double threshold)
{
    m_matchThreshold.store(std::clamp(threshold, 0.15, 0.90));
}

double CameraWorker::matchThreshold() const
{
    return m_matchThreshold.load();
}

void CameraWorker::setScreenOffDelaySec(int delaySec)
{
    const qint64 ms = delaySec <= 0 ? 0 : static_cast<qint64>(std::clamp(delaySec, 5, 600)) * 1000;
    m_gate.setScreenOffDelayMs(ms);
}

int CameraWorker::screenOffDelaySec() const
{
    return static_cast<int>(m_gate.screenOffDelayMs() / 1000);
}

void CameraWorker::setPreviewViewport(int width, int height, bool fillCrop)
{
    if (width > 0 && height > 0) {
        m_previewVpW.store(width);
        m_previewVpH.store(height);
    }
    m_previewFillCrop.store(fillCrop);
}

void CameraWorker::wakeFromSleep()
{
    m_gate.wakeFromSleep(steadyNowMs());
}

void CameraWorker::enterSleepNow()
{
    m_gate.enterSleepNow(steadyNowMs());
}

void CameraWorker::armCooldownHold(double cx, double cy, double w, double h, qint64 durationMs)
{
    m_gate.armCooldownHold(cx, cy, w, h, durationMs, steadyNowMs());
}

void CameraWorker::clearCooldownHold()
{
    m_gate.clearCooldownHold();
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

void CameraWorker::initAutoExposure()
{
#ifdef Q_OS_LINUX
    closeAutoExposure();
    if (qEnvironmentVariable("FACESENTINEL_AUTO_EXPOSURE", QStringLiteral("1")) == QStringLiteral("0")) {
        return;
    }

    const QDir sysDir(QStringLiteral("/sys/class/video4linux"));
    const QStringList entries = sysDir.entryList({QStringLiteral("v4l-subdev*")}, QDir::Dirs | QDir::NoDotAndDotDot);
    QString devPath;
    for (const QString &entry : entries) {
        QFile nameFile(sysDir.filePath(entry + QStringLiteral("/name")));
        if (nameFile.open(QIODevice::ReadOnly)) {
            const QByteArray name = nameFile.readAll().trimmed();
            if (name.contains("imx219")) {
                devPath = QStringLiteral("/dev/%1").arg(entry);
                break;
            }
        }
    }
    if (devPath.isEmpty()) {
        return;
    }

    const int fd = ::open(devPath.toUtf8().constData(), O_RDWR | O_NONBLOCK);
    if (fd < 0) {
        return;
    }

    auto queryAndGet = [fd](uint32_t cid, int &minOut, int &maxOut, int &valOut) -> bool {
        struct v4l2_queryctrl qctrl{};
        qctrl.id = cid;
        if (::ioctl(fd, VIDIOC_QUERYCTRL, &qctrl) < 0) {
            return false;
        }
        struct v4l2_control ctrl{};
        ctrl.id = cid;
        if (::ioctl(fd, VIDIOC_G_CTRL, &ctrl) < 0) {
            return false;
        }
        minOut = qctrl.minimum;
        maxOut = qctrl.maximum;
        valOut = ctrl.value;
        return true;
    };

    if (!queryAndGet(V4L2_CID_EXPOSURE, m_aeExpMin, m_aeExpMax, m_aeExpVal)
        || !queryAndGet(V4L2_CID_ANALOGUE_GAIN, m_aeAnaMin, m_aeAnaMax, m_aeAnaVal)) {
        ::close(fd);
        return;
    }

    int rawDigMax = 384;
    if (queryAndGet(V4L2_CID_DIGITAL_GAIN, m_aeDigMin, rawDigMax, m_aeDigVal)) {
        m_aeDigMax = std::clamp(384, m_aeDigMin, rawDigMax);
    } else {
        m_aeDigMin = 256;
        m_aeDigMax = 256;
        m_aeDigVal = 256;
    }

    m_aeAnaMax = std::min(m_aeAnaMax, 210);
    m_aeSubdevFd = fd;
    m_aeCounter = 0;
#endif
}

void CameraWorker::closeAutoExposure()
{
#ifdef Q_OS_LINUX
    if (m_aeSubdevFd >= 0) {
        ::close(m_aeSubdevFd);
        m_aeSubdevFd = -1;
    }
#endif
}

void CameraWorker::updateAutoExposure(const cv::Mat &frameBgr)
{
#ifdef Q_OS_LINUX
    if (m_aeSubdevFd < 0 || frameBgr.empty() || (m_aeCounter++ % 4) != 0) {
        return;
    }

    const int roiX = frameBgr.cols / 5;
    const int roiY = frameBgr.rows / 5;
    const int roiW = std::max(1, frameBgr.cols * 3 / 5);
    const int roiH = std::max(1, frameBgr.rows * 3 / 5);
    cv::Mat thumb;
    cv::resize(frameBgr(cv::Rect(roiX, roiY, roiW, roiH)), thumb, cv::Size(96, 72), 0, 0, cv::INTER_NEAREST);
    const cv::Scalar m = cv::mean(thumb);
    const double avg = 0.114 * m[0] + 0.587 * m[1] + 0.299 * m[2];

    constexpr double kTargetLuma = 118.0;
    constexpr double kLowLuma = 104.0;
    constexpr double kHighLuma = 132.0;
    if (avg >= kLowLuma && avg <= kHighLuma) {
        return;
    }

    int nextExp = m_aeExpVal;
    int nextAna = m_aeAnaVal;
    int nextDig = m_aeDigVal;

    auto setCtrl = [this](uint32_t cid, int val) -> bool {
        struct v4l2_control ctrl{};
        ctrl.id = cid;
        ctrl.value = val;
        return ::ioctl(m_aeSubdevFd, VIDIOC_S_CTRL, &ctrl) >= 0;
    };

    if (avg > kHighLuma) {
        const double ratio = std::clamp(kTargetLuma / std::max(avg, 1.0), 0.35, 0.92);
        if (nextDig > m_aeDigMin) {
            nextDig = std::clamp(static_cast<int>(std::lround(nextDig * (0.55 + 0.45 * ratio))), m_aeDigMin, m_aeDigMax);
        } else if (nextAna > 64) {
            const int step = std::max(4, static_cast<int>(std::lround((nextAna - 64) * 0.45)));
            nextAna = std::max(64, nextAna - step);
        } else if (nextExp > std::max(m_aeExpMin, 260)) {
            const int targetExp = static_cast<int>(std::lround(nextExp * (0.55 + 0.45 * ratio)));
            nextExp = std::clamp(targetExp, std::max(m_aeExpMin, 260), m_aeExpMax);
        } else if (nextAna > m_aeAnaMin) {
            const int step = std::max(4, static_cast<int>(std::lround((nextAna - m_aeAnaMin) * 0.45)));
            nextAna = std::max(m_aeAnaMin, nextAna - step);
        } else if (nextExp > m_aeExpMin) {
            const int targetExp = static_cast<int>(std::lround(nextExp * (0.55 + 0.45 * ratio)));
            nextExp = std::clamp(targetExp, m_aeExpMin, m_aeExpMax);
        }
    } else {
        const double ratio = std::clamp(kTargetLuma / std::max(avg, 12.0), 1.08, 2.2);
        if (nextExp < m_aeExpMax) {
            const int targetExp = static_cast<int>(std::lround(nextExp * (0.55 + 0.45 * ratio)));
            nextExp = std::clamp(std::max(nextExp + 16, targetExp), m_aeExpMin, m_aeExpMax);
        } else if (nextAna < m_aeAnaMax) {
            const int step = std::max(4, static_cast<int>(std::lround((m_aeAnaMax - nextAna) * 0.35)));
            nextAna = std::min(m_aeAnaMax, nextAna + step);
        } else if (avg < 72.0 && nextDig < m_aeDigMax) {
            const int step = std::max(8, static_cast<int>(std::lround((m_aeDigMax - nextDig) * 0.35)));
            nextDig = std::min(m_aeDigMax, nextDig + step);
        }
    }

    if (nextExp != m_aeExpVal && setCtrl(V4L2_CID_EXPOSURE, nextExp)) {
        m_aeExpVal = nextExp;
    }
    if (nextAna != m_aeAnaVal && setCtrl(V4L2_CID_ANALOGUE_GAIN, nextAna)) {
        m_aeAnaVal = nextAna;
    }
    if (nextDig != m_aeDigVal && setCtrl(V4L2_CID_DIGITAL_GAIN, nextDig)) {
        m_aeDigVal = nextDig;
    }
#else
    Q_UNUSED(frameBgr);
#endif
}

bool CameraWorker::openCamera(cv::VideoCapture &cap,
                              cv::Mat &staticFrameOut,
                              bool &isSimulatedOut,
                              bool &isVideoFileOut,
                              bool &isHardwareIspManagedOut,
                              int &simFpsOut,
                              QString &sourceLabel)
{
    staticFrameOut.release();
    isSimulatedOut = false;
    isVideoFileOut = false;
    isHardwareIspManagedOut = false;
    bool fpsOk = false;
    const int envFps = qEnvironmentVariableIntValue("FACESENTINEL_CAMERA_FPS", &fpsOk);
    simFpsOut = fpsOk ? std::clamp(envFps, 1, 30) : 15;

    const QString mediaSource = resolveMediaSource();
    if (!mediaSource.isEmpty()) {
        const QFileInfo fi(mediaSource);
        if (isImageExtension(mediaSource)) {
            const cv::Mat img = cv::imread(mediaSource.toStdString(), cv::IMREAD_COLOR);
            if (!img.empty()) {
                staticFrameOut = img;
                isSimulatedOut = true;
                sourceLabel = QStringLiteral("模拟图片: %1 (%2x%3)")
                                  .arg(fi.fileName())
                                  .arg(img.cols)
                                  .arg(img.rows);
                return true;
            }
            return false;
        }
        if (cap.open(mediaSource.toStdString(), cv::CAP_ANY)) {
            isSimulatedOut = true;
            isVideoFileOut = true;
            const double rawFps = cap.get(cv::CAP_PROP_FPS);
            if (!fpsOk && rawFps >= 1.0 && rawFps <= 60.0) {
                simFpsOut = std::clamp(static_cast<int>(std::lround(rawFps)), 1, 30);
            }
            const int actualW = static_cast<int>(cap.get(cv::CAP_PROP_FRAME_WIDTH));
            const int actualH = static_cast<int>(cap.get(cv::CAP_PROP_FRAME_HEIGHT));
            sourceLabel = QStringLiteral("模拟视频: %1 (%2x%3)")
                              .arg(fi.fileName())
                              .arg(actualW)
                              .arg(actualH);
            return true;
        }
        return false;
    }

    const QString customPipeline = qEnvironmentVariable("FACESENTINEL_CAMERA_PIPELINE");
    if (!customPipeline.isEmpty()) {
        if (cap.open(customPipeline.toStdString(), cv::CAP_GSTREAMER)) {
            isHardwareIspManagedOut = customPipeline.contains(QStringLiteral("libcamerasrc"));
            sourceLabel = QStringLiteral("自定义 GStreamer 流水线");
            return true;
        }
    }

    const QString backend = qEnvironmentVariable("FACESENTINEL_CAMERA_BACKEND", QStringLiteral("auto")).trimmed().toLower();
    if (backend == QStringLiteral("sim")) {
        return false;
    }

    bool wOk = false;
    bool hOk = false;
    const int envW = qEnvironmentVariableIntValue("FACESENTINEL_CAMERA_WIDTH", &wOk);
    const int envH = qEnvironmentVariableIntValue("FACESENTINEL_CAMERA_HEIGHT", &hOk);
    const bool hasCustomSize = wOk && hOk && envW >= 160 && envH >= 120;

#ifdef Q_OS_LINUX
    const int reqW = hasCustomSize ? envW : 1280;
    const int reqH = hasCustomSize ? envH : 960;
    const int captureFps = fpsOk ? std::clamp(envFps, 1, 30) : 30;

    const bool preferV4l2 = (qEnvironmentVariable("FACESENTINEL_PREFER_V4L2", QStringLiteral("0")) == QStringLiteral("1"))
        || (backend == QStringLiteral("v4l2"))
        || (backend == QStringLiteral("gstreamer"));
    if (!preferV4l2 && (backend == QStringLiteral("auto") || backend == QStringLiteral("libcamera"))) {
        bool hasImx219 = false;
        const QDir v4lDir(QStringLiteral("/sys/class/video4linux"));
        for (const QString &entry : v4lDir.entryList({QStringLiteral("v4l-subdev*")}, QDir::Dirs | QDir::NoDotAndDotDot)) {
            QFile nf(v4lDir.filePath(entry + QStringLiteral("/name")));
            if (nf.open(QIODevice::ReadOnly) && nf.readAll().toLower().contains("imx219")) {
                hasImx219 = true;
                break;
            }
        }
        QStringList libcamPipes;
        if (hasImx219 && (!hasCustomSize || (reqW * 3 == reqH * 4))) {
            libcamPipes << QStringLiteral("libcamerasrc ! video/x-raw,format=NV12,width=3280,height=2464 ! "
                                          "videoscale method=1 ! video/x-raw,format=NV12,width=%1,height=%2 ! "
                                          "videoconvert ! video/x-raw,format=BGR ! appsink max-buffers=1 drop=true sync=false")
                               .arg(reqW)
                               .arg(reqH);
        }
        if (!hasImx219) {
            libcamPipes << QStringLiteral("libcamerasrc ! video/x-raw,format=BGR,width=%1,height=%2,framerate=%3/1 ! "
                                          "appsink max-buffers=1 drop=true sync=false")
                               .arg(reqW)
                               .arg(reqH)
                               .arg(captureFps)
                        << QStringLiteral("libcamerasrc ! video/x-raw,format=BGR,width=%1,height=%2 ! "
                                          "videorate drop-only=true ! video/x-raw,format=BGR,framerate=%3/1 ! "
                                          "appsink max-buffers=1 drop=true sync=false")
                               .arg(reqW)
                               .arg(reqH)
                               .arg(captureFps)
                        << QStringLiteral("libcamerasrc ! video/x-raw,format=NV12,width=%1,height=%2,framerate=%3/1 ! "
                                          "videoconvert ! video/x-raw,format=BGR ! appsink max-buffers=1 drop=true sync=false")
                               .arg(reqW)
                               .arg(reqH)
                               .arg(captureFps)
                        << QStringLiteral("libcamerasrc ! video/x-raw,format=NV12,width=%1,height=%2 ! "
                                          "videorate drop-only=true ! video/x-raw,format=NV12,framerate=%3/1 ! "
                                          "videoconvert ! video/x-raw,format=BGR ! appsink max-buffers=1 drop=true sync=false")
                               .arg(reqW)
                               .arg(reqH)
                               .arg(captureFps);
        }
        libcamPipes << QStringLiteral("libcamerasrc ! video/x-raw,format=NV12,width=%1,height=%2 ! "
                                      "videoconvert ! video/x-raw,format=BGR ! appsink max-buffers=1 drop=true sync=false")
                           .arg(reqW)
                           .arg(reqH);
        if (reqW != 1280 || reqH != 960) {
            libcamPipes << QStringLiteral("libcamerasrc ! video/x-raw,format=NV12,width=1280,height=960 ! "
                                          "videoconvert ! video/x-raw,format=BGR ! appsink max-buffers=1 drop=true sync=false");
        }
        libcamPipes << QStringLiteral("libcamerasrc ! video/x-raw,format=NV12,width=1280,height=720 ! "
                                      "videoconvert ! video/x-raw,format=BGR ! appsink max-buffers=1 drop=true sync=false")
                    << QStringLiteral("libcamerasrc ! video/x-raw,format=NV12 ! "
                                      "videoconvert ! video/x-raw,format=BGR ! appsink max-buffers=1 drop=true sync=false");
        for (const QString &pipe : libcamPipes) {
            if (cap.open(pipe.toStdString(), cv::CAP_GSTREAMER)) {
                isHardwareIspManagedOut = true;
                const int actualW = static_cast<int>(cap.get(cv::CAP_PROP_FRAME_WIDTH));
                const int actualH = static_cast<int>(cap.get(cv::CAP_PROP_FRAME_HEIGHT));
                const QString tag = hasImx219 ? QStringLiteral("libcamera RKISP1") : QStringLiteral("libcamera");
                sourceLabel = (actualW > 0 && actualH > 0)
                    ? QStringLiteral("%1 (%2x%3)").arg(tag).arg(actualW).arg(actualH)
                    : tag;
                return true;
            }
        }
    }

    QString videoDev = qEnvironmentVariable("FACESENTINEL_VIDEO_DEV").trimmed();
    if (videoDev.isEmpty()) {
        bool idxOk = false;
        const int camIdx = qEnvironmentVariableIntValue("FACESENTINEL_CAMERA_INDEX", &idxOk);
        if (idxOk && camIdx >= 0) {
            videoDev = QStringLiteral("/dev/video%1").arg(camIdx);
        } else {
            for (int idx = 0; idx < 10; ++idx) {
                const QString cand = QStringLiteral("/dev/video%1").arg(idx);
                if (QFile::exists(cand)) {
                    videoDev = cand;
                    break;
                }
            }
            if (videoDev.isEmpty()) {
                videoDev = QStringLiteral("/dev/video0");
            }
        }
    }

    if (backend == QStringLiteral("auto") || backend == QStringLiteral("gstreamer")) {
        QStringList pipes;
        pipes << QStringLiteral("v4l2src device=%1 ! video/x-raw,format=YUY2,width=%2,height=%3 ! "
                                "videoconvert ! video/x-raw,format=BGR ! appsink max-buffers=1 drop=true sync=false")
                     .arg(videoDev)
                     .arg(reqW)
                     .arg(reqH)
              << QStringLiteral("v4l2src device=%1 ! image/jpeg,width=%2,height=%3 ! jpegdec ! "
                                "videoconvert ! video/x-raw,format=BGR ! appsink max-buffers=1 drop=true sync=false")
                     .arg(videoDev)
                     .arg(reqW)
                     .arg(reqH);
        if (reqW != 1280 || reqH != 960) {
            pipes << QStringLiteral("v4l2src device=%1 ! video/x-raw,format=YUY2,width=1280,height=960 ! "
                                    "videoconvert ! video/x-raw,format=BGR ! appsink max-buffers=1 drop=true sync=false")
                         .arg(videoDev);
        }
        pipes << QStringLiteral("v4l2src device=%1 ! video/x-raw,format=YUY2 ! "
                                "videoconvert ! video/x-raw,format=BGR ! appsink max-buffers=1 drop=true sync=false").arg(videoDev)
              << QStringLiteral("v4l2src device=%1 ! videoconvert ! video/x-raw,format=BGR ! appsink max-buffers=1 drop=true sync=false").arg(videoDev)
              << QStringLiteral("v4l2src device=%1 ! video/x-raw,format=YUY2,width=1280,height=720 ! "
                                "videoconvert ! video/x-raw,format=BGR ! appsink max-buffers=1 drop=true sync=false").arg(videoDev)
              << QStringLiteral("v4l2src device=%1 ! video/x-raw,format=YUY2,width=1920,height=1080 ! "
                                "videoconvert ! video/x-raw,format=BGR ! appsink max-buffers=1 drop=true sync=false").arg(videoDev);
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
    }

    if (cap.open(videoDev.toStdString(), cv::CAP_V4L2) || cap.open(videoDev.toStdString(), cv::CAP_ANY)) {
        cap.set(cv::CAP_PROP_FOURCC, cv::VideoWriter::fourcc('M', 'J', 'P', 'G'));
        cap.set(cv::CAP_PROP_FRAME_WIDTH, reqW);
        cap.set(cv::CAP_PROP_FRAME_HEIGHT, reqH);
        const int actualW = static_cast<int>(cap.get(cv::CAP_PROP_FRAME_WIDTH));
        const int actualH = static_cast<int>(cap.get(cv::CAP_PROP_FRAME_HEIGHT));
        sourceLabel = QStringLiteral("%1 (%2x%3 V4L2)").arg(videoDev).arg(actualW).arg(actualH);
        return true;
    }
#else
    const int reqW = hasCustomSize ? envW : 1280;
    const int reqH = hasCustomSize ? envH : 720;
    bool ok = false;
    const int camIndex = qEnvironmentVariableIntValue("FACESENTINEL_CAMERA_INDEX", &ok);
    const int idx = ok ? camIndex : 0;

    const bool opened = (backend == QStringLiteral("dshow"))
        ? cap.open(idx, cv::CAP_DSHOW)
        : (cap.open(idx, cv::CAP_DSHOW) || cap.open(idx, cv::CAP_MSMF) || cap.open(idx, cv::CAP_ANY));
    if (opened) {
        cap.set(cv::CAP_PROP_FOURCC, cv::VideoWriter::fourcc('M', 'J', 'P', 'G'));
        cap.set(cv::CAP_PROP_FRAME_WIDTH, reqW);
        cap.set(cv::CAP_PROP_FRAME_HEIGHT, reqH);
        const int actualW = static_cast<int>(cap.get(cv::CAP_PROP_FRAME_WIDTH));
        const int actualH = static_cast<int>(cap.get(cv::CAP_PROP_FRAME_HEIGHT));
        sourceLabel = QStringLiteral("Camera #%1 (%2x%3)").arg(idx).arg(actualW).arg(actualH);
        return true;
    }
#endif

    return false;
}

void CameraWorker::submitInferenceFrame(const cv::Mat &activeFrame, const cv::Mat &rawFrame)
{
    if (!m_engine || activeFrame.empty()) {
        return;
    }
    {
        std::lock_guard<std::mutex> lock(m_inferMutex);
        m_pendingInferFrame = activeFrame;
        m_pendingInferRawFrame = rawFrame;
        m_hasPendingInferFrame = true;
    }
    m_inferCv.notify_one();
}

void CameraWorker::runLoop()
{
    emit statusChanged(QStringLiteral("正在打开摄像头..."));

    cv::VideoCapture cap;
    cv::Mat staticFrame;
    bool isSimulated = false;
    bool isVideoFile = false;
    bool isHardwareIspManaged = false;
    int simFps = 15;
    QString sourceLabel;
    if (!openCamera(cap, staticFrame, isSimulated, isVideoFile, isHardwareIspManaged, simFps, sourceLabel)) {
        emit statusChanged(QStringLiteral("未检测到可用摄像头设备"));
        m_running.store(false);
        m_inferCv.notify_all();
        emit runningChanged(false);
        return;
    }

    emit statusChanged(QStringLiteral("已连接: %1").arg(sourceLabel));
    if (!isSimulated && !isHardwareIspManaged) {
        initAutoExposure();
    }

    const bool enableIspEnhance = !isSimulated && !isHardwareIspManaged
        && (qEnvironmentVariable("FACESENTINEL_ISP_ENHANCE", QStringLiteral("1")) != QStringLiteral("0"));
    const int simFrameDelayMs = std::max(15, 1000 / std::max(1, simFps));
    bool rotateOk = false;
    const int rotateDeg = qEnvironmentVariableIntValue("FACESENTINEL_CAMERA_ROTATE", &rotateOk);

    cv::Mat frame;
    cv::Mat enhanced;
    cv::Mat previewBgr;
    cv::Mat previewOut;
    while (m_running.load()) {
        if (!staticFrame.empty()) {
            frame = staticFrame.clone();
            std::this_thread::sleep_for(std::chrono::milliseconds(simFrameDelayMs));
        } else {
            if (!cap.read(frame) || frame.empty()) {
                if (isVideoFile) {
                    if (!cap.set(cv::CAP_PROP_POS_FRAMES, 0)) {
                        const QString mediaSource = resolveMediaSource();
                        cap.release();
                        cap.open(mediaSource.toStdString(), cv::CAP_ANY);
                    }
                    std::this_thread::sleep_for(std::chrono::milliseconds(simFrameDelayMs));
                    continue;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(15));
                continue;
            }
            if (isVideoFile) {
                std::this_thread::sleep_for(std::chrono::milliseconds(simFrameDelayMs));
            }
        }

        if (rotateOk) {
            if (rotateDeg == 90) {
                cv::rotate(frame, frame, cv::ROTATE_90_CLOCKWISE);
            } else if (rotateDeg == 180) {
                cv::rotate(frame, frame, cv::ROTATE_180);
            } else if (rotateDeg == 270) {
                cv::rotate(frame, frame, cv::ROTATE_90_COUNTERCLOCKWISE);
            }
        }

        if (m_gate.isScreenSleeping()) {
            submitInferenceFrame(frame.clone(), cv::Mat());
            const int sleepMs = (m_gate.mode() == InferenceGate::Mode::WakeVerify) ? 60 : 120;
            std::this_thread::sleep_for(std::chrono::milliseconds(sleepMs));
            continue;
        }

        if (!isSimulated && !isHardwareIspManaged) {
            updateAutoExposure(frame);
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

        const cv::Mat safeActive = activeFrame->clone();
        const cv::Mat safeRaw = (activeFrame != &frame) ? frame.clone() : cv::Mat();

        {
            std::lock_guard<std::mutex> lock(m_frameMutex);
            m_latestFrame = safeActive;
            m_latestRawFrame = safeRaw;
        }

        if (m_preferRgb16Preview) {
            int vpW = m_previewVpW.load();
            int vpH = m_previewVpH.load();
            if (vpW <= 0 || vpH <= 0) {
                vpW = 320;
                vpH = 240;
            }
            const Qt::AspectRatioMode mode = m_previewFillCrop.load()
                ? Qt::KeepAspectRatioByExpanding
                : Qt::KeepAspectRatio;
            QSize target = QSize(activeFrame->cols, activeFrame->rows).scaled(QSize(vpW, vpH), mode);
            int outW = std::clamp(target.width(), 64, activeFrame->cols);
            int outH = std::clamp(target.height(), 64, activeFrame->rows);
            if (outW == activeFrame->cols && outH == activeFrame->rows) {
                cv::cvtColor(*activeFrame, previewOut, cv::COLOR_BGR2BGR565);
            } else {
                cv::resize(*activeFrame, previewBgr, cv::Size(outW, outH), 0, 0, cv::INTER_LINEAR);
                cv::cvtColor(previewBgr, previewOut, cv::COLOR_BGR2BGR565);
            }
            QImage qimg(previewOut.data, previewOut.cols, previewOut.rows, static_cast<int>(previewOut.step), QImage::Format_RGB16);
            emit frameReady(qimg.copy());
        } else {
            cv::cvtColor(*activeFrame, previewOut, cv::COLOR_BGR2RGB);
            QImage qimg(previewOut.data, previewOut.cols, previewOut.rows, static_cast<int>(previewOut.step), QImage::Format_RGB888);
            emit frameReady(qimg.copy());
        }

        submitInferenceFrame(safeActive, safeRaw);
    }

    m_inferCv.notify_all();
    closeAutoExposure();
    cap.release();
}

void CameraWorker::runInferenceLoop()
{
    QElapsedTimer inferTimer;
    bool wasStandby = false;
    bool wasSleeping = false;
    bool detectWidthOk = false;
    const int envDetectWidth = qEnvironmentVariableIntValue("FACESENTINEL_DETECT_WIDTH", &detectWidthOk);
#ifdef Q_OS_LINUX
    const int defaultDetectWidth = 320;
#else
    const int defaultDetectWidth = 480;
#endif
    const int detectMaxWidth = detectWidthOk ? std::clamp(envDetectWidth, 160, 1280) : defaultDetectWidth;

    auto waitInterruptibly = [this](qint64 ms) {
        if (ms <= 0 || !m_running.load()) {
            return;
        }
        std::unique_lock<std::mutex> lock(m_inferMutex);
        m_inferCv.wait_for(lock, std::chrono::milliseconds(ms), [this]() {
            return !m_running.load();
        });
    };

    while (m_running.load()) {
        cv::Mat activeFrame;
        cv::Mat rawFrame;
        {
            std::unique_lock<std::mutex> lock(m_inferMutex);
            m_inferCv.wait(lock, [this]() {
                return !m_running.load() || m_hasPendingInferFrame;
            });
            if (!m_running.load()) {
                break;
            }
            activeFrame = std::move(m_pendingInferFrame);
            rawFrame = std::move(m_pendingInferRawFrame);
            m_hasPendingInferFrame = false;
        }

        if (!m_engine || activeFrame.empty()) {
            continue;
        }

        bool forceAnalyzeThisFrame = false;
        if (m_gate.isScreenSleeping()) {
            const qint64 nowMs = steadyNowMs();
            const InferenceGate::TickAction sleepAction = m_gate.evaluateTick(activeFrame, nowMs);
            if (sleepAction == InferenceGate::TickAction::SkipSleep) {
                if (!wasSleeping) {
                    wasSleeping = true;
                    wasStandby = true;
                    emit screenSleepChanged(true);
                    emit analysisReady(
                        false, 0, false, QString(), 0.0, 0.0, 0.0, 0.0, QVariantList(),
                        QStringLiteral("NONE"), 0.0, 0.0, 0.0, 0.0, 0,
                        QString(), QString(), QString(), 0, 0, QString(), 0.0, 0.0,
                        QStringLiteral("SLEEP_SCREEN"));
                }
                waitInterruptibly(200);
                continue;
            }
            if (sleepAction == InferenceGate::TickAction::WakeVerifyFace) {
                std::vector<FaceEngine::DetectedFace> detected;
                m_engine->detectAllFaces(activeFrame, detected, 320);
                if (!m_gate.onWakeVerifyResult(activeFrame, detected, activeFrame.cols, activeFrame.rows, nowMs)) {
                    const int sleepMs = (m_gate.mode() == InferenceGate::Mode::WakeVerify) ? 60 : 250;
                    waitInterruptibly(sleepMs);
                    continue;
                }
                wasSleeping = false;
                wasStandby = false;
                forceAnalyzeThisFrame = true;
                emit screenSleepChanged(false);
            } else if (wasSleeping) {
                wasSleeping = false;
                emit screenSleepChanged(false);
            }
        } else if (wasSleeping) {
            wasSleeping = false;
            emit screenSleepChanged(false);
        }

        const qint64 minIntervalMs = std::max<qint64>(30, 1000 / std::max(1, m_inferenceFpsLimit.load()));
        if (!forceAnalyzeThisFrame && inferTimer.isValid()) {
            const qint64 elapsed = inferTimer.elapsed();
            if (elapsed < minIntervalMs) {
                waitInterruptibly(minIntervalMs - elapsed);
                if (!m_running.load()) {
                    break;
                }
                std::lock_guard<std::mutex> lock(m_inferMutex);
                if (m_hasPendingInferFrame) {
                    activeFrame = std::move(m_pendingInferFrame);
                    rawFrame = std::move(m_pendingInferRawFrame);
                    m_hasPendingInferFrame = false;
                }
            }
        }
        inferTimer.restart();

        const qint64 nowMs = steadyNowMs();
        const double fw = static_cast<double>(activeFrame.cols);
        const double fh = static_cast<double>(activeFrame.rows);
        const cv::Mat &livenessSource = rawFrame.empty() ? activeFrame : rawFrame;
        const InferenceGate::TickAction action = m_gate.evaluateTick(activeFrame, nowMs);

        if (action == InferenceGate::TickAction::SkipSleep) {
            if (!wasSleeping) {
                wasSleeping = true;
                wasStandby = true;
                emit screenSleepChanged(true);
                emit analysisReady(
                    false, 0, false, QString(), 0.0, 0.0, 0.0, 0.0, QVariantList(),
                    QStringLiteral("NONE"), 0.0, 0.0, 0.0, 0.0, 0,
                    QString(), QString(), QString(), 0, 0, QString(), 0.0, 0.0,
                    QStringLiteral("SLEEP_SCREEN"));
            }
            continue;
        }

        if (action == InferenceGate::TickAction::SkipStandby) {
            if (!wasStandby) {
                wasStandby = true;
                emit analysisReady(
                    false,
                    0,
                    false,
                    QString(),
                    0.0,
                    0.0,
                    0.0,
                    0.0,
                    QVariantList(),
                    QStringLiteral("NONE"),
                    0.0,
                    0.0,
                    0.0,
                    0.0,
                    0,
                    QString(),
                    QString(),
                    QString(),
                    0,
                    0,
                    QString(),
                    0.0,
                    0.0,
                    QStringLiteral("STANDBY"));
            }
            continue;
        }

        auto emitAnalysis = [&](const FaceEngine::AnalysisResult &res, const QString &modeStr) {
            if (res.faceFound) {
                const bool qualityOk = (res.quality == FaceEngine::FaceQuality::Ok);
                emit analysisReady(
                    true,
                    res.faceCount,
                    qualityOk,
                    res.qualityHint,
                    res.box.x / fw,
                    res.box.y / fh,
                    res.box.width / fw,
                    res.box.height / fh,
                    toNormBoxList(res.allBoxes, fw, fh),
                    res.liveness.statusCode(),
                    res.liveness.paperScore,
                    res.liveness.realScore,
                    res.liveness.screenScore,
                    res.liveness.bestConfidence(),
                    res.matchedPersonId,
                    res.matchedPersonUuid,
                    res.matchedName,
                    res.matchedPersonType,
                    res.matchedValidFrom,
                    res.matchedValidTo,
                    res.matchedScheduleJson,
                    res.similarity,
                    res.elapsedMs,
                    modeStr);
            } else {
                emit analysisReady(
                    false,
                    0,
                    false,
                    QString(),
                    0.0,
                    0.0,
                    0.0,
                    0.0,
                    QVariantList(),
                    QStringLiteral("NONE"),
                    0.0,
                    0.0,
                    0.0,
                    0.0,
                    0,
                    QString(),
                    QString(),
                    QString(),
                    0,
                    0,
                    QString(),
                    0.0,
                    res.elapsedMs,
                    modeStr);
            }
        };

        if (action == InferenceGate::TickAction::DetectOnly) {
            wasStandby = false;
            QElapsedTimer detTimer;
            detTimer.start();
            std::vector<FaceEngine::DetectedFace> detected;
            m_engine->detectAllFaces(activeFrame, detected, detectMaxWidth);
            const double detMs = static_cast<double>(detTimer.nsecsElapsed()) / 1e6;
            const auto holdEval = m_gate.evaluateDetectOnlyResult(detected, activeFrame.cols, activeFrame.rows);
            if (holdEval == InferenceGate::HoldEvaluation::ContinueHold) {
                if (detected.empty()) {
                    emit analysisReady(
                        false,
                        0,
                        false,
                        QString(),
                        0.0,
                        0.0,
                        0.0,
                        0.0,
                        QVariantList(),
                        QStringLiteral("COOLDOWN_HOLD"),
                        0.0,
                        0.0,
                        0.0,
                        0.0,
                        0,
                        QString(),
                        QString(),
                        QString(),
                        0,
                        0,
                        QString(),
                        0.0,
                        detMs,
                        QStringLiteral("COOLDOWN_HOLD"));
                } else {
                    const cv::Rect &b = detected[0].box;
                    emit analysisReady(
                        true,
                        1,
                        true,
                        QString(),
                        b.x / fw,
                        b.y / fh,
                        b.width / fw,
                        b.height / fh,
                        toNormBoxList({b}, fw, fh),
                        QStringLiteral("COOLDOWN_HOLD"),
                        0.0,
                        0.0,
                        0.0,
                        0.0,
                        0,
                        QString(),
                        QString(),
                        QString(),
                        0,
                        0,
                        QString(),
                        0.0,
                        detMs,
                        QStringLiteral("COOLDOWN_HOLD"));
                }
                continue;
            }

            const FaceEngine::AnalysisResult res = m_engine->analyzeDetected(
                activeFrame, detected, true, m_matchThreshold.load(), livenessSource, true);
            m_gate.onFullAnalysisDone(activeFrame, res.faceFound, nowMs);
            wasStandby = (m_gate.mode() == InferenceGate::Mode::Standby);
            emitAnalysis(res, wasStandby ? QStringLiteral("STANDBY") : QStringLiteral("ACTIVE"));
            continue;
        }

        const FaceEngine::AnalysisResult res = m_engine->analyzeFrame(
            activeFrame, true, m_matchThreshold.load(), livenessSource, true, detectMaxWidth);
        m_gate.onFullAnalysisDone(activeFrame, res.faceFound, nowMs);
        wasStandby = (m_gate.mode() == InferenceGate::Mode::Standby);
        emitAnalysis(res, wasStandby ? QStringLiteral("STANDBY") : QStringLiteral("ACTIVE"));
    }
}
