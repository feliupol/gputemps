#pragma once

#include <QAtomicInt>
#include <QHash>
#include <QJsonValue>

#include <ksysguard/systemstats/SensorContainer.h>
#include <ksysguard/systemstats/SensorObject.h>
#include <ksysguard/systemstats/SensorPlugin.h>
#include <ksysguard/systemstats/SensorProperty.h>

class GpuTempsPlugin final : public KSysGuard::SensorPlugin
{
    Q_OBJECT

public:
    explicit GpuTempsPlugin(QObject *parent = nullptr, const QVariantList &args = {});

    void update() override;

private:
    struct GpuSensors {
        KSysGuard::SensorObject *object;
        KSysGuard::SensorProperty *core;
        KSysGuard::SensorProperty *junction;
        KSysGuard::SensorProperty *vram;
    };

    GpuSensors &sensorsForGpu(int index);
    static void updateTemperature(KSysGuard::SensorProperty *sensor, const QJsonValue &value);

    KSysGuard::SensorContainer m_container;
    QHash<int, GpuSensors> m_sensors;
    // Atomic so the guard in update() is safe even if ksystemstats ever
    // calls it reentrantly or from another thread, not just single-threaded
    // reentrancy (see update()).
    QAtomicInt m_updating{0};
};
