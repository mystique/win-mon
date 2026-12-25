include(FetchContent)
FetchContent_Declare(Catch2
    URL https://codeload.github.com/catchorg/Catch2/tar.gz/refs/tags/v3.16.1
    URL_HASH SHA256=d16bd1b8b2364918bd472cb216394acb93bde6784890df0d91bccfb3f28d777d
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(Catch2)
list(APPEND CMAKE_MODULE_PATH "${catch2_SOURCE_DIR}/extras")
include(Catch)

# Test the same production sources; no alternate implementation or test-only defines.
add_library(WinMonTestNetwork STATIC ../src/WinMon/platform/NetworkObservationReader.cpp)
target_include_directories(WinMonTestNetwork PUBLIC ../src/WinMon)
target_link_libraries(WinMonTestNetwork PUBLIC WinMonCore Iphlpapi ole32)

add_library(WinMonTestRendering STATIC
    ../src/WinMon/floating/FloatingRateRenderer.cpp
    ../src/WinMon/floating/FloatingRateDrawing.cpp
)
target_include_directories(WinMonTestRendering PUBLIC ../src/WinMon)
target_link_libraries(WinMonTestRendering PUBLIC d2d1 windowscodecs ole32)

add_library(WinMonTestWindows STATIC
    ../src/WinMon/platform/AsusCpuTemperature.cpp
    ../src/WinMon/platform/CpuReader.cpp
    ../src/WinMon/platform/NvidiaGpuReader.cpp
    ../src/WinMon/platform/LaunchAtLogin.cpp
    ../src/WinMon/platform/AdministratorSignIn.cpp
    ../src/WinMon/platform/ProcessIdentity.cpp
    ../src/WinMon/settings/OperatorSettings.cpp
    ../src/WinMon/floating/FloatingRateDisplay.cpp
    ../src/WinMon/taskbar/RateStrip.cpp
    ../src/WinMon/app/TrayMessageWindow.cpp
    ../src/WinMon/app/OperatorActions.cpp
    ../src/WinMon/app/PrivilegeRestart.cpp
)
target_include_directories(WinMonTestWindows PUBLIC ../src/WinMon)
target_link_libraries(WinMonTestWindows PUBLIC WinMonCore WinMonTestNetwork WinMonTestRendering
    Shell32 Iphlpapi Pdh d2d1 dwrite windowscodecs ole32 oleaut32 Advapi32 Taskschd)

add_executable(WinMonUnitTests
    support/UnitMain.cpp
    unit/CpuTemperatureTests.cpp
    unit/NetworkSessionTests.cpp
    unit/OperatorMenuTests.cpp
    unit/SettingTransactionTests.cpp
    unit/ShellLifecycleTests.cpp
    unit/NetworkObservationTests.cpp
    unit/LedReadoutTests.cpp
    unit/FloatingAnimationTests.cpp
)
target_include_directories(WinMonUnitTests PRIVATE .)
target_link_libraries(WinMonUnitTests PRIVATE Catch2::Catch2 WinMonCore WinMonTestNetwork WinMonTestRendering)
set_property(TARGET WinMonUnitTests PROPERTY INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)
catch_discover_tests(WinMonUnitTests TEST_PREFIX "unit/" PROPERTIES LABELS unit TIMEOUT 15)

option(WINMON_CPU_SENSOR_TEST "Test live CPU temperature on an elevated sensor-equipped PC" OFF)
if(WINMON_CPU_SENSOR_TEST)
    add_executable(WinMonCpuSensorTest integration/CpuSensorTest.cpp)
    target_link_libraries(WinMonCpuSensorTest PRIVATE WinMonTestWindows)
    add_test(NAME integration/CpuSensor COMMAND WinMonCpuSensorTest)
    set_tests_properties(integration/CpuSensor PROPERTIES LABELS integration TIMEOUT 30)
endif()

add_executable(WinMonIntegrationTests
    support/WindowsMain.cpp
    integration/NetworkSessionTests.cpp
    integration/SettingsTests.cpp
    integration/LaunchAtLoginTests.cpp
    integration/FloatingRendererTests.cpp
    integration/RateStripRendererTests.cpp
    integration/FloatingWindowTests.cpp
    integration/HostLifecycleTests.cpp
)
target_include_directories(WinMonIntegrationTests PRIVATE .)
target_link_libraries(WinMonIntegrationTests PRIVATE Catch2::Catch2 WinMonTestWindows)
set_property(TARGET WinMonIntegrationTests PROPERTY INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)
catch_discover_tests(WinMonIntegrationTests TEST_PREFIX "integration/"
    PROPERTIES LABELS integration TIMEOUT 30 RESOURCE_LOCK winmon_desktop)

find_program(WINMON_POWERSHELL NAMES pwsh)
if(WINMON_POWERSHELL)
    add_test(NAME integration/SettingsGuard COMMAND "${WINMON_POWERSHELL}"
        -NoProfile -NonInteractive -File "${CMAKE_CURRENT_SOURCE_DIR}/integration/SettingsGuardTests.ps1")
    set_tests_properties(integration/SettingsGuard PROPERTIES LABELS integration TIMEOUT 15)
endif()

option(WINMON_INTERACTIVE_TESTS "Register tests that require an interactive Windows 11 desktop" OFF)
if(WINMON_INTERACTIVE_TESTS)
    add_executable(WinMonAcceptanceTests support/WindowsMain.cpp
        acceptance/TaskbarTests.cpp acceptance/OperatorActionTests.cpp ../src/WinMon/res/WinMon.rc)
    target_include_directories(WinMonAcceptanceTests PRIVATE . ../src/WinMon/res)
    target_link_libraries(WinMonAcceptanceTests PRIVATE Catch2::Catch2 WinMonTestWindows)
    set_property(TARGET WinMonAcceptanceTests PROPERTY INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)
    catch_discover_tests(WinMonAcceptanceTests TEST_PREFIX "acceptance/"
        PROPERTIES LABELS acceptance TIMEOUT 30 RESOURCE_LOCK winmon_desktop SKIP_REGULAR_EXPRESSION "SKIPPED")
    find_program(WINMON_POWERSHELL NAMES pwsh REQUIRED)
    add_test(NAME acceptance/ApplicationLifecycle COMMAND "${WINMON_POWERSHELL}"
        -NoProfile -NonInteractive -File "${CMAKE_CURRENT_SOURCE_DIR}/acceptance/windows-smoke.ps1"
        -Executable "$<TARGET_FILE:WinMon>")
    set_tests_properties(acceptance/ApplicationLifecycle PROPERTIES
        LABELS acceptance TIMEOUT 90 RESOURCE_LOCK winmon_desktop
        FIXTURES_REQUIRED application_settings)
    add_test(NAME acceptance/RestoreSettings COMMAND "${WINMON_POWERSHELL}"
        -NoProfile -NonInteractive -File "${CMAKE_CURRENT_SOURCE_DIR}/acceptance/windows-smoke.ps1"
        -Executable "$<TARGET_FILE:WinMon>" -Recover)
    set_tests_properties(acceptance/RestoreSettings PROPERTIES
        LABELS acceptance TIMEOUT 15 RESOURCE_LOCK winmon_desktop
        FIXTURES_CLEANUP application_settings)
endif()

option(WINMON_PRIVILEGE_TESTS "Observe operator-driven UAC changes in a test account" OFF)
if(WINMON_PRIVILEGE_TESTS)
    find_program(WINMON_POWERSHELL NAMES pwsh REQUIRED)
    add_test(NAME assisted/PrivilegeAndSignIn COMMAND "${WINMON_POWERSHELL}"
        -NoProfile -NonInteractive -File "${CMAKE_CURRENT_SOURCE_DIR}/acceptance/privilege-smoke.ps1"
        -Executable "$<TARGET_FILE:WinMon>")
    set_tests_properties(assisted/PrivilegeAndSignIn PROPERTIES
        LABELS assisted TIMEOUT 270 RESOURCE_LOCK winmon_desktop)
endif()

add_executable(WinMonVisualEvidence EXCLUDE_FROM_ALL visual/VisualEvidence.cpp)
target_link_libraries(WinMonVisualEvidence PRIVATE WinMonTestRendering)
add_custom_target(visual-evidence
    COMMAND WinMonVisualEvidence "${CMAKE_BINARY_DIR}/visual-evidence"
    DEPENDS WinMonVisualEvidence
    COMMENT "Generate visual evidence for manual review (not an automated test)")

# Keep LLVM optional for building the app. CI requests these targets explicitly.
find_program(WINMON_FORMAT NAMES clang-format)
find_program(WINMON_TIDY NAMES clang-tidy)
file(GLOB_RECURSE checked_sources CONFIGURE_DEPENDS
    "${PROJECT_SOURCE_DIR}/src/*.cpp" "${PROJECT_SOURCE_DIR}/src/*.h"
    "${PROJECT_SOURCE_DIR}/tests/*.cpp" "${PROJECT_SOURCE_DIR}/tests/*.h"
    "${PROJECT_SOURCE_DIR}/tests/*.cs")
list(FILTER checked_sources EXCLUDE REGEX "/PunctumGlyphs[.]h$")

if(WINMON_FORMAT)
    add_custom_target(check-format
        COMMAND "${WINMON_FORMAT}" --dry-run --Werror ${checked_sources}
        VERBATIM)
endif()

if(WINMON_TIDY)
    list(FILTER checked_sources INCLUDE REGEX "[.]cpp$")
    add_custom_target(check-tidy
        COMMAND "${WINMON_TIDY}" ${checked_sources} --
            -std=c++20 -D_AFXDLL -D_DLL -D_MT -DUNICODE -D_UNICODE -DNOMINMAX
            -DWIN32_LEAN_AND_MEAN -D_WIN32_WINNT=0x0A00 -DWINVER=0x0A00
            "-I${PROJECT_SOURCE_DIR}/src/WinMon" "-I${PROJECT_SOURCE_DIR}/src/WinMonCore"
            "-I${PROJECT_SOURCE_DIR}/tests" "-I${catch2_SOURCE_DIR}/src"
            "-I${catch2_BINARY_DIR}/generated-includes"
        WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
        VERBATIM)
endif()
