// Standalone test, run in the fresh test directory. No driver installation.
#include <cassert>
#include <cstdio>
#include "../TrafficMonitor/PawnIOSetup.cpp"
#pragma comment(linker,"/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

int wmain(int argc, wchar_t** argv)
{
    using namespace PawnIO;
    assert(argc == 2);
    assert(NewlyEnabled(0, 1) && NewlyEnabled(2, 3));
    assert(!NewlyEnabled(1, 1) && !NewlyEnabled(3, 0));
    assert(ShouldOffer(State::Missing, true, false));
    assert(!ShouldOffer(State::Missing, true, true));
    assert(ShouldOffer(State::Missing, false, true));
    constexpr LONG missing = ERROR_FILE_NOT_FOUND;
    assert(Registration(missing, missing, missing) == State::Missing);
    assert(Registration(0, missing, missing) == State::Installed);
    assert(Registration(missing, 0, missing) == State::Installed);
    assert(Registration(missing, missing, 0) == State::Installed);
    assert(Registration(missing, ERROR_ACCESS_DENIED, missing) == State::Unknown);
    int calls = 0;
    auto setup = [&] { ++calls; return ERROR_SUCCESS; };
    for (State current : {State::Running, State::Installed, State::Unknown})
    {
        assert(!ShouldOffer(current, false, false));
        InstallIfMissing([&] { return current; }, setup);
        assert(calls == 0);
    }
    auto missingProbe = [] { return State::Missing; };
    assert(InstallIfMissing(missingProbe, setup) == ERROR_SERVICE_DOES_NOT_EXIST);
    assert(calls == 1);
    assert(InstallIfMissing([&] { return calls == 1 ? State::Missing : State::Running; }, setup) == ERROR_SUCCESS);
    assert(calls == 2);
    for (DWORD code : {ERROR_SUCCESS_REBOOT_REQUIRED, ERROR_CANCELLED, ERROR_ACCESS_DENIED})
        assert(InstallIfMissing(missingProbe, [=] { return code; }) == code);
    assert(CopyVerified(argv[1], L"verified.bin") == ERROR_SUCCESS);
    auto file = _wfopen(L"verified.bin", L"r+b");
    assert(file && fputc(0, file) == 0 && fclose(file) == 0);
    assert(CopyVerified(L"verified.bin", L"tampered.bin") == ERROR_INVALID_IMAGE_HASH);
    assert(CopyVerified(L"missing.bin", L"unused.bin") == ERROR_FILE_NOT_FOUND);
    assert(DeleteFileW(L"verified.bin") && DeleteFileW(L"tampered.bin"));
    puts("PASS PawnIO detection, consent, duplicate suppression, setup results and SHA-256 pin");
}
