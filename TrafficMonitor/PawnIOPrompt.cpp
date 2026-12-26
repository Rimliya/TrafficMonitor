#include "stdafx.h"
#ifndef WITHOUT_TEMPERATURE
#include "TrafficMonitor.h"
#include "WindowsSettingHelper.h"
#include "PawnIO.h"

void PawnIO::Offer(HWND owner, bool startup)
{
    // A modal dialog also dispatches timers and plugin commands. Never nest
    // another prompt, including during the first second after launch.
    static bool showing = false;
    if (showing || !CWindowsSettingHelper::HasSensorRuntime()) return;
    showing = true;
    struct Reset { ~Reset() { showing = false; } } reset;

    const auto state = Detect();
    if (state == State::Running)
    {
        theApp.m_pawnio_deferred = false;
        return;
    }
    if (!ShouldOffer(state, startup, theApp.m_pawnio_deferred))
    {
        if (!startup)
            MessageBoxW(owner, CCommon::LoadText(state == State::Installed ? IDS_PAWNIO_INACTIVE : IDS_PAWNIO_UNKNOWN),
                        APP_NAME, MB_ICONINFORMATION);
        return;
    }

    SYSTEM_INFO system{};
    GetNativeSystemInfo(&system);
    if (system.wProcessorArchitecture != PROCESSOR_ARCHITECTURE_AMD64 &&
        system.wProcessorArchitecture != PROCESSOR_ARCHITECTURE_ARM64)
    {
        if (!startup)
            MessageBoxW(owner, CCommon::LoadText(IDS_PAWNIO_UNSUPPORTED), APP_NAME, MB_ICONINFORMATION);
        return;
    }

    auto source = theApp.m_module_dir + L"sensors\\PawnIO_setup.exe";
    const DWORD result = Prompt{ APP_NAME,
        CCommon::LoadText(IDS_PAWNIO_QUESTION), CCommon::LoadText(IDS_PAWNIO_DETAILS),
        CCommon::LoadText(IDS_PAWNIO_INSTALL), CCommon::LoadText(IDS_PAWNIO_SKIP),
        CCommon::LoadText(IDS_PAWNIO_BUSY) }.Show(owner, source.c_str(), Install);

    // Do not nag on every logon. An explicit re-enable or opening hardware
    // options still allows a retry without editing the configuration.
    theApp.m_pawnio_deferred = result != ERROR_SUCCESS;
    if (result == ERROR_CANCELLED) return;
    if (result == ERROR_SUCCESS)
    {
        // LHM caches PawnIO availability at first use. Only recycle the
        // sensor process. The normal sample timer will start it again.
        {
            CSingleLock guard(&theApp.m_monitor_lock, TRUE);
            theApp.m_sensors.Poll(0, theApp.m_module_dir);
        }
        MessageBoxW(owner, CCommon::LoadText(IDS_PAWNIO_READY), APP_NAME, MB_ICONINFORMATION);
    }
    else if (result == ERROR_SUCCESS_REBOOT_REQUIRED || result == ERROR_SUCCESS_REBOOT_INITIATED)
        MessageBoxW(owner, CCommon::LoadText(IDS_PAWNIO_REBOOT), APP_NAME, MB_ICONINFORMATION);
    else if (result == ERROR_SERVICE_NOT_ACTIVE)
        MessageBoxW(owner, CCommon::LoadText(IDS_PAWNIO_INACTIVE), APP_NAME, MB_ICONINFORMATION);
    else if (result == ERROR_TIMEOUT)
        MessageBoxW(owner, CCommon::LoadText(IDS_PAWNIO_TIMEOUT), APP_NAME, MB_ICONWARNING);
    else
        MessageBoxW(owner, CCommon::LoadTextFormat(IDS_PAWNIO_FAILED, { static_cast<int>(result) }),
                    APP_NAME, MB_ICONWARNING);
}
#endif
