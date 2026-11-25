#include "FaceEngine.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>

#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <cmath>

FaceEngine::FaceEngine(QObject *parent)
    : QObject(parent)
{
}

bool FaceEngine::initialize(const QString &modelsDirOverride, int maxCpuThreads)
{
    setThreadLimit(maxCpuThreads);
    m_modelsDir = resolveModelsDirectory(modelsDirOverride);

    m_detectorReady = false;
    m_recognizerReady = false;
    m_livenessReady = false;
    m_hasV1 = false;

    if (m_modelsDir.isEmpty()) {
        return false;
    }

    const QDir dir(m_modelsDir);

    const QString yunetPath = dir.filePath(QStringLiteral("face_detection_yunet_2023mar.onnx"));
    if (QFileInfo::exists(yunetPath)) {
        try {
            m_detector = cv::FaceDetectorYN::create(
                yunetPath.toStdString(),
                "",
                cv::Size(320, 320),
                0.6f,
                0.3f,
                5000,
                cv::dnn::DNN_BACKEND_OPENCV,
                cv::dnn::DNN_TARGET_CPU);
            m_detectorReady = !m_detector.empty();
        } catch (const cv::Exception &) {
            m_detectorReady = false;
        }
    }

    const QString sfacePath = dir.filePath(QStringLiteral("face_recognition_sface_2021dec.onnx"));
    if (QFileInfo::exists(sfacePath)) {
        try {
            m_recognizer = cv::FaceRecognizerSF::create(
                sfacePath.toStdString(),
                "",
                cv::dnn::DNN_BACKEND_OPENCV,
                cv::dnn::DNN_TARGET_CPU);
            m_recognizerReady = !m_recognizer.empty();
        } catch (const cv::Exception &) {
            m_recognizerReady = false;
        }
    }

    const QString fasV2Path = dir.filePath(QStringLiteral("2.7_80x80_MiniFASNetV2.onnx"));
    if (QFileInfo::exists(fasV2Path)) {
        try {
            m_livenessNetV2 = cv::dnn::readNetFromONNX(fasV2Path.toStdString());
            m_livenessNetV2.setPreferableBackend(cv::dnn::DNN_BACKEND_OPENCV);
            m_livenessNetV2.setPreferableTarget(cv::dnn::DNN_TARGET_CPU);
            m_livenessReady = !m_livenessNetV2.empty();
        } catch (const cv::Exception &) {
            m_livenessReady = false;
        }
    }

    const QString fasV1Path = dir.filePath(QStringLiteral("4_0_0_80x80_MiniFASNetV1SE.onnx"));
    if (QFileInfo::exists(fasV1Path)) {
        try {
            m_livenessNetV1 = cv::dnn::readNetFromONNX(fasV1Path.toStdString());
            m_livenessNetV1.setPreferableBackend(cv::dnn::DNN_BACKEND_OPENCV);
            m_livenessNetV1.setPreferableTarget(cv::dnn::DNN_TARGET_CPU);
            m_hasV1 = !m_livenessNetV1.empty();
        } catch (const cv::Exception &) {
            m_hasV1 = false;
        }
    }

    return m_livenessReady || m_detectorReady || m_recognizerReady;
}

void FaceEngine::setThreadLimit(int threads)
{
    m_threadLimit = std::clamp(threads, 1, 6);
    cv::setNumThreads(m_threadLimit);
}

int FaceEngine::threadLimit() const
{
    return m_threadLimit;
}

bool FaceEngine::isDetectorReady() const
{
    return m_detectorReady;
}

bool FaceEngine::isRecognizerReady() const
{
    return m_recognizerReady;
}

bool FaceEngine::isLivenessReady() const
{
    return m_livenessReady;
}

QString FaceEngine::modelsDirectory() const
{
    return m_modelsDir;
}

QString FaceEngine::statusSummary() const
{
    QStringList parts;
    parts << (m_detectorReady ? QStringLiteral("YuNet 就绪") : QStringLiteral("YuNet 未部署"));
    parts << (m_livenessReady ? QStringLiteral("MiniFASNet 活体就绪") : QStringLiteral("活体模型未部署"));
    parts << (m_recognizerReady ? QStringLiteral("SFace 特征就绪") : QStringLiteral("SFace 未部署"));
    return parts.join(QStringLiteral(" · "));
}

FaceEngine::LivenessResult FaceEngine::checkLiveness(const cv::Mat &frameBgr, const cv::Rect &faceBox)
{
    LivenessResult result;
    if (!m_livenessReady || frameBgr.empty() || faceBox.width <= 0 || faceBox.height <= 0) {
        return result;
    }

    auto inferBranch = [&frameBgr, &faceBox](cv::dnn::Net &net, float scale, cv::Vec3f &probs) -> bool {
        const cv::Rect roi = expandBox(frameBgr.cols, frameBgr.rows, faceBox, scale);
        if (roi.width <= 0 || roi.height <= 0) {
            return false;
        }
        cv::Mat crop = frameBgr(roi);
        cv::Mat resized;
        cv::resize(crop, resized, cv::Size(80, 80));

        cv::Mat blob = cv::dnn::blobFromImage(resized, 1.0, cv::Size(80, 80), cv::Scalar(), false, false, CV_32F);
        net.setInput(blob);
        cv::Mat logits = net.forward();
        if (logits.cols < 3) {
            return false;
        }

        const float a = logits.at<float>(0, 0);
        const float b = logits.at<float>(0, 1);
        const float c = logits.at<float>(0, 2);
        const float maxVal = std::max({a, b, c});
        const float ea = std::exp(a - maxVal);
        const float eb = std::exp(b - maxVal);
        const float ec = std::exp(c - maxVal);
        const float sum = ea + eb + ec;
        probs = cv::Vec3f(ea / sum, eb / sum, ec / sum);
        return true;
    };

    cv::Vec3f probsV2(0.0f, 0.0f, 0.0f);
    if (!inferBranch(m_livenessNetV2, 2.7f, probsV2)) {
        return result;
    }

    cv::Vec3f fused = probsV2;
    if (m_hasV1) {
        cv::Vec3f probsV1(0.0f, 0.0f, 0.0f);
        if (inferBranch(m_livenessNetV1, 4.0f, probsV1)) {
            fused = (probsV2 + probsV1) * 0.5f;
        }
    }

    result.paperScore = fused[0];
    result.realScore = fused[1];
    result.screenScore = fused[2];

    if (result.realScore >= result.paperScore && result.realScore >= result.screenScore) {
        result.label = LivenessClass::RealFace;
    } else if (result.paperScore >= result.screenScore) {
        result.label = LivenessClass::PaperSpoof;
    } else {
        result.label = LivenessClass::ScreenSpoof;
    }
    return result;
}

QString FaceEngine::resolveModelsDirectory(const QString &overrideDir) const
{
    QStringList candidates;
    if (!overrideDir.isEmpty()) {
        candidates << overrideDir;
    }
    const QString envDir = qEnvironmentVariable("FACESENTINEL_MODELS_DIR");
    if (!envDir.isEmpty()) {
        candidates << envDir;
    }

    const QString appDir = QCoreApplication::applicationDirPath();
    candidates << QDir(appDir).filePath(QStringLiteral("models"))
               << QDir(appDir).filePath(QStringLiteral("../models"))
               << QDir(appDir).filePath(QStringLiteral("../../models"))
               << QDir(appDir).filePath(QStringLiteral("../../../models"))
               << QDir::current().filePath(QStringLiteral("models"));

    for (const QString &candidate : candidates) {
        const QFileInfo fi(candidate);
        if (fi.exists() && fi.isDir()) {
            return fi.absoluteFilePath();
        }
    }
    return QString();
}

cv::Rect FaceEngine::expandBox(int srcW, int srcH, const cv::Rect &box, float scale)
{
    const float clampedScale = std::min({
        static_cast<float>(srcH - 1) / std::max(1, box.height),
        static_cast<float>(srcW - 1) / std::max(1, box.width),
        scale
    });

    const float newW = box.width * clampedScale;
    const float newH = box.height * clampedScale;
    const float cx = box.x + box.width * 0.5f;
    const float cy = box.y + box.height * 0.5f;

    float x1 = cx - newW * 0.5f;
    float y1 = cy - newH * 0.5f;
    float x2 = cx + newW * 0.5f;
    float y2 = cy + newH * 0.5f;

    if (x1 < 0.0f) { x2 -= x1; x1 = 0.0f; }
    if (y1 < 0.0f) { y2 -= y1; y1 = 0.0f; }
    if (x2 > srcW - 1) { x1 -= (x2 - (srcW - 1)); x2 = static_cast<float>(srcW - 1); }
    if (y2 > srcH - 1) { y1 -= (y2 - (srcH - 1)); y2 = static_cast<float>(srcH - 1); }

    x1 = std::max(0.0f, x1);
    y1 = std::max(0.0f, y1);
    return cv::Rect(
        static_cast<int>(x1),
        static_cast<int>(y1),
        static_cast<int>(x2 - x1),
        static_cast<int>(y2 - y1));
}
