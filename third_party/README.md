# Third-party components

The full build redistributes these unmodified MPL 2.0 libraries. The following links point to the source revisions identified in the NuGet packages. See [MPL-2.0.txt](MPL-2.0.txt).

| Assembly | Version | Source |
| --- | --- | --- |
| LibreHardwareMonitorLib | 0.9.6 | [LibreHardwareMonitor](https://github.com/LibreHardwareMonitor/LibreHardwareMonitor/tree/3d331e3370efb858411f19511373eff65a218701) |
| DiskInfoToolkit | 1.1.2 | [DiskInfoToolkit](https://github.com/Blacktempel/DiskInfoToolkit/tree/25319eae5781e75bcf141e844ceab2afe94d40ea) |
| BlackSharp.Core | 1.0.7 | [BlackSharp](https://github.com/Blacktempel/BlackSharp/tree/c70b735c6cec123ee8a046ac4a0bc6c606f52cf0) |
| RAMSPDToolkit-NDD | 1.4.2 | [RAMSPDToolkit](https://github.com/Blacktempel/RAMSPDToolkit/tree/3b47b960e0830fef344624ad5e389675d5f0a1ce) |

- [LibreHardwareMonitor notices](LibreHardwareMonitor.NOTICES.txt) cover its third-party components, including [PawnIO.Modules](https://github.com/namazso/PawnIO.Modules).
- Full builds include the unmodified [PawnIO Setup 2.2.0](https://github.com/namazso/PawnIO.Setup/releases/tag/2.2.0) by namazso. Its redistribution notice permits redistribution of the unmodified installer. SHA-256 is 1f519a22e47187f70a1379a48ca604981c4fcf694f4e65b734aaa74a9fba3032. See the [driver source and license](https://github.com/namazso/PawnIO/tree/2.2.0). The installer is optional and only runs on explicit request.
- [HIDSharp 2.6.4](https://www.nuget.org/packages/HidSharp/2.6.4) uses [Apache 2.0](HidSharp.txt).
- The System.* assemblies use the [.NET MIT license](dotnet-MIT.txt). The dependency versions are pinned in OpenHardwareMonitorApi/SensorHost/packages.lock.json.
- [windows-sys and windows-link](https://github.com/microsoft/windows-rs) use the [MIT license](windows-rs-MIT.txt).
- [TrafficMonitorPlugins](https://github.com/zhongyang219/TrafficMonitorPlugins/tree/6e16f66572df917f6bb34356c605d4133cf9697c/Plugins/HardwareMonitor) provides the hardware dialogs, translations, icon and conventions for the compatibility adapter. Its MIT license is in OpenHardwareMonitorApi/Options/LICENSE and sensors/TrafficMonitorPlugins.LICENSE.txt in the full package.
- The optional skins contain rendered lettering from [Saira](https://github.com/google/fonts/tree/main/ofl/saira). [OFL 1.1](Saira-OFL.txt) applies to the typeface. No font files are installed.

The original TrafficMonitor license files are in the top level of the package.
