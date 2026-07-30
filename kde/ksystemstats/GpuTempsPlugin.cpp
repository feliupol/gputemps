#include "GpuTempsPlugin.h"

#include <QDBusInterface>
#include <QDBusReply>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <KPluginFactory>

namespace {

constexpr auto kBusName = "org.feliupol.GpuTemps";
constexpr auto kObjectPath = "/org/feliupol/GpuTemps";
constexpr auto kInterfaceName = "org.feliupol.GpuTemps";
constexpr int kBusTimeoutMs = 200;
constexpr int kMaximumTemperatureCelsius = 120;

} // namespace

K_PLUGIN_CLASS_WITH_JSON(GpuTempsPlugin, "metadata.json")

GpuTempsPlugin::GpuTempsPlugin(QObject *parent, const QVariantList &args)
    : KSysGuard::SensorPlugin(parent, args)
    , m_container(QStringLiteral("gputemps"), QStringLiteral("GPU Temperatures"), this)
{
    addContainer(&m_container);
}

void GpuTempsPlugin::update()
{
    // interface.call() blocks by pumping the event loop, which lets ksystemstats'
    // own poll timer re-enter update() before this call returns and register
    // "gpu0" twice. Guard against that reentrancy.
    if (m_updating)
        return;
    m_updating = true;

    QDBusInterface interface(
        QString::fromLatin1(kBusName),
        QString::fromLatin1(kObjectPath),
        QString::fromLatin1(kInterfaceName),
        QDBusConnection::systemBus()
    );
    interface.setTimeout(kBusTimeoutMs);

    const QDBusReply<QString> reply = interface.call(QStringLiteral("GetLatest"));
    if (reply.isValid()) {
        const QJsonDocument document = QJsonDocument::fromJson(reply.value().toUtf8());
        if (document.isObject()) {
            const QJsonArray gpus = document.object().value(QStringLiteral("gpus")).toArray();
            for (const QJsonValue &gpu_value : gpus) {
                if (!gpu_value.isObject())
                    continue;

                const QJsonObject gpu = gpu_value.toObject();
                const QJsonValue index_value = gpu.value(QStringLiteral("index"));
                if (!index_value.isDouble())
                    continue;

                GpuSensors &sensors = sensorsForGpu(index_value.toInt());
                updateTemperature(sensors.core, gpu.value(QStringLiteral("core")));
                updateTemperature(sensors.junction, gpu.value(QStringLiteral("junction")));
                updateTemperature(sensors.vram, gpu.value(QStringLiteral("vram")));
            }
        }
    }

    m_updating = false;
}

GpuTempsPlugin::GpuSensors &GpuTempsPlugin::sensorsForGpu(int index)
{
    const auto existing = m_sensors.find(index);
    if (existing != m_sensors.end())
        return existing.value();

    const QString gpu_id = QStringLiteral("gpu%1").arg(index);
    auto *object = new KSysGuard::SensorObject(
        gpu_id,
        QStringLiteral("GPU %1").arg(index),
        &m_container
    );

    auto *core = new KSysGuard::SensorProperty(
        QStringLiteral("core"),
        QStringLiteral("Core temperature"),
        QVariant(),
        object
    );
    auto *junction = new KSysGuard::SensorProperty(
        QStringLiteral("junction"),
        QStringLiteral("Junction temperature"),
        QVariant(),
        object
    );
    auto *vram = new KSysGuard::SensorProperty(
        QStringLiteral("vram"),
        QStringLiteral("VRAM temperature"),
        QVariant(),
        object
    );

    object->addProperty(core);
    object->addProperty(junction);
    object->addProperty(vram);
    m_container.addObject(object);

    for (KSysGuard::SensorProperty *sensor : {core, junction, vram}) {
        sensor->setUnit(KSysGuard::UnitCelsius);
        sensor->setMax(kMaximumTemperatureCelsius);
    }

    return m_sensors.insert(index, {object, core, junction, vram}).value();
}

void GpuTempsPlugin::updateTemperature(KSysGuard::SensorProperty *sensor, const QJsonValue &value)
{
    if (value.isDouble())
        sensor->setValue(value.toDouble());
}

#include "GpuTempsPlugin.moc"
