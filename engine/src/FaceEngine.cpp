#include "engine/FaceEngine.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>

#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>

float FaceEngine::LivenessResult::bestConfidence() const
{
    switch (label) {
    case LivenessClass::RealFace:
    case LivenessClass::Uncertain:
        return realScore;
    case LivenessClass::PaperSpoof:
        return paperScore;
    case LivenessClass::ScreenSpoof:
        return screenScore;
    case LivenessClass::Unknown:
    default:
        return 0.0f;
    }
}

QString FaceEngine::LivenessResult::statusCode() const
{
    switch (label) {
    case LivenessClass::RealFace:
        return QStringLiteral("REAL");
    case LivenessClass::PaperSpoof:
        return QStringLiteral("PAPER_SPOOF");
    case LivenessClass::ScreenSpoof:
        return QStringLiteral("SCREEN_SPOOF");
    case LivenessClass::Uncertain:
        return QStringLiteral("UNCERTAIN");
    case LivenessClass::Unknown:
    default:
        return QStringLiteral("UNKNOWN");
    }
}

FaceEngine::FaceEngine(QObject *parent)
    : QObject(parent)
{
}

bool FaceEngine::initialize(const QString &modelsDirOverride, int maxCpuThreads)
{
    std::lock_guard<std::mutex> lock(m_inferMutex);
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
                0.52f,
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

void FaceEngine::setLivenessThreshold(double threshold)
{
    m_livenessThreshold.store(std::clamp(threshold, 0.20, 0.95));
}

double FaceEngine::livenessThreshold() const
{
    return m_livenessThreshold.load();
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

void FaceEngine::setDatabaseEmbeddings(std::vector<StoredFace> faces)
{
    std::lock_guard<std::mutex> lock(m_dbMutex);
    m_storedFaces = std::move(faces);
}

int FaceEngine::loadedEmbeddingCount() const
{
    std::lock_guard<std::mutex> lock(m_dbMutex);
    return static_cast<int>(m_storedFaces.size());
}

bool FaceEngine::detectAllFaces(const cv::Mat &frameBgr, std::vector<DetectedFace> &facesOut, int maxWidth)
{
    facesOut.clear();
    if (!m_detectorReady || frameBgr.empty()) {
        return false;
    }

    std::lock_guard<std::mutex> lock(m_inferMutex);
    if (!m_detectorReady || m_detector.empty()) {
        return false;
    }

    const int detectMaxWidth = std::clamp(maxWidth, 160, 1280);
    float scale = 1.0f;
    cv::Mat detectImg = frameBgr;
    if (frameBgr.cols > detectMaxWidth) {
        scale = static_cast<float>(detectMaxWidth) / static_cast<float>(frameBgr.cols);
        const int scaledH = std::max(1, static_cast<int>(std::lround(frameBgr.rows * scale)));
        cv::resize(frameBgr, detectImg, cv::Size(detectMaxWidth, scaledH), 0, 0, cv::INTER_LINEAR);
    }

    cv::Mat faces;
    m_detector->setInputSize(detectImg.size());
    m_detector->detect(detectImg, faces);
    if (faces.empty() || faces.rows <= 0) {
        return false;
    }

    facesOut.reserve(static_cast<size_t>(faces.rows));
    const float invScale = (scale != 1.0f) ? (1.0f / scale) : 1.0f;
    for (int r = 0; r < faces.rows; ++r) {
        cv::Mat row = faces.row(r).clone();
        if (scale != 1.0f) {
            for (int c = 0; c < 14; ++c) {
                row.at<float>(0, c) *= invScale;
            }
        }

        const int x = std::clamp(static_cast<int>(std::lround(row.at<float>(0, 0))), 0, frameBgr.cols - 1);
        const int y = std::clamp(static_cast<int>(std::lround(row.at<float>(0, 1))), 0, frameBgr.rows - 1);
        const int w = std::clamp(static_cast<int>(std::lround(row.at<float>(0, 2))), 1, frameBgr.cols - x);
        const int h = std::clamp(static_cast<int>(std::lround(row.at<float>(0, 3))), 1, frameBgr.rows - y);
        if (w < 20 || h < 20) {
            continue;
        }

        DetectedFace item;
        item.box = cv::Rect(x, y, w, h);
        item.faceRow = std::move(row);
        item.score = item.faceRow.at<float>(0, 14);
        facesOut.push_back(std::move(item));
    }

    std::sort(facesOut.begin(), facesOut.end(), [](const DetectedFace &a, const DetectedFace &b) {
        return a.box.area() > b.box.area();
    });
    return !facesOut.empty();
}

bool FaceEngine::detectLargestFace(const cv::Mat &frameBgr, cv::Mat &faceRowOut, cv::Rect &boxOut, float &scoreOut)
{
    std::vector<DetectedFace> faces;
    if (!detectAllFaces(frameBgr, faces)) {
        return false;
    }
    faceRowOut = faces[0].faceRow;
    boxOut = faces[0].box;
    scoreOut = faces[0].score;
    return true;
}

FaceEngine::FaceQuality FaceEngine::evaluateFaceQuality(const cv::Mat &frameBgr,
                                                        const cv::Mat &faceRow,
                                                        const cv::Rect &box,
                                                        QString *hintOut) const
{
    auto setHint = [hintOut](const QString &text) {
        if (hintOut) {
            *hintOut = text;
        }
    };

    if (frameBgr.empty() || box.width <= 0 || box.height <= 0) {
        setHint(QStringLiteral("未检测到有效人脸"));
        return FaceQuality::TooSmall;
    }

    constexpr int kBorderMargin = 2;
    const bool boxTouchesBorder = box.x < kBorderMargin || box.y < kBorderMargin
        || (box.x + box.width) > (frameBgr.cols - kBorderMargin)
        || (box.y + box.height) > (frameBgr.rows - kBorderMargin);

    bool landmarksInside = false;
    if (!faceRow.empty() && faceRow.cols >= 14) {
        constexpr float kLandmarkMargin = 4.0f;
        landmarksInside = true;
        for (int idx = 4; idx <= 12; idx += 2) {
            const float lx = faceRow.at<float>(0, idx);
            const float ly = faceRow.at<float>(0, idx + 1);
            if (lx < kLandmarkMargin || ly < kLandmarkMargin
                || lx > static_cast<float>(frameBgr.cols) - kLandmarkMargin
                || ly > static_cast<float>(frameBgr.rows) - kLandmarkMargin) {
                landmarksInside = false;
                break;
            }
        }
    }

    if (boxTouchesBorder && !landmarksInside) {
        setHint(QStringLiteral("请将完整人脸置于取景框内"));
        return FaceQuality::OutOfBounds;
    }

    const float hRatio = static_cast<float>(box.height) / static_cast<float>(std::max(1, frameBgr.rows));
    const float wRatio = static_cast<float>(box.width) / static_cast<float>(std::max(1, frameBgr.cols));
    if (box.height < 56 || hRatio < 0.08f) {
        setHint(QStringLiteral("请适当靠近镜头"));
        return FaceQuality::TooSmall;
    }
    if (hRatio > 0.80f || wRatio > 0.75f) {
        setHint(QStringLiteral("请适当退后一点"));
        return FaceQuality::TooClose;
    }

    if (!faceRow.empty() && faceRow.cols >= 14) {
        const float ex1 = faceRow.at<float>(0, 4);
        const float ey1 = faceRow.at<float>(0, 5);
        const float ex2 = faceRow.at<float>(0, 6);
        const float ey2 = faceRow.at<float>(0, 7);
        const float nx = faceRow.at<float>(0, 8);

        const double eyeDx = static_cast<double>(ex2 - ex1);
        const double eyeDy = static_cast<double>(ey2 - ey1);
        if (std::hypot(eyeDx, eyeDy) > 5.0) {
            const double rollDeg = std::abs(std::atan2(eyeDy, eyeDx)) * (180.0 / 3.14159265358979323846);
            if (rollDeg > 25.0) {
                setHint(QStringLiteral("请保持头部端正"));
                return FaceQuality::PoseSkewed;
            }
        }

        const double noseRelX = (static_cast<double>(nx) - box.x) / static_cast<double>(std::max(1, box.width));
        if (noseRelX < 0.26 || noseRelX > 0.74) {
            setHint(QStringLiteral("请正对摄像头"));
            return FaceQuality::PoseSkewed;
        }
    }

    cv::Mat grayCrop;
    cv::Mat smallGray;
    cv::Mat lap;
    cv::resize(frameBgr(box), smallGray, cv::Size(64, 64), 0, 0, cv::INTER_AREA);
    cv::cvtColor(smallGray, grayCrop, cv::COLOR_BGR2GRAY);
    cv::Laplacian(grayCrop, lap, CV_32F);
    cv::Scalar mean;
    cv::Scalar stddev;
    cv::meanStdDev(lap, mean, stddev);
    if ((stddev[0] * stddev[0]) < 20.0) {
        setHint(QStringLiteral("画面较模糊，请保持静止"));
        return FaceQuality::Blurry;
    }

    setHint(QString());
    return FaceQuality::Ok;
}

FaceEngine::LivenessResult FaceEngine::checkLiveness(const cv::Mat &frameBgr, const cv::Rect &faceBox)
{
    LivenessResult result;
    if (!m_livenessReady || frameBgr.empty() || faceBox.width <= 0 || faceBox.height <= 0) {
        return result;
    }

    std::lock_guard<std::mutex> lock(m_inferMutex);
    auto inferBranch = [&frameBgr, &faceBox](cv::dnn::Net &net, float scale, cv::Vec3f &probs) -> bool {
        const cv::Rect roi = expandBox(frameBgr.cols, frameBgr.rows, faceBox, scale);
        if (roi.width <= 0 || roi.height <= 0) {
            return false;
        }
        cv::Mat crop = frameBgr(roi);
        cv::Mat denoised;
        cv::GaussianBlur(crop, denoised, cv::Size(3, 3), 0.8);
        cv::Mat resized;
        cv::resize(denoised, resized, cv::Size(80, 80));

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
        const float actualScaleV1 = std::min({
            static_cast<float>(frameBgr.rows - 1) / static_cast<float>(std::max(1, faceBox.height)),
            static_cast<float>(frameBgr.cols - 1) / static_cast<float>(std::max(1, faceBox.width)),
            4.0f
        });
        const float w1 = std::clamp((actualScaleV1 - 2.4f) / 1.0f, 0.0f, 0.5f);
        if (w1 > 0.0f) {
            cv::Vec3f probsV1(0.0f, 0.0f, 0.0f);
            if (inferBranch(m_livenessNetV1, 4.0f, probsV1)) {
                fused = probsV2 * (1.0f - w1) + probsV1 * w1;
            }
        }
    }

    result.paperScore = fused[0];
    result.realScore = fused[1];
    result.screenScore = fused[2];

    const float realThreshold = static_cast<float>(m_livenessThreshold.load());
    constexpr float kSpoofThreshold = 0.62f;
    const float maxSpoof = std::max(result.paperScore, result.screenScore);

    if (result.realScore >= realThreshold && result.realScore > maxSpoof) {
        result.label = LivenessClass::RealFace;
    } else if (maxSpoof >= kSpoofThreshold && result.realScore < std::min(0.45f, realThreshold * 0.75f)) {
        result.label = (result.paperScore >= result.screenScore)
            ? LivenessClass::PaperSpoof
            : LivenessClass::ScreenSpoof;
    } else {
        result.label = LivenessClass::Uncertain;
    }
    return result;
}

bool FaceEngine::extractFeature(const cv::Mat &frameBgr, const cv::Mat &faceRow, cv::Mat &featureOut)
{
    if (!m_recognizerReady || frameBgr.empty() || faceRow.empty()) {
        return false;
    }

    std::lock_guard<std::mutex> lock(m_inferMutex);
    if (!m_recognizerReady || m_recognizer.empty()) {
        return false;
    }

    cv::Mat aligned;
    m_recognizer->alignCrop(frameBgr, faceRow, aligned);
    if (aligned.empty()) {
        return false;
    }

    cv::Mat feature;
    m_recognizer->feature(aligned, feature);
    if (feature.empty()) {
        return false;
    }

    featureOut = feature.clone();
    return true;
}

FaceEngine::AnalysisResult FaceEngine::analyzeDetected(const cv::Mat &frameBgr,
                                                        const std::vector<DetectedFace> &detected,
                                                        bool runRecognition,
                                                        double matchThreshold,
                                                        const cv::Mat &livenessFrameBgr,
                                                        bool runLiveness)
{
    QElapsedTimer timer;
    timer.start();

    AnalysisResult res;
    if (detected.empty()) {
        res.elapsedMs = static_cast<double>(timer.nsecsElapsed()) / 1e6;
        return res;
    }

    res.faceFound = true;
    res.faceCount = static_cast<int>(detected.size());
    res.allBoxes.reserve(detected.size());
    for (const DetectedFace &df : detected) {
        res.allBoxes.push_back(df.box);
    }
    res.box = detected[0].box;
    res.faceRow = detected[0].faceRow;
    res.detScore = detected[0].score;

    if (res.faceCount > 1) {
        res.qualityHint = QStringLiteral("检测到 %1 人同框，请单人通行").arg(res.faceCount);
        res.elapsedMs = static_cast<double>(timer.nsecsElapsed()) / 1e6;
        return res;
    }

    res.quality = evaluateFaceQuality(frameBgr, res.faceRow, res.box, &res.qualityHint);
    if (res.quality != FaceQuality::Ok) {
        res.elapsedMs = static_cast<double>(timer.nsecsElapsed()) / 1e6;
        return res;
    }

    if (runLiveness) {
        const cv::Mat &livenessSource = (!livenessFrameBgr.empty() && livenessFrameBgr.size() == frameBgr.size())
            ? livenessFrameBgr
            : frameBgr;
        res.liveness = checkLiveness(livenessSource, res.box);
    }

    if (runRecognition && (!runLiveness || res.liveness.isReal() || !m_livenessReady)) {
        if (extractFeature(frameBgr, res.faceRow, res.feature)) {
            std::vector<StoredFace> candidates;
            {
                std::lock_guard<std::mutex> dbLock(m_dbMutex);
                candidates = m_storedFaces;
            }

            if (m_recognizerReady && !candidates.empty()) {
                std::lock_guard<std::mutex> inferLock(m_inferMutex);
                double bestScore = -1.0;
                int bestIdx = -1;
                for (size_t i = 0; i < candidates.size(); ++i) {
                    if (candidates[i].feature.empty()) {
                        continue;
                    }
                    const double score = m_recognizer->match(
                        res.feature,
                        candidates[i].feature,
                        cv::FaceRecognizerSF::FR_COSINE);
                    if (score > bestScore) {
                        bestScore = score;
                        bestIdx = static_cast<int>(i);
                    }
                }
                if (bestIdx >= 0 && bestScore >= matchThreshold) {
                    res.matchedPersonId = candidates[bestIdx].personId;
                    res.matchedPersonUuid = candidates[bestIdx].personUuid;
                    res.matchedName = candidates[bestIdx].name;
                    res.matchedPersonType = candidates[bestIdx].personType;
                    res.matchedValidFrom = candidates[bestIdx].validFrom;
                    res.matchedValidTo = candidates[bestIdx].validTo;
                    res.matchedScheduleJson = candidates[bestIdx].scheduleJson;
                    res.similarity = static_cast<float>(bestScore);
                } else if (bestIdx >= 0 && bestScore > 0.0) {
                    res.similarity = static_cast<float>(bestScore);
                }
            }
        }
    }

    res.elapsedMs = static_cast<double>(timer.nsecsElapsed()) / 1e6;
    return res;
}

FaceEngine::AnalysisResult FaceEngine::analyzeFrame(const cv::Mat &frameBgr,
                                                    bool runRecognition,
                                                    double matchThreshold,
                                                    const cv::Mat &livenessFrameBgr,
                                                    bool runLiveness,
                                                    int detectMaxWidth)
{
    QElapsedTimer timer;
    timer.start();

    std::vector<DetectedFace> detected;
    if (!detectAllFaces(frameBgr, detected, detectMaxWidth)) {
        AnalysisResult res;
        res.elapsedMs = static_cast<double>(timer.nsecsElapsed()) / 1e6;
        return res;
    }

    AnalysisResult res = analyzeDetected(frameBgr, detected, runRecognition, matchThreshold, livenessFrameBgr, runLiveness);
    res.elapsedMs = static_cast<double>(timer.nsecsElapsed()) / 1e6;
    return res;
}

QByteArray FaceEngine::featureToBytes(const cv::Mat &feature)
{
    if (feature.empty()) {
        return {};
    }
    cv::Mat flat = feature.isContinuous() ? feature : feature.clone();
    return QByteArray(reinterpret_cast<const char *>(flat.data), static_cast<qsizetype>(flat.total() * flat.elemSize()));
}

cv::Mat FaceEngine::bytesToFeature(const QByteArray &blob)
{
    if (blob.isEmpty() || (blob.size() % static_cast<int>(sizeof(float))) != 0) {
        return {};
    }
    const int cols = static_cast<int>(blob.size() / sizeof(float));
    cv::Mat mat(1, cols, CV_32F);
    std::memcpy(mat.data, blob.constData(), static_cast<size_t>(blob.size()));
    return mat;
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
