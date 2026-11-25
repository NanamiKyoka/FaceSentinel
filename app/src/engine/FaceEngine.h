#pragma once

#include <QObject>
#include <QString>

#include <opencv2/core.hpp>
#include <opencv2/dnn.hpp>
#include <opencv2/objdetect.hpp>

class FaceEngine : public QObject
{
    Q_OBJECT

public:
    enum class LivenessClass {
        PaperSpoof = 0,
        RealFace = 1,
        ScreenSpoof = 2,
        Unknown = -1
    };
    Q_ENUM(LivenessClass)

    struct LivenessResult {
        LivenessClass label = LivenessClass::Unknown;
        float realScore = 0.0f;
        float paperScore = 0.0f;
        float screenScore = 0.0f;
        bool isReal() const { return label == LivenessClass::RealFace; }
    };

    explicit FaceEngine(QObject *parent = nullptr);

    bool initialize(const QString &modelsDirOverride = QString(), int maxCpuThreads = 2);

    void setThreadLimit(int threads);
    int threadLimit() const;

    bool isDetectorReady() const;
    bool isRecognizerReady() const;
    bool isLivenessReady() const;
    QString modelsDirectory() const;
    QString statusSummary() const;

    LivenessResult checkLiveness(const cv::Mat &frameBgr, const cv::Rect &faceBox);

private:
    QString resolveModelsDirectory(const QString &overrideDir) const;
    static cv::Rect expandBox(int srcW, int srcH, const cv::Rect &box, float scale);

    QString m_modelsDir;
    int m_threadLimit = 2;
    bool m_detectorReady = false;
    bool m_recognizerReady = false;
    bool m_livenessReady = false;

    cv::Ptr<cv::FaceDetectorYN> m_detector;
    cv::Ptr<cv::FaceRecognizerSF> m_recognizer;
    cv::dnn::Net m_livenessNetV2;
    cv::dnn::Net m_livenessNetV1;
    bool m_hasV1 = false;
};
