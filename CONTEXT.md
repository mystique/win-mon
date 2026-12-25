# Win Mon

A Win11-only tray utility named **Win Mon** that shows live NIC upload/download rates as a two-line strip on the primary taskbar and in an optional Floating Rate Display. The taskbar also supports memory, CPU and NVIDIA GPU readings. UI copy is English only, and menu labels stay plain: internal terms like NIC and Rate Strip never appear in them. There is no main window. Operator settings persist in the registry (see ADR-0007), except Monitored Network, which resets each launch. MFC is used only as a thin host for this surface (see ADR-0003), not as a general application framework feature set.

## Language

**Win Mon**:
The product and process the user runs. Tray tooltip and identity string are `Win Mon`.
_Avoid_: win-mon (except repo/folder), TrafficMonitor (reference tree only — ADR-0006), bandwidth monitor

**Rate Strip**:
The two-line display for selected network, CPU, GPU and memory readings embedded on the primary bottom taskbar only (see ADRs). Upload on top with ↑, download below with ↓. Taskbar Display Position chooses Left or Right (default Right): arrows precede the readings on Left and follow them on Right. Numeric readings are right-aligned in fixed columns; unit and arrow anchors remain stationary as rates change. It ignores the mouse unless **Enable Taskbar Context Menu** is on, and even then its only response is opening the Operator Menu — no click command, no tooltip. Hidden when that taskbar is missing or not bottom-aligned; not shown on secondary taskbars. Height is 36 DIP. Width depends on the selected groups, display style and total memory capacity. Network rates alone use 94 DIP in Standard, 79 DIP in Compact and 64 DIP in Condensed. Dimensions scale with taskbar DPI. It uses the same embedded Punctum glyphs as Floating Rate Display, with three integer digits and one decimal; oversized readings saturate at 999.9 in the core-selected unit. Only lit lamps are drawn; unused cells and unlit glyph positions stay transparent. Upload arrows are green and download arrows blue, with bright mint upload numbers, bright cyan download numbers and quieter neutral units on dark themes. The palette follows the same `AppsUseLightTheme` registry state as the Tray Icon, using deep green upload numbers/arrows, deep blue download numbers/arrows, dark-gray units and slightly fuller lamps on light themes. Theme-change notifications refresh the existing strip immediately without hiding or recreating it; the next Rate Sample also rechecks the palette. Taskbar lamps are slightly fuller than floating lamps; Floating Rate Display retains its original colors and dim-lamp grid. While running, Win Mon refreshes the strip position and theme color once per Rate Sample so changes in the notification area do not cause overlap or stale contrast. If embed fails while the Tray Icon is up, the process stays alive and retries (including via Shell Recovery). "Rate Strip" is an internal term: no menu label uses it.
_Avoid_: taskbar window, widget, HUD, overlay (unless contrasting implementation), main UI

**Floating Rate Display**:
An optional, borderless, always-on-top dark capsule, approximately 214x48 DIP with speed text shown. Green upload and blue download semicircles fill symmetrically from their left and right ends toward the top/bottom midpoint. Their outer diameter and each chart's clip width have an exact 5:8 ratio. Independent, aligned upper/lower continuous trends have faint grids, clipped gradient fills, a 1.5 DIP center gap, and 16 real Rate Samples sharing the recent peak scale (minimum 1000 bytes/s, smoothing 0.35). Trends scroll linearly across each one-second sample interval using the shared animation timer; one extra outgoing sample keeps the left edge continuous without inventing samples. Hidden charts, settled flat history and disabled Windows animations use static endpoints. The inner traveling water wave uses activity-dependent 2200–1000ms periods and a 15%–80% target level; idle water drains to zero. A shared approximately 30 FPS native timer animates water and text visibility without adding samples; hidden and settled idle displays stop it, and disabled Windows animations use static endpoints.

Each readout uses nine fixed Punctum LED cells (arrow, three right-aligned integer cells, decimal point, fraction, three unit cells). The decimal cell has 21 round lamps (3x7); the other cells have 35 (5x7), including dim leading numeric cells; gaps have no lamps. Embedded OFL glyph masks render without font installation. Values beyond the three-digit capacity saturate at 999.9 in the core-selected unit, matching Rate Strip capacity. Show Floating Text fades both complete readouts and their dim lamps while narrowing the actual capsule to ring and unchanged charts; showing restores width. Transitions use reversible ease-out cubic, 220ms hiding/180ms showing, and share the water timer. The current body and separate input-transparent shadow resize together, retaining fixed chart geometry and DPI scaling. The surface has no taskbar or Alt-Tab entry, drags without activation, and opens the Operator Menu on right-click. It remains available while the Rate Strip is hidden. Network changes reset graphical history/activity. Visibility, text visibility and desktop position persist; first use or an unusable restored position uses the primary work area's upper-right corner. Expansion constrains the changing geometry to the monitor work area.

Double-clicking the circular body cycles circle only → charts → charts and text → charts → circle only. At startup or after an external visibility setter, existing text is hidden first, then existing charts, before expansion resumes. Text-only starts by hiding text. Each step uses the existing setting transaction; a failed step retains the cycle direction. The direction is session-only; chart/text preferences persist. Double-clicks outside the circular body do not change visibility.

_Avoid_: floating window, dashboard, overlay, main window

**Tray Icon**:
The notification-area icon that is the primary operator entry (Operator Menu only). Visible by default and controlled by Show Tray Icon. If no other menu entry is actually available, it is temporarily restored even when its saved preference is hidden; normal visibility resumes when another entry becomes available. Startup establishes this safety entry before restoring the displays; if icon creation fails, Win Mon shows an error message and exits.
_Avoid_: main window, shell icon (ambiguous)

**Operator Menu**:
The tray context menu, opened from the Tray Icon, from the Rate Strip when **Enable Taskbar Context Menu** is on, or from the Floating Rate Display. Structure: disabled Win Mon version label; separator; **Monitored Network** submenu; separator; **Show Taskbar Text**, **Taskbar Display Content** submenu, **Taskbar Display Position** submenu (Left / Right), **Taskbar Display Style** submenu (Standard / Compact / Condensed), **Enable Taskbar Context Menu**; separator; **Show Tray Icon**; separator; **Show Floating Display**, **Show Floating Text**, **Show Floating Charts**, **Floating Display Opacity** submenu (10% through 100%); separator; **Run as administrator**, **Start at Sign-in**; separator; **Exit**. Taskbar content, position, style and context-menu configuration only appear while Show Taskbar Text is enabled; floating text, charts and opacity configuration only appear while Show Floating Display is enabled. Hidden configuration retains its saved values. Closing the last actual menu entry is disabled: taskbar access requires visible text and its context menu enabled, tray access requires the icon, and floating access requires the visible body. Actions recheck availability before execution. The submenu is a radio list with **All** first, then each NIC represented in the classic Windows Network Connections folder (friendly/alias name, else description). Labels are plain English, free of internal terms such as NIC or Rate Strip.
_Avoid_: main menu, settings dialog

**Run as administrator**:
Operator Menu check item that saves the current user's launch preference, default off. Switching it restarts Win Mon under the requested permissions. Future manual launches request UAC elevation when it is on.

**Start at Sign-in**:
Operator Menu check item that registers or removes the current user's sign-in launch. Uses a Run entry in ordinary mode and an interactive logon task with highest privileges in administrator mode. The menu reads the active registration when it opens.
_Avoid_: autostart (as label), startup entry

**Enable Taskbar Context Menu**:
Operator Menu check item that decides whether the Rate Strip answers a right-click by opening the Operator Menu. Off by default. Persisted as the `TaskbarContextMenuEnabled` DWORD under `HKCU\Software\Win Mon` and applied at launch, so the choice survives a restart. While off, the strip stays display-only and clicks fall through to the taskbar. It does not affect the Floating Rate Display.
_Avoid_: enable clicks, interactive mode, hotspot

**Show Floating Display**:
Operator Menu check item that shows or hides the Floating Rate Display. Off by default and persisted as the `FloatingDisplayVisible` DWORD under `HKCU\Software\Win Mon` across restarts.
_Avoid_: show window, floating display toggle


**Show Floating Text**:
Operator Menu check item, on by default. Persists as the `FloatingTextVisible` DWORD (0/1; absent, unreadable, wrong type or unknown values mean on). Applies to both floating LED rows and dim lamps, with reversible width/opacity transitions; its menu item appears only while the display is enabled. Failed persistence restores the prior live choice.

**Exit**:
Operator Menu command that removes the Tray Icon, destroys the Rate Strip and Floating Rate Display, and ends the process without leaving shell chrome behind and without altering other taskbar children.
_Avoid_: Quit, Close

**NIC**:
A system network interface the user may select for rate display. Monitored Network lists non-loopback NICs represented in the classic Windows Network Connections folder, whether up or down; if that classification is unavailable, it retains all enumerated non-loopback NICs. NIC stays an internal term: the menu says Network.
_Avoid_: connection, adapter (as domain term), interface (unless Windows API talk)

**All NICs**:
The default aggregate selection each launch: sum of rates over hardware NICs that are up, excluding loopback and NICs absent from the classic Windows Network Connections folder when that classification is available. If classification is unavailable, sum all enumerated up non-loopback hardware NICs. Virtual and tunnel NICs remain individually selectable but do not participate in All NICs. Menu label: `All`.
_Avoid_: Auto, total speed, select all, 全部

**Upload Rate** / **Download Rate**:
Bytes-per-second throughput shown by the Rate Strip and Floating Rate Display. Units auto-scale among `K/s`, `M/s`, and `G/s` (base 1000), always at least `K/s` (never bare bytes or a `B` in the unit), one decimal place — e.g. `0.0 K/s`, `1.1 K/s`, `12.3 M/s`.
_Avoid_: speed (alone), bandwidth, traffic, KB/s, MB/s, B/s

**Rate Sample**:
One periodic measurement used to compute Upload/Download Rate. Interval: 1 second.
_Avoid_: poll, tick (unless implementation)

**Monitored Network**:
Menu label for which NIC (or All NICs) feeds both the Rate Strip and Floating Rate Display. Default each launch: All NICs. Not persisted. If the selected NIC disappears from the system, selection falls back to All NICs; if it remains but is down, keep selection and show zero rates. Under All NICs with nothing up (or no NICs), both rates show as zero.
_Avoid_: connection preference, remembered adapter

**Single Instance**:
At most one Win Mon process owns the Tray Icon, Rate Strip and Floating Rate Display. A second launch exits silently without feedback.
_Avoid_: mutex (implementation), singleton app

**Shell Recovery**:
After Explorer/taskbar recreation, Win Mon re-creates the Rate Strip and Tray Icon and keeps the in-memory Monitored Network choice and sampling state. The message sink is a hidden top-level window so it receives the registered `TaskbarCreated` broadcast. No user prompt. DPI change and primary-monitor change re-find/relayout the Rate Strip while running; the periodic refresh also tracks notification-area geometry and theme color changes.
_Avoid_: restart app, relaunch

**Taskbar Display Content**:
Choose one or more of Network Speed, CPU, GPU and Memory for the Rate Strip. Network Speed and Memory default on. CPU defaults off and is always selectable. Its temperature probe runs in the background after the tray starts. The last valid temperature remains visible for up to three seconds. Before the first reading or after expiry the strip shows `--°C`. The elevated worker tries the DLL SDK first. If initialization fails, it uses ASUS WMI while available. A missing or zero SDK reading triggers a WMI check for that sample only. Without a valid WMI reading, the original SDK result stands. Five seconds of consecutive failed reads trigger source selection again on the next sample. Native CPU usage is sampled independently. GPU defaults off and appears after a successful probe. If no saved group is available, show Network Speed for the session.

**Taskbar Display Style**:
The persisted choice of Standard (default round lamps), Compact (75% wide ellipses) or Condensed (50% wide rectangles) for taskbar text. Icons, arrows, vertical spacing and the Floating Rate Display stay unchanged.

**Taskbar Display Position**:
The operator's persisted choice of the primary bottom taskbar's left-side or notification-side location for the Rate Strip, with Right as the default. Direction arrows sit on the outer side of the reading; stable numeric and unit columns keep rate changes from moving the unit or arrow anchors. Left temporarily hides when its region is occupied or the Windows shell geometry cannot be verified, retaining the selection and retrying each Rate Sample.
_Avoid_: alignment toggle, taskbar orientation

Extension (2026-10-11): Show Floating Charts independently controls both trend regions and persists as FloatingChartsVisible (DWORD, default on). It uses the existing reversible 220ms hide/180ms show animation and shared timer; hiding shifts speed text left. Hiding both charts and text leaves a circular 48 DIP body with the original ring diameter, 54 DIP canvas including shadow. Sampling history continues while charts are hidden.

**Floating Display Opacity**: A native Operator Menu submenu with ten radio choices, 10%, 20%, ... 100% (100% fully opaque). Selection immediately applies to the floating body and shadow, then persists FloatingDisplayOpacity as a DWORD. Missing/invalid data defaults to 100; legacy slider values round to the nearest ten. Failed saving restores the previous live value. The Rate Strip is unaffected. The entire Operator Menu uses native Windows menus.

Menu terminology update (2026-10-14): registry values use TaskbarContextMenuEnabled, TaskbarDisplayPosition, FloatingDisplayVisible, FloatingTextVisible, FloatingChartsVisible, FloatingDisplayOpacity and FloatingDisplayPosition. Previous names are not read or migrated; missing values use the documented defaults. The sign-in Run entry remains named Win Mon.

Display visibility update (2026-10-15): Show Taskbar Text and Show Tray Icon persist as TaskbarTextVisible and TrayIconVisible DWORDs (default on, including invalid data). Shell recovery respects hidden display preferences and temporarily restores the Tray Icon if every other actual menu entry is unavailable.

At startup, if saved preferences disable every menu entry (including taskbar text with its context menu disabled), enable both the Tray Icon and Floating Rate Display and persist both choices. Registry write failure retains the live recovery choices. Temporary loss of an otherwise configured entry still uses the tray-only fallback above.
