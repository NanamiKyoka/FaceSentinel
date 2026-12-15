#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>

#include <atomic>
#include <mutex>
#include <vector>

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
        Uncertain = 3,
        Unknown = -1
    };
    Q_ENUM(LivenessClass)

    enum class FaceQuality {
        Ok = 0,
        TooSmall,
        TooClose,
        OutOfBounds,
        PoseSkewed,
        Blurry
    };
    Q_ENUM(FaceQuality)

    struct LivenessResult {
        LivenessClass label = LivenessClass::Unknown;
        float realScore = 0.0f;
        float paperScore = 0.0f;
        float screenScore = 0.0f;
        bool isReal() const { return label == LivenessClass::RealFace; }
        bool isSpoof() const
        {
            return label == LivenessClass::PaperSpoof || label == LivenessClass::ScreenSpoof;
        }
        float bestConfidence() const;
        QString statusCode() const;
    };

    struct StoredFace {
        int personId = 0;
        QString personUuid;
        QString name;
        QString employeeCode;
        QString department;
        QString personType;
        qint64 validFrom = 0;
        qint64 validTo = 0;
        QString scheduleJson;
        cv::Mat feature;
    };

    struct DetectedFace {
        cv::Rect box;
        cv::Mat faceRow;
        float score = 0.0f;
    };

    struct AnalysisResult {
        bool faceFound = false;
        int faceCount = 0;
        std::vector<cv::Rect> allBoxes;
        cv::Rect box;
        float detScore = 0.0f;
        cv::Mat faceRow;
        FaceQuality quality = FaceQuality::Ok;
        QString qualityHint;
        LivenessResult liveness;
        cv::Mat feature;
        int matchedPersonId = 0;
        QString matchedPersonUuid;
        QString matchedName;
        QString matchedPersonType;
        qint64 matchedValidFrom = 0;
        qint64 matchedValidTo = 0;
        QString matchedScheduleJson;
        float similarity = 0.0f;
        double elapsedMs = 0.0;
    };

    explicit FaceEngine(QObject *parent = nullptr);

    bool initialize(const QString &modelsDirOverride = QString(), int maxCpuThreads = 2);

    void setThreadLimit(int threads);
    int threadLimit() const;
    void setLivenessThreshold(double threshold);
    double livenessThreshold() const;

    bool isDetectorReady() const;
    bool isRecognizerReady() const;
    bool isLivenessReady() const;
    QString modelsDirectory() const;
    QString statusSummary() const;

    void setDatabaseEmbeddings(std::vector<StoredFace> faces);
    int loadedEmbeddingCount() const;

    bool detectAllFaces(const cv::Mat &frameBgr, std::vector<DetectedFace> &facesOut, int maxWidth = 480);
    bool detectLargestFace(const cv::Mat &frameBgr, cv::Mat &faceRowOut, cv::Rect &boxOut, float &scoreOut);
    FaceQuality evaluateFaceQuality(const cv::Mat &frameBgr,
                                    const cv::Mat &faceRow,
                                    const cv::Rect &box,
                                    QString *hintOut = nullptr) const;
    LivenessResult checkLiveness(const cv::Mat &frameBgr, const cv::Rect &faceBox);
    bool extractFeature(const cv::Mat &frameBgr, const cv::Mat &faceRow, cv::Mat &featureOut);
    AnalysisResult analyzeDetected(const cv::Mat &frameBgr,
                                   const std::vector<DetectedFace> &detected,
                                   bool runRecognition = true,
                                   double matchThreshold = 0.363,
                                   const cv::Mat &livenessFrameBgr = cv::Mat(),
                                   bool runLiveness = true);
    AnalysisResult analyzeFrame(const cv::Mat &frameBgr,
                                bool runRecognition = true,
                                double matchThreshold = 0.363,
                                const cv::Mat &livenessFrameBgr = cv::Mat(),
                                bool runLiveness = true,
                                int detectMaxWidth = 480);

    static QByteArray featureToBytes(const cv::Mat &feature);
    static cv::Mat bytesToFeature(const QByteArray &blob);

private:
    QString resolveModelsDirectory(const QString &overrideDir) const;
    static cv::Rect expandBox(int srcW, int srcH, const cv::Rect &box, float scale);

    QString m_modelsDir;
    int m_threadLimit = 2;
    std::atomic<double> m_livenessThreshold{0.52};
    bool m_detectorReady = false;
    bool m_recognizerReady = false;
    bool m_livenessReady = false;

    mutable std::mutex m_inferMutex;
    mutable std::mutex m_dbMutex;

    cv::Ptr<cv::FaceDetectorYN> m_detector;
    cv::Ptr<cv::FaceRecognizerSF> m_recognizer;
    cv::dnn::Net m_livenessNetV2;
    cv::dnn::Net m_livenessNetV1;
    bool m_hasV1 = false;

    std::vector<StoredFace> m_storedFaces;
};
