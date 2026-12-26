#pragma once
#ifndef WITHOUT_TEMPERATURE
#include <windows.h>

namespace PawnIO
{
    enum class State { Missing, Running, Installed, Unknown };
    State Detect();

    // Called on the UI thread, outside the sampling lock. Only a positive
    // response to our prompt can start the installer.
    void Offer(HWND owner, bool startup);

    inline bool ShouldOffer(State state, bool startup, bool deferred)
    {
        return state == State::Missing && !(startup && deferred);
    }

    inline bool NewlyEnabled(unsigned previous, unsigned current)
    {
        return (current & ~previous & 15u) != 0;
    }

    // Check again after the user decides and after staging the file. Other
    // programs can install this machine-wide driver while our dialog is open.
    template<class Probe, class Launch>
    DWORD InstallIfMissing(Probe probe, Launch launch)
    {
        auto state = probe();
        if (state == State::Missing)
        {
            const DWORD result = launch();
            if (result != ERROR_SUCCESS) return result; // includes 3010, never reboot here
            state = probe();
        }
        switch (state)
        {
        case State::Running:   return ERROR_SUCCESS;
        case State::Installed: return ERROR_SERVICE_NOT_ACTIVE;
        case State::Missing:   return ERROR_SERVICE_DOES_NOT_EXIST;
        default:               return ERROR_ACCESS_DENIED;
        }
    }

    DWORD Install(const wchar_t* source);

    struct Prompt
    {
        const wchar_t *title, *question, *details, *accept, *skip, *busy;
        DWORD Show(HWND owner, const wchar_t* source, DWORD (*install)(const wchar_t*)) const;
    };
}
#endif
