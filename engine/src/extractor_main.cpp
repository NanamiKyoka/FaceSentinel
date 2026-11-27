#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#endif

#include "httplib.h"

#include "engine/FaceEngine.h"

#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>

#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <csignal>
#include <memory>
#include <string>
#include <vector>

namespace {

std::unique_ptr<httplib::Server> g_server;

void handleSignal(int)
{
    if (g_server) {
        g_server->stop();
    }
    QCoreApplication::quit();
}

QByteArray jsonBytes(const QJsonObject &obj)
{
    return QJsonDocument(obj).toJson(QJsonDocument::Compact);
}

int envInt(const char *name, int fallback)
{
    bool ok = false;
    const int val = qEnvironmentVariableIntValue(name, &ok);
    return (ok && val > 0 && val <= 65535) ? val : fallback;
}

bool detectAndValidateStaticPhoto(FaceEngine &engine,
                                  const cv::Mat &src,
                                  cv::Mat &usedImg,
                                  cv::Mat &faceRow,
                                  cv::Rect &box,
                                  float &detScore,
                                  QString &qualityHint)
{
    usedImg = src;
    if (engine.detectLargestFace(usedImg, faceRow, box, detScore)) {
        const auto q = engine.evaluateFaceQuality(usedImg, faceRow, box, &qualityHint);
        if (q == FaceEngine::FaceQuality::Ok) {
            return true;
        }
        if (q != FaceEngine::FaceQuality::OutOfBounds && q != FaceEngine::FaceQuality::TooClose) {
            return false;
        }
    }

    const int padX = std::max(32, src.cols / 4);
    const int padY = std::max(32, src.rows / 4);
    cv::Mat padded;
    cv::copyMakeBorder(src, padded, padY, padY, padX, padX, cv::BORDER_REPLICATE);

    if (!engine.detectLargestFace(padded, faceRow, box, detScore)) {
        qualityHint = QStringLiteral("未检测到有效人脸");
        return false;
    }

    const auto q = engine.evaluateFaceQuality(padded, faceRow, box, &qualityHint);
    if (q != FaceEngine::FaceQuality::Ok) {
        return false;
    }

    usedImg = padded;
    return true;
}

} // namespace

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("FaceSentinel"));
    app.setApplicationName(QStringLiteral("FaceSentinel Extractor"));

    const QString modelsOverride = qEnvironmentVariable("FACESENTINEL_MODELS_DIR");
    const int threads = envInt("FACESENTINEL_EXTRACTOR_THREADS", 4);
    const QString host = qEnvironmentVariable("FACESENTINEL_EXTRACTOR_HOST", QStringLiteral("127.0.0.1"));
    const int port = envInt("FACESENTINEL_EXTRACTOR_PORT", 9001);

    FaceEngine engine;
    if (!engine.initialize(modelsOverride, threads)) {
        qCritical() << "Failed to initialize FaceEngine models";
        return 1;
    }
    if (!engine.isDetectorReady() || !engine.isRecognizerReady()) {
        qCritical() << "YuNet or SFace model missing in" << engine.modelsDirectory();
        return 1;
    }

    g_server = std::make_unique<httplib::Server>();

    g_server->Get("/health", [&engine](const httplib::Request &, httplib::Response &res) {
        QJsonObject obj;
        obj[QStringLiteral("status")] = QStringLiteral("ok");
        obj[QStringLiteral("detector_ready")] = engine.isDetectorReady();
        obj[QStringLiteral("recognizer_ready")] = engine.isRecognizerReady();
        obj[QStringLiteral("liveness_ready")] = engine.isLivenessReady();
        obj[QStringLiteral("models_dir")] = engine.modelsDirectory();
        obj[QStringLiteral("model_version")] = QStringLiteral("sface_2021dec");
        const QByteArray body = jsonBytes(obj);
        res.set_content(body.constData(), body.size(), "application/json; charset=utf-8");
    });

    g_server->Post("/internal/extract_feature", [&engine](const httplib::Request &req, httplib::Response &res) {
        std::vector<uchar> rawBytes;
        if (req.has_file("photo")) {
            const auto photo = req.get_file_value("photo");
            rawBytes.assign(photo.content.begin(), photo.content.end());
        } else if (!req.body.empty()) {
            rawBytes.assign(req.body.begin(), req.body.end());
        } else {
            QJsonObject err;
            err[QStringLiteral("ok")] = false;
            err[QStringLiteral("error_code")] = QStringLiteral("MISSING_PHOTO");
            err[QStringLiteral("detail")] = QStringLiteral("Missing photo payload");
            const QByteArray body = jsonBytes(err);
            res.status = 400;
            res.set_content(body.constData(), body.size(), "application/json; charset=utf-8");
            return;
        }

        cv::Mat img = cv::imdecode(rawBytes, cv::IMREAD_COLOR);
        if (img.empty()) {
            QJsonObject err;
            err[QStringLiteral("ok")] = false;
            err[QStringLiteral("error_code")] = QStringLiteral("INVALID_IMAGE");
            err[QStringLiteral("detail")] = QStringLiteral("Failed to decode image");
            const QByteArray body = jsonBytes(err);
            res.status = 400;
            res.set_content(body.constData(), body.size(), "application/json; charset=utf-8");
            return;
        }

        cv::Mat usedImg;
        cv::Mat faceRow;
        cv::Rect box;
        float detScore = 0.0f;
        QString qualityHint;
        if (!detectAndValidateStaticPhoto(engine, img, usedImg, faceRow, box, detScore, qualityHint)) {
            QJsonObject err;
            err[QStringLiteral("ok")] = false;
            err[QStringLiteral("error_code")] = QStringLiteral("QUALITY_FAILED");
            err[QStringLiteral("detail")] = qualityHint.isEmpty() ? QStringLiteral("人脸质量不符合录入要求") : qualityHint;
            const QByteArray body = jsonBytes(err);
            res.status = 400;
            res.set_content(body.constData(), body.size(), "application/json; charset=utf-8");
            return;
        }

        cv::Mat feature;
        if (!engine.extractFeature(usedImg, faceRow, feature)) {
            QJsonObject err;
            err[QStringLiteral("ok")] = false;
            err[QStringLiteral("error_code")] = QStringLiteral("EXTRACT_FAILED");
            err[QStringLiteral("detail")] = QStringLiteral("SFace extraction failed");
            const QByteArray body = jsonBytes(err);
            res.status = 500;
            res.set_content(body.constData(), body.size(), "application/json; charset=utf-8");
            return;
        }

        const QByteArray blob = FaceEngine::featureToBytes(feature);
        QJsonObject boxObj;
        boxObj[QStringLiteral("x")] = box.x;
        boxObj[QStringLiteral("y")] = box.y;
        boxObj[QStringLiteral("w")] = box.width;
        boxObj[QStringLiteral("h")] = box.height;

        QJsonObject okObj;
        okObj[QStringLiteral("ok")] = true;
        okObj[QStringLiteral("model_version")] = QStringLiteral("sface_2021dec");
        okObj[QStringLiteral("dim")] = feature.cols;
        okObj[QStringLiteral("vector_b64")] = QString::fromLatin1(blob.toBase64());
        okObj[QStringLiteral("det_score")] = static_cast<double>(detScore);
        okObj[QStringLiteral("quality_score")] = static_cast<double>(std::clamp(detScore, 0.0f, 1.0f));
        okObj[QStringLiteral("face_box")] = boxObj;

        const QByteArray body = jsonBytes(okObj);
        res.status = 200;
        res.set_content(body.constData(), body.size(), "application/json; charset=utf-8");
    });

    std::signal(SIGINT, handleSignal);
    std::signal(SIGTERM, handleSignal);

    qInfo() << "facesentinel_extractor listening on" << host << ":" << port << "models=" << engine.modelsDirectory();
    if (!g_server->listen(host.toStdString(), port)) {
        qCritical() << "Failed to bind" << host << ":" << port;
        return 1;
    }

    return 0;
}
