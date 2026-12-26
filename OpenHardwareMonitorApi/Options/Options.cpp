#include "HardwareMonitor.h"
#include <vcclr.h>

using namespace HardwareMonitor;
using namespace System::Windows::Forms;

// The upstream dialogs and their local Computer exist only while the user edits
// settings or inspects sensors. Normal sampling never loads this executable.
static void Refresh(Object^ sender, EventArgs^)
{
    try
    {
        auto state = MonitorGlobal::Instance();
        auto feed = safe_cast<EditorFeed^>(safe_cast<Timer^>(sender)->Tag);
        bool refresh = state->setttings_form || (state->monitor_form && CHardwareMonitor::GetInstance()->m_settings.hardware_info_auto_refresh);
        if (feed->Refresh(state->computer, state->updateVisitor, refresh) && refresh)
        {
            if (state->setttings_form) state->setttings_form->UpdateItemsValue();
            if (state->monitor_form) state->monitor_form->UpdateData();
        }
    }
    catch (Exception^) {}
}

[STAThread]
int main(array<String^>^ args)
{
    if (args->Length != 2 || (args[0] != "settings" && args[0] != "info" && args[0] != "check")) return 2;
    if (LibreHardwareMonitor::Hardware::Computer::typeid->Assembly->GetName()->Version->ToString() != "0.9.6.0") return 3;
    // Rust assigns the process to its job before allowing any driver access.
    if (args[0] != "check" && Console::OpenStandardInput()->ReadByte() != 0) return 6;
    Application::EnableVisualStyles();
    Application::SetCompatibleTextRenderingDefault(false);
    ITMPlugin* plugin = CHardwareMonitor::GetInstance();
    if (!plugin) return 4;
    try
    {
        pin_ptr<const wchar_t> path = PtrToStringChars(args[1] + "\\");
        plugin->OnExtenedInfo(ITMPlugin::EI_CONFIG_DIR, path);
        if (args[0] == "check")
            return plugin->GetInfo(ITMPlugin::TMI_NAME)[0] && plugin->GetPluginIcon() ? 0 : 5;
        Timer^ timer = gcnew Timer();
        timer->Tag = gcnew EditorFeed();
        timer->Interval = 200;
        timer->Tick += gcnew EventHandler(&Refresh);
        timer->Start();
        if (args[0] == "info") plugin->OnPluginCommand(0, nullptr, nullptr);
        else if (plugin->ShowOptionsDialog(nullptr) == ITMPlugin::OR_OPTION_CHANGED) return 10;
        return 0;
    }
    finally { MonitorGlobal::Instance()->UnInit(); }
}
