#include <QtTest/QtTest>

#include "engine/FaceEngine.h"
#include "engine/InferenceGate.h"

#include <QDir>
#include <QFileInfo>

#include <opencv2/imgcodecs.hpp>

class TestFaceEngine : public QObject
{
    Q_OBJECT

private slots:
    void testFeatureSerializationRoundTrip()
    {
        cv::Mat orig(1, 128, CV_32F);
        for (int i = 0; i < 128; ++i) {
            orig.at<float>(0, i) = static_cast<float>(i - 64) * 0.01f;
        }

        const QByteArray blob = FaceEngine::featureToBytes(orig);
        QCOMPARE(blob.size(), 128 * static_cast<int>(sizeof(float)));

        const cv::Mat decoded = FaceEngine::bytesToFeature(blob);
        QCOMPARE(decoded.rows, 1);
        QCOMPARE(decoded.cols, 128);
        QCOMPARE(decoded.type(), CV_32F);
        for (int i = 0; i < 128; ++i) {
            QVERIFY(qAbs(decoded.at<float>(0, i) - orig.at<float>(0, i)) < 1e-6f);
        }

        QVERIFY(FaceEngine::featureToBytes(cv::Mat()).isEmpty());
        QVERIFY(FaceEngine::bytesToFeature(QByteArray("abc")).empty());
    }

    void testThresholdAndThreadClamping()
    {
        FaceEngine engine;
        engine.setThreadLimit(99);
        QCOMPARE(engine.threadLimit(), 6);
        engine.setThreadLimit(-2);
        QCOMPARE(engine.threadLimit(), 1);

        engine.setLivenessThreshold(0.05);
        QCOMPARE(engine.livenessThreshold(), 0.20);
        engine.setLivenessThreshold(1.50);
        QCOMPARE(engine.livenessThreshold(), 0.95);
        engine.setLivenessThreshold(0.65);
        QCOMPARE(engine.livenessThreshold(), 0.65);
    }

    void testQualityGateRejectsSmallOutOfBoundsAndBlurry()
    {
        FaceEngine engine;
        cv::Mat frame(480, 640, CV_8UC3, cv::Scalar(120, 120, 120));
        QString hint;

        QCOMPARE(engine.evaluateFaceQuality(frame, cv::Mat(), cv::Rect(0, 10, 100, 100), &hint),
                 FaceEngine::FaceQuality::OutOfBounds);
        QVERIFY(!hint.isEmpty());

        QCOMPARE(engine.evaluateFaceQuality(frame, cv::Mat(), cv::Rect(200, 200, 30, 30), &hint),
                 FaceEngine::FaceQuality::TooSmall);

        QCOMPARE(engine.evaluateFaceQuality(frame, cv::Mat(), cv::Rect(20, 20, 500, 400), &hint),
                 FaceEngine::FaceQuality::TooClose);

        QCOMPARE(engine.evaluateFaceQuality(frame, cv::Mat(), cv::Rect(220, 140, 160, 160), &hint),
                 FaceEngine::FaceQuality::Blurry);

        // Box touching top edge should still pass border check when all 5 landmarks are inside frame.
        cv::Mat textured(480, 640, CV_8UC3, cv::Scalar(100, 100, 100));
        cv::randu(textured, 40, 220);
        cv::Mat faceRow(1, 15, CV_32F, cv::Scalar(0));
        faceRow.at<float>(0, 0) = 180.0f;
        faceRow.at<float>(0, 1) = 0.0f;
        faceRow.at<float>(0, 2) = 280.0f;
        faceRow.at<float>(0, 3) = 340.0f;
        faceRow.at<float>(0, 4) = 250.0f; faceRow.at<float>(0, 5) = 130.0f;
        faceRow.at<float>(0, 6) = 390.0f; faceRow.at<float>(0, 7) = 130.0f;
        faceRow.at<float>(0, 8) = 320.0f; faceRow.at<float>(0, 9) = 200.0f;
        faceRow.at<float>(0, 10) = 270.0f; faceRow.at<float>(0, 11) = 270.0f;
        faceRow.at<float>(0, 12) = 370.0f; faceRow.at<float>(0, 13) = 270.0f;
        faceRow.at<float>(0, 14) = 0.90f;
        QCOMPARE(engine.evaluateFaceQuality(textured, faceRow, cv::Rect(180, 0, 280, 340), &hint),
                 FaceEngine::FaceQuality::Ok);
    }

    void testModelsInitializationIfPresent()
    {
        const QString modelsDir = QStringLiteral(FACESENTINEL_SOURCE_MODELS_DIR);
        if (!QFileInfo::exists(QDir(modelsDir).filePath(QStringLiteral("face_detection_yunet_2023mar.onnx")))) {
            QSKIP("ONNX weights not present in models directory");
        }

        FaceEngine engine;
        QVERIFY(engine.initialize(modelsDir, 2));
        QVERIFY(engine.isDetectorReady());
        QVERIFY(engine.isRecognizerReady());
        QVERIFY(engine.isLivenessReady());

        cv::Mat blank(320, 320, CV_8UC3, cv::Scalar(0, 0, 0));
        const auto res = engine.analyzeFrame(blank, true, 0.363);
        QVERIFY(!res.faceFound);
        QCOMPARE(res.faceCount, 0);
        QVERIFY(res.allBoxes.empty());
    }

    void testMultiFaceRejectionInAnalyzeDetected()
    {
        FaceEngine engine;
        cv::Mat frame(480, 640, CV_8UC3, cv::Scalar(120, 120, 120));

        FaceEngine::DetectedFace f1;
        f1.box = cv::Rect(80, 80, 160, 200);
        f1.faceRow = cv::Mat(1, 15, CV_32F, cv::Scalar(0));
        f1.score = 0.92f;

        FaceEngine::DetectedFace f2;
        f2.box = cv::Rect(360, 120, 110, 140);
        f2.faceRow = cv::Mat(1, 15, CV_32F, cv::Scalar(0));
        f2.score = 0.85f;

        const auto res = engine.analyzeDetected(frame, {f1, f2}, true, 0.363);
        QVERIFY(res.faceFound);
        QCOMPARE(res.faceCount, 2);
        QCOMPARE(static_cast<int>(res.allBoxes.size()), 2);
        QCOMPARE(res.box, f1.box);
        QCOMPARE(res.matchedPersonId, 0);
        QVERIFY(res.matchedPersonUuid.isEmpty());
        QVERIFY(res.qualityHint.contains(QStringLiteral("2")));
    }

    void testInferenceGateStandbyAndCooldown()
    {
        InferenceGate gate;
        cv::Mat staticScene(480, 640, CV_8UC3, cv::Scalar(90, 90, 90));
        qint64 t = 1000;

        QCOMPARE(gate.mode(), InferenceGate::Mode::Active);
        QCOMPARE(gate.evaluateTick(staticScene, t), InferenceGate::TickAction::FullAnalyze);

        for (int i = 0; i < InferenceGate::kStandbyNoFaceStreak; ++i) {
            gate.onFullAnalysisDone(staticScene, false, t + i * 100);
        }
        QCOMPARE(gate.mode(), InferenceGate::Mode::Standby);

        t += 400;
        QCOMPARE(gate.evaluateTick(staticScene, t), InferenceGate::TickAction::SkipStandby);
        QCOMPARE(gate.evaluateTick(staticScene, t + 1600), InferenceGate::TickAction::FullAnalyze);

        gate.onFullAnalysisDone(staticScene, false, t + 1600);
        QCOMPARE(gate.mode(), InferenceGate::Mode::Standby);

        cv::Mat motionScene = staticScene.clone();
        cv::rectangle(motionScene, cv::Rect(180, 100, 240, 260), cv::Scalar(240, 240, 240), cv::FILLED);
        QCOMPARE(gate.evaluateTick(motionScene, t + 1700), InferenceGate::TickAction::FullAnalyze);
        QCOMPARE(gate.mode(), InferenceGate::Mode::Active);

        gate.armCooldownHold(0.5, 0.5, 0.25, 0.35, 4000, 5000);
        QCOMPARE(gate.mode(), InferenceGate::Mode::CooldownHold);
        QCOMPARE(gate.evaluateTick(motionScene, 5500), InferenceGate::TickAction::DetectOnly);

        FaceEngine::DetectedFace sameFace;
        sameFace.box = cv::Rect(245, 160, 150, 160);
        QCOMPARE(gate.evaluateDetectOnlyResult({sameFace}, 640, 480),
                 InferenceGate::HoldEvaluation::ContinueHold);

        FaceEngine::DetectedFace secondFace;
        secondFace.box = cv::Rect(40, 120, 100, 120);
        QCOMPARE(gate.evaluateDetectOnlyResult({sameFace, secondFace}, 640, 480),
                 InferenceGate::HoldEvaluation::DisarmMultiFace);
        QCOMPARE(gate.mode(), InferenceGate::Mode::Active);

        gate.armCooldownHold(0.5, 0.5, 0.25, 0.35, 4000, 6000);
        FaceEngine::DetectedFace shiftedFace;
        shiftedFace.box = cv::Rect(20, 20, 120, 140);
        QCOMPARE(gate.evaluateDetectOnlyResult({shiftedFace}, 640, 480),
                 InferenceGate::HoldEvaluation::DisarmMoved);

        gate.armCooldownHold(0.5, 0.5, 0.25, 0.35, 4000, 7000);
        QCOMPARE(gate.evaluateDetectOnlyResult({}, 640, 480),
                 InferenceGate::HoldEvaluation::ContinueHold);
        QCOMPARE(gate.evaluateDetectOnlyResult({}, 640, 480),
                 InferenceGate::HoldEvaluation::DisarmNoFace);

        gate.armCooldownHold(0.5, 0.5, 0.25, 0.35, 4000, 8000);
        QCOMPARE(gate.evaluateTick(motionScene, 12500), InferenceGate::TickAction::FullAnalyze);
        QCOMPARE(gate.mode(), InferenceGate::Mode::Active);
    }

    void testInferenceGateSmartScreenOff()
    {
        InferenceGate gate;
        gate.setScreenOffDelayMs(5000);
        cv::Mat staticScene(480, 640, CV_8UC3, cv::Scalar(90, 90, 90));
        qint64 t = 1000;

        for (int i = 0; i < InferenceGate::kStandbyNoFaceStreak; ++i) {
            gate.onFullAnalysisDone(staticScene, false, t + i * 100);
        }
        QCOMPARE(gate.mode(), InferenceGate::Mode::Standby);
        QCOMPARE(gate.evaluateTick(staticScene, t + 6000), InferenceGate::TickAction::SkipSleep);
        QCOMPARE(gate.mode(), InferenceGate::Mode::SleepScreen);
        QCOMPARE(gate.evaluateTick(staticScene, t + 8000), InferenceGate::TickAction::SkipSleep);

        cv::Mat motionScene = staticScene.clone();
        cv::rectangle(motionScene, cv::Rect(160, 100, 260, 260), cv::Scalar(240, 240, 240), cv::FILLED);
        QCOMPARE(gate.evaluateTick(motionScene, t + 8200), InferenceGate::TickAction::SkipSleep);
        QCOMPARE(gate.evaluateTick(motionScene, t + 8400), InferenceGate::TickAction::FullAnalyze);
        QCOMPARE(gate.mode(), InferenceGate::Mode::Active);
    }
};

QTEST_MAIN(TestFaceEngine)
#include "test_face_engine.moc"
