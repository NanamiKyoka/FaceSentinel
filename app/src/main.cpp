#include <QDebug>
#include <QGuiApplication>
#include <QQmlApplicationEngine>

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
