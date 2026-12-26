// Profile and unit conventions adapted from zhongyang219/TrafficMonitorPlugins,
// Plugins/HardwareMonitor (MIT, see OpenHardwareMonitorApi/Options/LICENSE).
#include "stdafx.h"
#ifndef WITHOUT_TEMPERATURE
#include "TrafficMonitor.h"
#include "HardwareItems.h"
#include "PawnIO.h"
#include "IniHelper.h"
#include <cmath>
#include <deque>

namespace
{
    std::wstring DefaultUnit(const std::wstring& type)
    {
        static const std::map<std::wstring, std::wstring> units{
            {L"Voltage",L"V"}, {L"Current",L"A"}, {L"Power",L"W"}, {L"Clock",L"MHz"},
            {L"Temperature",L"\u00b0C"}, {L"Load",L"%"}, {L"Frequency",L"Hz"}, {L"Fan",L"RPM"},
            {L"Flow",L"L/h"}, {L"Control",L"%"}, {L"Level",L"%"}, {L"Data",L"GB"},
            {L"SmallData",L"MB"}, {L"Throughput",L"KB/s"}, {L"TimeSpan",L"s"},
            {L"Energy",L"mWh"}, {L"Noise",L"dBA"}, {L"Conductivity",L"\u00b5S/cm"}, {L"Humidity",L"%"}
        };
        auto it = units.find(type);
        return it == units.end() ? L"" : it->second;
    }

    struct DisplaySettings
    {
        bool taskbar{}, mainSpace{}, barSpace{};
        bool Space() const { return taskbar ? barSpace : mainSpace; }
    };

    struct Channel final : IPluginItem
    {
        const DisplaySettings& display;
        std::wstring id, type, label, name, suffix, unit, sensor;
        int decimals{}, width{};
        bool showUnit{}, fixedWidth{}, notify{};
        double threshold{}, previous{};
        float raw{ NAN };
        mutable std::wstring text, sample;

        explicit Channel(const DisplaySettings& cfg) : display(cfg) {}
        const wchar_t* GetItemName() const override { return name.c_str(); }
        const wchar_t* GetItemId() const override { return id.c_str(); }
        const wchar_t* GetItemLableText() const override { return label.c_str(); }

        void ReadAppearance(CIniHelper& ini, const wchar_t* key)
        {
            decimals = std::clamp(ini.GetInt(key, L"decimal_places", 1), 0, 9);
            width = std::clamp(ini.GetInt(key, L"value_width", 3), 1, 32);
            fixedWidth = ini.GetBool(key, L"specify_value_width", true);
            unit = ini.GetString(key, L"unit", L"");
            if (unit.empty()) unit = DefaultUnit(type);
            showUnit = ini.GetBool(key, L"show_unit", true);
            notify = ini.GetBool(key, L"show_notify", false);
            threshold = _wtof(ini.GetString(key, L"notify_value", L"0").c_str());
        }

        float Converted() const
        {
            float n = raw;
            if ((type == L"Voltage" && unit == L"mV") || (type == L"Current" && unit == L"mA") ||
                (type == L"Power" && unit == L"mW")) n *= 1000;
            if ((type == L"Clock" && unit == L"GHz") || (type == L"SmallData" && unit == L"GB") ||
                (type == L"Energy" && unit == L"Wh")) n /= 1024;
            if (type == L"Temperature" && unit == L"\u00b0F") n = n * 9 / 5 + 32;
            if (type == L"Data" && unit == L"MB") n *= 1024;
            if (type == L"Throughput") n /= unit == L"MB/s" ? 1048576.f : 1024.f;
            if ((type == L"Power" && sensor == L"Discharge Rate") ||
                (type == L"Current" && sensor == L"Discharge Current")) n = -n;
            return n;
        }

        void AppendUnit(std::wstring& s) const
        {
            if (!showUnit) return;
            if (display.Space()) s += L' ';
            s += unit;
        }

        const wchar_t* GetItemValueText() const override
        {
            wchar_t value[64]{};
            float n = Converted();
            if (std::isfinite(n)) swprintf_s(value, L"%.*f", decimals, n);
            text = value[0] ? value : L"--";
            AppendUnit(text);
            return text.c_str();
        }

        const wchar_t* GetItemValueSampleText() const override
        {
            if (!fixedWidth) return GetItemValueText();
            sample.assign(width, L'0');
            if (decimals > 0) { sample += L'.'; sample.append(decimals, L'0'); }
            AppendUnit(sample);
            return sample.c_str();
        }

        int IsDrawResourceUsageGraph() const override { return type == L"Temperature" || type == L"Load"; }
        float GetResourceUsageGraphValue() const override
        {
            return IsDrawResourceUsageGraph() && std::isfinite(raw) ? raw / 100 : 0;
        }
    };

    class BuiltinHardware final : public ITMPlugin
    {
        DisplaySettings display;
        std::wstring config, tooltip;
        bool showTooltip{ true };
        HICON icon{};
        std::wstring title, description, command;
        bool chinese{};

    public:
        std::deque<Channel> items;
        unsigned mask{};
        std::wstring profile;

        ~BuiltinHardware()
        {
            if (icon) DestroyIcon(icon);
        }

        void Load(const wchar_t* directory)
        {
            config = directory;
            chinese = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_CHINESE;
            CIniHelper labels(chinese ? theApp.m_module_dir + L"sensors\\HardwareMonitor.zh-CN.ini" : L"");
            title = CCommon::LoadText(IDS_HARDWARE_BUILTIN_NAME).GetString();
            description = CCommon::LoadText(IDS_HARDWARE_BUILTIN_DESCRIPTION).GetString();
            command = labels.GetString(L"labels", L"HardwareInfo", L"Hardware info");
            icon = static_cast<HICON>(LoadImageW(nullptr, (theApp.m_module_dir + L"sensors\\HardwareMonitor.ico").c_str(),
                IMAGE_ICON, 16, 16, LR_LOADFROMFILE));
            CIniHelper ini(config + L"HardwareMonitor.ini");
            showTooltip = ini.GetBool(L"config", L"show_mouse_tooltip", true);
            const int count = ini.GetInt(L"config", L"item_count", 0);
            unsigned extra = 0;
            std::wstring keys;
            for (int i = 0; i < count && i < 128; ++i)
            {
                const auto section = L"item" + std::to_wstring(i);
                const auto key = section.c_str();
                auto path = ini.GetString(key, L"identifier", L"");
                auto last = path.rfind(L'/');
                if (last == std::wstring::npos || last < 2 || path.size() > 1024 ||
                    keys.size() + path.size() > 29990 || path.find_first_of(L"\r\n") != std::wstring::npos) continue;
                auto split = path.rfind(L'/', last - 1);
                if (split == std::wstring::npos) continue;
                const auto starts = [&](const wchar_t* prefix) { return path.rfind(prefix, 0) == 0; };
                bool enabled = true;
                auto group = [&](const wchar_t* setting, unsigned flag, bool additional = false) {
                    enabled = ini.GetBool(L"hardware", setting, !additional);
                    if (enabled) (additional ? extra : mask) |= flag;
                };
                if (starts(L"/intelcpu/") || starts(L"/amdcpu/") || starts(L"/cpu/"))
                    group(L"IsCpuEnabled", HI_CPU);
                else if (starts(L"/gpu-")) group(L"IsGpuEnabled", HI_GPU);
                else if (starts(L"/hdd/") || starts(L"/ssd/") || starts(L"/nvme/") || starts(L"/storage/"))
                    group(L"IsStorageEnabled", HI_HDD);
                else if (starts(L"/motherboard/")) group(L"IsMotherboardEnabled", HI_MBD);
                else if (starts(L"/battery/")) group(L"IsBatteryEnabled", 1, true);
                else if (starts(L"/nic/")) group(L"IsNetworkEnabled", 2, true);
                else if (starts(L"/ram/") || starts(L"/memory/")) group(L"IsMemoryEnabled", 4, true);
                else if (starts(L"/psu/")) group(L"IsPsuEnabled", 16, true);
                else
                {
                    // Unfamiliar vendor identifiers: use the user's enabled groups.
                    if (ini.GetBool(L"hardware", L"IsControllerEnabled", false)) extra |= 8;
                    if (ini.GetBool(L"hardware", L"IsPsuEnabled", false)) extra |= 16;
                    if (ini.GetBool(L"hardware", L"IsMotherboardEnabled", true)) mask |= HI_MBD;
                    if (ini.GetBool(L"hardware", L"IsStorageEnabled", true)) mask |= HI_HDD;
                }
                if (!enabled) continue;
                keys += L'\n';
                keys += path;
                auto& item = items.emplace_back(display);
                item.id = L"7KrUeFVl_" + path;
                item.type = path.substr(split + 1, last - split - 1);
                item.sensor = path.substr(last + 1);
                item.label = labels.GetString(L"labels", item.sensor.c_str(), item.sensor.c_str());
                item.suffix = L"/" + labels.GetString(L"labels", item.type.c_str(), item.type.c_str()) + L"/" + item.label;
                item.name = path.substr(0, split) + item.suffix;
                item.ReadAppearance(ini, key);
            }
            if (!items.empty()) mask |= 16;
            profile = std::to_wstring(extra) + keys;
        }

        // The upstream dialog requires a restart for additions/removals. Update
        // formatting immediately without invalidating pointers in menus and skins.
        void ReloadAppearance()
        {
            CIniHelper ini(config + L"HardwareMonitor.ini");
            showTooltip = ini.GetBool(L"config", L"show_mouse_tooltip", true);
            const int count = ini.GetInt(L"config", L"item_count", 0);
            for (int i = 0; i < count && i < 128; ++i)
            {
                const auto section = L"item" + std::to_wstring(i);
                const auto id = L"7KrUeFVl_" + ini.GetString(section.c_str(), L"identifier", L"");
                for (auto& item : items)
                    if (item.id == id) item.ReadAppearance(ini, section.c_str());
            }
        }

        void Open(bool info, void* owner)
        {
            PawnIO::Offer(static_cast<HWND>(owner), false);
            CSingleLock lock(&theApp.m_monitor_lock, TRUE);
            auto error = theApp.m_sensors.Edit(info, theApp.m_module_dir, config, profile);
            lock.Unlock();
            if (error)
                AfxMessageBox(CCommon::IntToString(error) + L"  TrafficMonitor.Options.exe", MB_ICONWARNING);
        }

        IPluginItem* GetItem(int index) override
        {
            return index >= 0 && static_cast<size_t>(index) < items.size() ? &items[index] : nullptr;
        }
        void DataRequired() override {} // the shared worker has already sampled these devices
        const wchar_t* GetInfo(PluginInfoIndex index) override
        {
            switch (index)
            {
            case TMI_NAME: return title.c_str();
            case TMI_DESCRIPTION: return description.c_str();
            case TMI_AUTHOR: return L"zhongyang219";
            case TMI_COPYRIGHT: return L"Copyright (C) by Zhong Yang 2025";
            case TMI_URL: return L"https://github.com/zhongyang219/TrafficMonitorPlugins";
            case TMI_VERSION: return L"1.0.1";
            default: return L"";
            }
        }
        void OnExtenedInfo(ExtendedInfoIndex index, const wchar_t* data) override
        {
            switch (index)
            {
            case EI_CONFIG_DIR: Load(data); break;
            case EI_DRAW_TASKBAR_WND: display.taskbar = _wtoi(data) != 0; break;
            case EI_TASKBAR_WND_SPERATE_WITH_SPACE: display.barSpace = _wtoi(data) != 0; break;
            case EI_MAIN_WND_SPERATE_WITH_SPACE: display.mainSpace = _wtoi(data) != 0; break;
            default: break;
            }
        }
        const wchar_t* GetTooltipInfo() override
        {
            tooltip.clear();
            if (showTooltip)
            {
                for (const auto& item : items)
                {
                    if (!tooltip.empty()) tooltip += L"\r\n";
                    tooltip += item.name + L": " + item.GetItemValueText();
                }
            }
            return tooltip.c_str();
        }
        void* GetPluginIcon() override { return icon; }
        OptionReturn ShowOptionsDialog(void* owner) override { Open(false, owner); return OR_OPTION_UNCHANGED; }
        int GetCommandCount() override { return 1; }
        const wchar_t* GetCommandName(int) override { return command.c_str(); }
        void OnPluginCommand(int, void* owner, void*) override { Open(true, owner); }

        void Publish(const SensorSnapshot& snapshot)
        {
            for (auto& item : items) item.raw = NAN;
            for (uint32_t i = 0; i < snapshot.count; ++i)
            {
                const auto& entry = snapshot.entries[i];
                if (entry.kind != 16 || entry.load < 0 || entry.load >= items.size()) continue;
                auto& item = items[static_cast<size_t>(entry.load)];
                item.raw = entry.temperature;
                if (item.name.front() == L'/') item.name = entry.name + item.suffix;
                if (!item.notify) continue;
                float value = item.Converted();
                if (item.previous < item.threshold && value >= item.threshold)
                {
                    auto msg = item.name + (chinese ? L" \u5df2\u8fbe\u5230 " : L" reached ") + item.GetItemValueText();
                    theApp.ShowNotifyMessage(msg.c_str());
                }
                item.previous = value;
            }
        }
    };
    BuiltinHardware& Backend()
    {
        static BuiltinHardware implementation;
        return implementation;
    }
}

ITMPlugin* HardwareItems::Instance() { return &Backend(); }
unsigned HardwareItems::Mask() { return Backend().mask; }
const std::wstring& HardwareItems::Profile() { return Backend().profile; }
void HardwareItems::ReloadAppearance() { Backend().ReloadAppearance(); }
void HardwareItems::Publish(const SensorSnapshot& snapshot) { Backend().Publish(snapshot); }
#endif
