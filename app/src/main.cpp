#include <QDebug>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QTextStream>

namespace {

void applyCliOverrides(const QStringList &args)
{
    auto setIfArg = [](const QString &arg, const QString &nextArg, const QString &flag, const char *envName, bool &consumedNext) {
        consumedNext = false;
        const QString prefix = flag + QStringLiteral("=");
        if (arg.startsWith(prefix)) {
            qputenv(envName, arg.mid(prefix.size()).trimmed().toUtf8());
            return true;
        }
        if (arg == flag && !nextArg.isEmpty()) {
            qputenv(envName, nextArg.trimmed().toUtf8());
            consumedNext = true;
            return true;
        }
        return false;
    };

    for (int i = 1; i < args.size(); ++i) {
        const QString &arg = args[i];
        const QString nextArg = (i + 1 < args.size()) ? args[i + 1] : QString();
        bool consumedNext = false;

        if (arg == QStringLiteral("--help") || arg == QStringLiteral("-h")) {
            QTextStream out(stdout);
            out << "FaceSentinel Edge Terminal\n"
                << "Options:\n"
                << "  --instance=<id>          Instance identifier for multi-instance isolation\n"
                << "  --data-dir=<path>        Override local data directory\n"
                << "  --models-dir=<path>      Override ONNX models directory\n"
                << "  --hub-url=<url>          Hub HTTP base URL (e.g. http://192.168.1.10:8080)\n"
                << "  --mqtt-broker=<uri>      MQTT broker URI (e.g. tcp://192.168.1.10:1883)\n"
                << "  --mqtt-user=<user>       MQTT username\n"
                << "  --mqtt-pass=<pass>       MQTT password\n"
                << "  --port=<port>            Local diagnostic HTTP port\n"
                << "  --ws-port=<port>         Local diagnostic WebSocket port\n"
                << "  --camera-source=<path>   Simulated image/video file path\n"
                << "  --camera-backend=<name>  Camera backend (auto, libcamera, v4l2, gstreamer, dshow, sim)\n"
                << "  --auto-camera            Start camera immediately at launch\n"
                << "  --kiosk                  Use compact gate kiosk fullscreen UI\n"
                << "  --screen-off-sec=<sec>   Smart screen-off idle delay in seconds (0=off)\n";
            std::exit(0);
        }

        if (arg == QStringLiteral("--auto-camera")) {
            qputenv("FACESENTINEL_AUTO_CAMERA", "1");
            continue;
        }
        if (arg == QStringLiteral("--kiosk")) {
            qputenv("FACESENTINEL_KIOSK", "1");
            continue;
        }

        if (setIfArg(arg, nextArg, QStringLiteral("--instance"), "FACESENTINEL_INSTANCE_ID", consumedNext)
            || setIfArg(arg, nextArg, QStringLiteral("--data-dir"), "FACESENTINEL_DATA_DIR", consumedNext)
            || setIfArg(arg, nextArg, QStringLiteral("--models-dir"), "FACESENTINEL_MODELS_DIR", consumedNext)
            || setIfArg(arg, nextArg, QStringLiteral("--hub-url"), "FACESENTINEL_HUB_URL", consumedNext)
            || setIfArg(arg, nextArg, QStringLiteral("--mqtt-broker"), "FACESENTINEL_MQTT_BROKER", consumedNext)
            || setIfArg(arg, nextArg, QStringLiteral("--mqtt-user"), "FACESENTINEL_MQTT_USER", consumedNext)
            || setIfArg(arg, nextArg, QStringLiteral("--mqtt-pass"), "FACESENTINEL_MQTT_PASS", consumedNext)
            || setIfArg(arg, nextArg, QStringLiteral("--port"), "FACESENTINEL_PORT", consumedNext)
            || setIfArg(arg, nextArg, QStringLiteral("--ws-port"), "FACESENTINEL_WS_PORT", consumedNext)
            || setIfArg(arg, nextArg, QStringLiteral("--camera-source"), "FACESENTINEL_CAMERA_SOURCE", consumedNext)
            || setIfArg(arg, nextArg, QStringLiteral("--camera-backend"), "FACESENTINEL_CAMERA_BACKEND", consumedNext)
            || setIfArg(arg, nextArg, QStringLiteral("--screen-off-sec"), "FACESENTINEL_SCREEN_OFF_SEC", consumedNext)) {
            if (consumedNext) {
                ++i;
            }
        }
    }
}

} // namespace

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("FaceSentinel"));
    app.setApplicationName(QStringLiteral("FaceSentinel Terminal"));
#ifdef FACESENTINEL_APP_VERSION
    app.setApplicationVersion(QStringLiteral(FACESENTINEL_APP_VERSION));
#else
    app.setApplicationVersion(QStringLiteral("0.3.0"));
#endif

    applyCliOverrides(QCoreApplication::arguments());

    QQmlApplicationEngine engine;
    QObject::connect(
        &engine,
        &QQmlApplicationEngine::objectCreationFailed,
        &app,
        []() {
            qCritical() << "Failed to load FaceSentinel.UI/Main";
            QCoreApplication::exit(-1);
        },
        Qt::QueuedConnection);

    engine.loadFromModule("FaceSentinel.UI", "Main");
    qInfo() << "FaceSentinel started, rootObjects=" << engine.rootObjects().size();
    return app.exec();
}
