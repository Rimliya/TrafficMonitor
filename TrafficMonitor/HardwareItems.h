#pragma once
#ifndef WITHOUT_TEMPERATURE
#include "PluginInterface.h"
#include "SensorMonitor.h"

// Keep existing 7KrUeFVl_ display IDs, item ordering and INI files. This is a
// presentation adapter for the built-in sampler, not another hardware reader.
namespace HardwareItems
{
    ITMPlugin* Instance();
    unsigned Mask();
    const std::wstring& Profile();
    void ReloadAppearance();
    void Publish(const SensorSnapshot& snapshot);
}
#endif
