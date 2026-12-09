# Ordinary permissions by default

Win Mon uses ordinary permissions by default for NIC sampling and tray and taskbar UI. Run as administrator is an explicit per-user preference that requests UAC elevation on future manual launches. With Start at Sign-in enabled, administrator mode registers a highest-privilege interactive logon task for the current user.

If another app also embeds chrome into the taskbar (for example, TrafficMonitor), Win Mon does not detect, coordinate, or resolve overlap. Clash is an accepted product limitation.
