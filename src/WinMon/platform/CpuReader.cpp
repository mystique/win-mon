// SPDX-License-Identifier: MIT
/// Samples CPU load independently of the background firmware and SDK temperature probes.
#include "platform/CpuReader.h"
#include "platform/AsusCpuTemperature.h"
#include "platform/ProcessIdentity.h"

#include <pdhmsg.h>
#include <charconv>
#include <chrono>
#include <cmath>
#include <new>
#include <string>
#include <string_view>

namespace
{
constexpr wchar_t kTemperatureLibrary[] = L"fGetTemperature.dll";
constexpr wchar_t kSdkLibrary[] = L"cpuidsdk64.dll";
constexpr DWORD kLibrarySearch = LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32;
constexpr auto kTemperatureRetryInterval = std::chrono::seconds(5);

bool HasTemperatureLibraries(const std::wstring& directory)
{
    for (const wchar_t* name : {kTemperatureLibrary, kSdkLibrary, L"cpuidsdk.dll"})
    {
        const DWORD attributes = GetFileAttributesW((directory + name).c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_DIRECTORY))
        {
            return false;
        }
    }

    return true;
}

std::wstring FindTemperatureDirectory()
{
    auto directory = process::ExecutablePath();
    const auto separator = directory.find_last_of(L'\\');
    if (separator != std::wstring::npos)
    {
        directory.resize(separator + 1);
        if (HasTemperatureLibraries(directory))
        {
            return directory;
        }
    }

    wchar_t systemDirectory[MAX_PATH]{};
    const UINT length = GetSystemDirectoryW(systemDirectory, MAX_PATH);
    if (length == 0 || length >= MAX_PATH)
    {
        return {};
    }
    directory.assign(systemDirectory, length);
    if (directory.back() != L'\\')
    {
        directory += L'\\';
    }

    return HasTemperatureLibraries(directory) ? directory : std::wstring{};
}
}

CpuReader::~CpuReader()
{
    Stop();
}

void CpuReader::Start()
{
    if (worker_.joinable() || process::IsElevated() != true)
    {
        return;
    }
    try
    {
        worker_ = std::thread(&CpuReader::Run, this);
    }
    catch (const std::exception&)
    {
        // Load readings remain available even when no temperature worker can be started.
    }
}

void CpuReader::Stop() noexcept
{
    CloseLoadQuery();
    if (!worker_.joinable())
    {
        return;
    }
    {
        std::lock_guard lock(mutex_);
        stopRequested_ = true;
    }

    readyToRead_.notify_one();
    worker_.join();
    temperature_ = {};
    stopRequested_ = false;
    readRequested_ = false;
}

winmon::CpuSample CpuReader::Read()
{
    const auto load = ReadLoad();
    std::lock_guard lock(mutex_);
    if (worker_.joinable() && !readRequested_)
    {
        readRequested_ = true;
        readyToRead_.notify_one();
    }

    return {load, temperature_.Current(winmon::CpuTemperatureState::Clock::now())};
}

// Keep a working SDK active across missed samples. If initialization fails, a working
// firmware sensor avoids blocking subsequent samples on repeated slow SDK startup.
void CpuReader::Run()
{
    std::optional<AsusCpuTemperature> asus;
    bool firmwareOnly = false;
    using Clock = winmon::CpuTemperatureState::Clock;
    auto nextProbe = Clock::time_point::min();
    bool sdkReady = false;

    std::unique_lock lock(mutex_);

    while (!stopRequested_)
    {
        readRequested_ = false;
        lock.unlock();
        const bool probe = !firmwareOnly && !sdkReady && Clock::now() >= nextProbe;
        if (probe)
        {
            try
            {
                sdkReady = InitializeTemperatureSdk();
            }
            catch (const std::bad_alloc&)
            {
                // Leave temperature unavailable and try again on a later sample.
            }
            if (!sdkReady)
            {
                UnloadTemperatureSdk();
                nextProbe = Clock::now() + kTemperatureRetryInterval;
            }
        }

        auto celsius = sdkReady ? ReadTemperature() : std::nullopt;
        // Some SDK versions report zero when the sensor is missing. Preserve zero on
        // machines without a better reading, as it can also be a legitimate temperature.
        if ((probe || sdkReady || firmwareOnly) && (!celsius || *celsius == 0))
        {
            if (!asus)
            {
                asus.emplace();
            }
            if (const auto firmware = asus->Read())
            {
                celsius = firmware;
                firmwareOnly = !sdkReady;
            }
        }

        lock.lock();
        if (firmwareOnly || sdkReady)
        {
            const auto now = Clock::now();
            temperature_.Record(celsius, now);
            if (temperature_.ShouldRestart(now))
            {
                temperature_ = {};
                firmwareOnly = false;
                sdkReady = false;
                lock.unlock();
                UnloadTemperatureSdk();
                lock.lock();
            }
        }

        readyToRead_.wait(lock, [this] {
            return stopRequested_ || readRequested_;
        });
    }
    lock.unlock();
    UnloadTemperatureSdk();
}

bool CpuReader::InitializeTemperatureSdk()
{
    const auto directory = FindTemperatureDirectory();
    if (directory.empty())
    {
        return false;
    }
    // The wrapper loads the SDK by name, so preload the selected copy first.
    sdkModule_ = LoadLibraryExW((directory + kSdkLibrary).c_str(), nullptr, kLibrarySearch);
    if (!sdkModule_ || GetModuleHandleW(kSdkLibrary) != sdkModule_)
    {
        return false;
    }

    module_ = LoadLibraryExW((directory + kTemperatureLibrary).c_str(), nullptr, kLibrarySearch);
    if (!module_)
    {
        return false;
    }

    const auto init = reinterpret_cast<int (*)()>(GetProcAddress(module_, "InitCPUIDSDK"));
    const auto freeSdk =
        reinterpret_cast<decltype(freeSdk_)>(GetProcAddress(module_, "freeCPUIDSDK"));
    update_ = reinterpret_cast<decltype(update_)>(GetProcAddress(module_, "updateCPUData"));
    getData_ = reinterpret_cast<decltype(getData_)>(GetProcAddress(module_, "getCPUData"));
    if (!init || !freeSdk || !update_ || !getData_)
    {
        return false;
    }

    freeSdk_ = freeSdk;

    return init() == 1;
}

std::optional<unsigned> CpuReader::ReadLoad()
{
    const bool firstSample = !loadQuery_;
    if (firstSample &&
        (PdhOpenQueryW(nullptr, 0, &loadQuery_) != ERROR_SUCCESS ||
         PdhAddEnglishCounterW(loadQuery_, L"\\Processor Information(_Total)\\% Processor Time", 0,
                               &loadCounter_) != ERROR_SUCCESS))
    {
        CloseLoadQuery();
        return {};
    }
    if (PdhCollectQueryData(loadQuery_) != ERROR_SUCCESS)
    {
        CloseLoadQuery();
        return {};
    }
    PDH_FMT_COUNTERVALUE load{};
    if (!firstSample &&
        PdhGetFormattedCounterValue(loadCounter_, PDH_FMT_DOUBLE, nullptr, &load) ==
            ERROR_SUCCESS &&
        (load.CStatus == PDH_CSTATUS_VALID_DATA || load.CStatus == PDH_CSTATUS_NEW_DATA) &&
        load.doubleValue >= 0 && load.doubleValue <= 100)
    {
        return static_cast<unsigned>(std::lround(load.doubleValue));
    }

    return {};
}

void CpuReader::CloseLoadQuery() noexcept
{
    if (loadQuery_)
    {
        PdhCloseQuery(loadQuery_);
        loadQuery_ = nullptr;
        loadCounter_ = nullptr;
    }
}

void CpuReader::UnloadTemperatureSdk() noexcept
{
    if (freeSdk_)
    {
        freeSdk_();
        freeSdk_ = nullptr;
    }
    if (module_)
    {
        FreeLibrary(module_);
        module_ = nullptr;
    }
    if (sdkModule_)
    {
        FreeLibrary(sdkModule_);
        sdkModule_ = nullptr;
    }

    update_ = nullptr;
    getData_ = nullptr;
}

// Parse the wrapper's temperature field only after a successful refresh.
std::optional<int> CpuReader::ReadTemperature() const
{
    // A failed refresh can leave the previous JSON in the wrapper's buffer.
    if (update_() != 1)
    {
        return {};
    }
    const char* data = getData_();
    if (!data)
    {
        return {};
    }
    constexpr std::string_view key = "\"Temperature\"";
    constexpr std::string_view whitespace = " \t\r\n";
    std::string_view json(data);
    const auto field = json.find(key);
    if (field == std::string_view::npos)
    {
        return {};
    }

    const auto colon = json.find_first_not_of(whitespace, field + key.size());
    if (colon == std::string_view::npos || json[colon] != ':')
    {
        return {};
    }

    const auto value = json.find_first_not_of(whitespace, colon + 1);
    if (value == std::string_view::npos)
    {
        return {};
    }

    double celsius = 0;
    const auto end = json.data() + json.size();
    const auto result = std::from_chars(json.data() + value, end, celsius);
    const auto separator = json.find_first_not_of(whitespace, result.ptr - json.data());
    if (result.ec != std::errc{} || separator == std::string_view::npos ||
        (json[separator] != ',' && json[separator] != '}') || !std::isfinite(celsius) ||
        celsius <= -99.5 || celsius >= 999.5)
    {
        return {};
    }

    return static_cast<int>(std::lround(celsius));
}
