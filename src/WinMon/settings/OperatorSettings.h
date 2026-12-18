// SPDX-License-Identifier: MIT
// Copyright (c) 2026 mk2.app

#pragma once

#include <windows.h>
#include "WinMonCore.h"

namespace settings
{
/// Repairs missing menu access on startup. If persistence fails the live repair still applies.
[[nodiscard]] winmon::OperatorMenuToggles LoadStartupToggles(bool gpuAvailable) noexcept;
[[nodiscard]] bool IsLightTheme() noexcept;
[[nodiscard]] bool IsRunAsAdministrator() noexcept;
bool SetRunAsAdministrator(bool enabled) noexcept;
[[nodiscard]] bool IsTaskbarTextVisible() noexcept;
bool SetTaskbarTextVisible(bool visible) noexcept;
[[nodiscard]] bool IsTrayIconVisible() noexcept;
bool SetTrayIconVisible(bool visible) noexcept;
/// Normalizes legacy percentages to the nearest ten. Missing or invalid values mean 100.
int GetFloatingDisplayOpacity() noexcept;
/// Accepts multiples of ten from 10 through 100. Returns false on invalid input or write failure.
bool SetFloatingDisplayOpacity(int percent) noexcept;
[[nodiscard]] bool AreFloatingChartsVisible() noexcept;
bool SetFloatingChartsVisible(bool visible) noexcept;
[[nodiscard]] bool IsFloatingTextVisible() noexcept;
bool SetFloatingTextVisible(bool visible) noexcept;
[[nodiscard]] bool IsTaskbarRatesVisible() noexcept;
bool SetTaskbarGpuVisible(bool visible) noexcept;
[[nodiscard]] bool IsTaskbarCpuVisible() noexcept;
bool SetTaskbarCpuVisible(bool visible) noexcept;
bool SetTaskbarRatesVisible(bool visible) noexcept;
[[nodiscard]] bool IsTaskbarMemoryVisible() noexcept;
bool SetTaskbarMemoryVisible(bool visible) noexcept;
[[nodiscard]] bool IsTaskbarDisplayOnLeft() noexcept;
bool SetTaskbarDisplayOnLeft(bool left) noexcept;
[[nodiscard]] winmon::TaskbarDisplayStyle GetTaskbarDisplayStyle() noexcept;
bool SetTaskbarDisplayStyle(winmon::TaskbarDisplayStyle style) noexcept;
/// Missing or unreadable preferences leave the taskbar display click-through.
[[nodiscard]] bool IsTaskbarContextMenuEnabled() noexcept;

bool SetTaskbarContextMenuEnabled(bool enabled) noexcept;

[[nodiscard]] bool IsFloatingDisplayEnabled() noexcept;

bool SetFloatingDisplayEnabled(bool enabled) noexcept;

/// Use the output only on success. Coordinates are signed desktop pixels.
[[nodiscard]] bool GetFloatingDisplayPosition(POINT& position) noexcept;

bool SetFloatingDisplayPosition(POINT position) noexcept;

}
