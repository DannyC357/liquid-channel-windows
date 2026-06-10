#include <windows.h>
#include <setupapi.h>
#include <shellapi.h>

#include <algorithm>
#include <cstdint>
#include <cwctype>
#include <iostream>
#include <optional>
#include <string>
#include <vector>

namespace {

constexpr GUID kLiquidInterfaceGuid{
    0x4d36e96c,
    0xe325,
    0x11ce,
    {0xbf, 0xc1, 0x08, 0x00, 0x2b, 0xe1, 0x03, 0x18},
};

constexpr DWORD kResetDeviceIoctl = 0x00220004;

struct ScopedHandle {
    HANDLE value{INVALID_HANDLE_VALUE};

    ScopedHandle() = default;
    explicit ScopedHandle(HANDLE handle) : value(handle) {}
    ~ScopedHandle() {
        if (value != INVALID_HANDLE_VALUE && value != nullptr) {
            CloseHandle(value);
        }
    }

    ScopedHandle(const ScopedHandle&) = delete;
    ScopedHandle& operator=(const ScopedHandle&) = delete;

    ScopedHandle(ScopedHandle&& other) noexcept : value(other.value) {
        other.value = INVALID_HANDLE_VALUE;
    }

    ScopedHandle& operator=(ScopedHandle&& other) noexcept {
        if (this != &other) {
            if (value != INVALID_HANDLE_VALUE && value != nullptr) {
                CloseHandle(value);
            }
            value = other.value;
            other.value = INVALID_HANDLE_VALUE;
        }
        return *this;
    }

    [[nodiscard]] bool valid() const {
        return value != INVALID_HANDLE_VALUE && value != nullptr;
    }
};

struct DeviceInfoSet {
    HDEVINFO value{INVALID_HANDLE_VALUE};

    ~DeviceInfoSet() {
        if (value != INVALID_HANDLE_VALUE) {
            SetupDiDestroyDeviceInfoList(value);
        }
    }
};

struct LiquidDevice {
    std::wstring path;
    std::wstring description;
    std::wstring hardwareId;
    int usbId{};
};

bool isElevated() {
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) {
        return false;
    }

    TOKEN_ELEVATION elevation{};
    DWORD returned = 0;
    const bool elevated =
        GetTokenInformation(
            token,
            TokenElevation,
            &elevation,
            sizeof(elevation),
            &returned) &&
        elevation.TokenIsElevated != 0;
    CloseHandle(token);
    return elevated;
}

std::wstring windowsError(DWORD code) {
    wchar_t* message = nullptr;
    const DWORD flags =
        FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
        FORMAT_MESSAGE_IGNORE_INSERTS;
    const DWORD length = FormatMessageW(
        flags, nullptr, code, 0, reinterpret_cast<wchar_t*>(&message), 0, nullptr);

    std::wstring result =
        length != 0 && message != nullptr ? std::wstring(message, length)
                                         : L"Unknown Windows error";
    if (message != nullptr) {
        LocalFree(message);
    }
    while (!result.empty() &&
           (result.back() == L'\r' || result.back() == L'\n' ||
            std::iswspace(result.back()) != 0)) {
        result.pop_back();
    }
    return result;
}

std::wstring getDeviceProperty(
    HDEVINFO infoSet,
    SP_DEVINFO_DATA& device,
    DWORD property) {
    DWORD required = 0;
    DWORD type = 0;
    SetupDiGetDeviceRegistryPropertyW(
        infoSet, &device, property, &type, nullptr, 0, &required);
    if (required == 0) {
        return {};
    }

    std::vector<BYTE> buffer(required);
    if (!SetupDiGetDeviceRegistryPropertyW(
            infoSet,
            &device,
            property,
            &type,
            buffer.data(),
            static_cast<DWORD>(buffer.size()),
            nullptr)) {
        return {};
    }

    return reinterpret_cast<const wchar_t*>(buffer.data());
}

std::wstring lowercase(std::wstring value) {
    std::transform(value.begin(), value.end(), value.begin(), [](wchar_t ch) {
        return static_cast<wchar_t>(std::towlower(ch));
    });
    return value;
}

std::optional<int> parseUsbId(const std::wstring& hardwareId) {
    const std::wstring id = lowercase(hardwareId);
    constexpr wchar_t prefix[] = L"vid_0ab2&pid_040";
    const auto position = id.find(prefix);
    if (position == std::wstring::npos) {
        return std::nullopt;
    }

    const auto digitPosition = position + std::size(prefix) - 1;
    if (digitPosition >= id.size() || id[digitPosition] < L'1' ||
        id[digitPosition] > L'8') {
        return std::nullopt;
    }
    return id[digitPosition] - L'0';
}

std::vector<LiquidDevice> findLiquidDevices() {
    DeviceInfoSet infoSet;
    infoSet.value = SetupDiGetClassDevsW(
        &kLiquidInterfaceGuid,
        nullptr,
        nullptr,
        DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (infoSet.value == INVALID_HANDLE_VALUE) {
        std::wcerr << L"SetupAPI enumeration failed: "
                   << windowsError(GetLastError()) << L"\n";
        return {};
    }

    std::vector<LiquidDevice> devices;
    for (DWORD index = 0;; ++index) {
        SP_DEVICE_INTERFACE_DATA interfaceData{};
        interfaceData.cbSize = sizeof(interfaceData);
        if (!SetupDiEnumDeviceInterfaces(
                infoSet.value,
                nullptr,
                &kLiquidInterfaceGuid,
                index,
                &interfaceData)) {
            if (GetLastError() != ERROR_NO_MORE_ITEMS) {
                std::wcerr << L"Interface enumeration failed: "
                           << windowsError(GetLastError()) << L"\n";
            }
            break;
        }

        DWORD required = 0;
        SetupDiGetDeviceInterfaceDetailW(
            infoSet.value,
            &interfaceData,
            nullptr,
            0,
            &required,
            nullptr);
        if (required == 0) {
            continue;
        }

        std::vector<BYTE> detailBuffer(required);
        auto* detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(
            detailBuffer.data());
        detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);

        SP_DEVINFO_DATA deviceData{};
        deviceData.cbSize = sizeof(deviceData);
        if (!SetupDiGetDeviceInterfaceDetailW(
                infoSet.value,
                &interfaceData,
                detail,
                required,
                nullptr,
                &deviceData)) {
            std::wcerr << L"Could not read an interface path: "
                       << windowsError(GetLastError()) << L"\n";
            continue;
        }

        const std::wstring hardwareId =
            getDeviceProperty(infoSet.value, deviceData, SPDRP_HARDWAREID);
        const auto usbId = parseUsbId(hardwareId);
        if (!usbId.has_value()) {
            continue;
        }

        std::wstring description =
            getDeviceProperty(infoSet.value, deviceData, SPDRP_FRIENDLYNAME);
        if (description.empty()) {
            description =
                getDeviceProperty(infoSet.value, deviceData, SPDRP_DEVICEDESC);
        }

        devices.push_back(
            {detail->DevicePath, description, hardwareId, *usbId});
    }

    return devices;
}

std::wstring legacyRegistryPath(const LiquidDevice& device) {
    std::wstring interfaceKey = device.path;
    if (interfaceKey.starts_with(LR"(\\?\)")) {
        interfaceKey.replace(0, 4, L"##?#");
    }

    return LR"(SYSTEM\CurrentControlSet\Control\DeviceClasses\{4d36e96c-e325-11ce-bfc1-08002be10318}\)" +
           interfaceKey;
}

bool setRegistryString(
    HKEY key,
    const wchar_t* name,
    const std::wstring& value) {
    const auto bytes =
        static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t));
    return RegSetValueExW(
               key,
               name,
               0,
               REG_SZ,
               reinterpret_cast<const BYTE*>(value.c_str()),
               bytes) == ERROR_SUCCESS;
}

bool installLegacyShim(const LiquidDevice& device) {
    // The 2010 GUI (FUN_005073c0 in LiquidControl.exe) reads
    //   <interface>\Control\ReferenceCount (REG_DWORD, non-zero)
    //   <interface>\#\SymbolicLink         (REG_SZ, the \\?\usb#... path)
    // Modern Windows leaves both unset for this driver, so the GUI bails before
    // opening PIPE00/PIPE01. We populate both. RefCount at the root is kept for
    // the dead Windows 9x branch (FUN_005077d0/FUN_005071d0) on the off chance
    // anyone re-runs this on legacy hardware; harmless on NT.
    const std::wstring rootPath = legacyRegistryPath(device);

    HKEY controlKey = nullptr;
    DWORD disposition = 0;
    LSTATUS status = RegCreateKeyExW(
        HKEY_LOCAL_MACHINE,
        (rootPath + L"\\Control").c_str(),
        0,
        nullptr,
        0,
        KEY_SET_VALUE | KEY_WOW64_64KEY,
        nullptr,
        &controlKey,
        &disposition);
    if (status != ERROR_SUCCESS) {
        std::wcerr << L"Could not open the Control subkey: "
                   << windowsError(status) << L"\n";
        return false;
    }
    const DWORD referenceCount = 1;
    status = RegSetValueExW(
        controlKey,
        L"ReferenceCount",
        0,
        REG_DWORD,
        reinterpret_cast<const BYTE*>(&referenceCount),
        sizeof(referenceCount));
    RegCloseKey(controlKey);
    if (status != ERROR_SUCCESS) {
        std::wcerr << L"Could not write ReferenceCount: "
                   << windowsError(status) << L"\n";
        return false;
    }

    HKEY rootKey = nullptr;
    if (RegCreateKeyExW(
            HKEY_LOCAL_MACHINE,
            rootPath.c_str(),
            0,
            nullptr,
            0,
            KEY_SET_VALUE | KEY_WOW64_64KEY,
            nullptr,
            &rootKey,
            &disposition) == ERROR_SUCCESS) {
        const DWORD refCount = 1;
        RegSetValueExW(
            rootKey,
            L"RefCount",
            0,
            REG_DWORD,
            reinterpret_cast<const BYTE*>(&refCount),
            sizeof(refCount));
        RegCloseKey(rootKey);
    }

    HKEY linkKey = nullptr;
    status = RegCreateKeyExW(
        HKEY_LOCAL_MACHINE,
        (rootPath + L"\\#").c_str(),
        0,
        nullptr,
        0,
        KEY_SET_VALUE | KEY_WOW64_64KEY,
        nullptr,
        &linkKey,
        &disposition);
    if (status != ERROR_SUCCESS) {
        std::wcerr << L"Could not open the SymbolicLink subkey: "
                   << windowsError(status) << L"\n";
        return false;
    }
    const bool wroteLink =
        setRegistryString(linkKey, L"SymbolicLink", device.path);
    RegCloseKey(linkKey);
    if (!wroteLink) {
        std::wcerr << L"Could not write SymbolicLink.\n";
        return false;
    }

    std::wcout << L"Installed Liquid Control compatibility values for USB ID "
               << device.usbId << L".\n";
    return true;
}

bool runElevatedInstall() {
    std::vector<wchar_t> path(32768);
    const DWORD length =
        GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    if (length == 0 || length >= path.size()) {
        std::wcerr << L"Could not locate the diagnostic executable.\n";
        return false;
    }

    SHELLEXECUTEINFOW execute{};
    execute.cbSize = sizeof(execute);
    execute.fMask = SEE_MASK_NOCLOSEPROCESS;
    execute.lpVerb = L"runas";
    execute.lpFile = path.data();
    execute.lpParameters = L"--install-shim";
    execute.nShow = SW_SHOWNORMAL;
    if (!ShellExecuteExW(&execute)) {
        std::wcerr << L"Elevation was not completed: "
                   << windowsError(GetLastError()) << L"\n";
        return false;
    }

    WaitForSingleObject(execute.hProcess, INFINITE);
    DWORD exitCode = 1;
    GetExitCodeProcess(execute.hProcess, &exitCode);
    CloseHandle(execute.hProcess);
    return exitCode == 0;
}

bool launchLiquidControl() {
    constexpr wchar_t application[] =
        LR"(C:\Program Files (x86)\LiquidControl\LiquidControl.exe)";
    const auto result = reinterpret_cast<std::intptr_t>(ShellExecuteW(
        nullptr, L"open", application, nullptr, nullptr, SW_SHOWNORMAL));
    if (result <= 32) {
        std::wcerr << L"Could not launch Liquid Control (ShellExecute error "
                   << result << L").\n";
        return false;
    }
    return true;
}

void printDriverState() {
    const SC_HANDLE manager =
        OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (manager == nullptr) {
        std::wcout << L"Driver service: unavailable ("
                   << windowsError(GetLastError()) << L")\n";
        return;
    }

    const SC_HANDLE service =
        OpenServiceW(manager, L"ffLiquid", SERVICE_QUERY_STATUS);
    if (service == nullptr) {
        std::wcout << L"Driver service: not installed\n";
        CloseServiceHandle(manager);
        return;
    }

    SERVICE_STATUS_PROCESS status{};
    DWORD bytesNeeded = 0;
    if (QueryServiceStatusEx(
            service,
            SC_STATUS_PROCESS_INFO,
            reinterpret_cast<BYTE*>(&status),
            sizeof(status),
            &bytesNeeded)) {
        const wchar_t* state = L"unknown";
        if (status.dwCurrentState == SERVICE_RUNNING) {
            state = L"running";
        } else if (status.dwCurrentState == SERVICE_STOPPED) {
            state = L"stopped";
        } else if (status.dwCurrentState == SERVICE_START_PENDING) {
            state = L"starting";
        } else if (status.dwCurrentState == SERVICE_STOP_PENDING) {
            state = L"stopping";
        }
        std::wcout << L"Driver service: installed, " << state << L"\n";
    } else {
        std::wcout << L"Driver service: installed, status unavailable ("
                   << windowsError(GetLastError()) << L")\n";
    }

    CloseServiceHandle(service);
    CloseServiceHandle(manager);
}

bool testDevice(const LiquidDevice& device, bool reset) {
    std::wcout << L"\nLiquid Channel ID " << device.usbId << L"\n"
               << L"  Description: " << device.description << L"\n"
               << L"  Hardware ID: " << device.hardwareId << L"\n"
               << L"  Interface: " << device.path << L"\n";

    ScopedHandle control(CreateFileW(
        device.path.c_str(),
        GENERIC_READ | GENERIC_WRITE,
        0,
        nullptr,
        OPEN_EXISTING,
        0,
        nullptr));
    if (!control.valid()) {
        std::wcout << L"  Control endpoint: FAILED ("
                   << windowsError(GetLastError()) << L")\n";
        return false;
    }
    std::wcout << L"  Control endpoint: OK\n";

    if (reset) {
        DWORD returned = 0;
        if (DeviceIoControl(
                control.value,
                kResetDeviceIoctl,
                nullptr,
                0,
                nullptr,
                0,
                &returned,
                nullptr)) {
            std::wcout << L"  USB reset: OK\n";
        } else {
            std::wcout << L"  USB reset: FAILED ("
                       << windowsError(GetLastError()) << L")\n";
        }
    }

    const std::wstring readPath = device.path + L"\\PIPE00";
    ScopedHandle readPipe(CreateFileW(
        readPath.c_str(),
        GENERIC_READ,
        0,
        nullptr,
        OPEN_EXISTING,
        0,
        nullptr));
    if (!readPipe.valid()) {
        std::wcout << L"  PIPE00 read endpoint: FAILED ("
                   << windowsError(GetLastError()) << L")\n";
    } else {
        std::wcout << L"  PIPE00 read endpoint: OK\n";
    }

    const std::wstring writePath = device.path + L"\\PIPE01";
    ScopedHandle writePipe(CreateFileW(
        writePath.c_str(),
        GENERIC_WRITE,
        0,
        nullptr,
        OPEN_EXISTING,
        0,
        nullptr));
    if (!writePipe.valid()) {
        std::wcout << L"  PIPE01 write endpoint: FAILED ("
                   << windowsError(GetLastError()) << L")\n";
    } else {
        std::wcout << L"  PIPE01 write endpoint: OK\n";
    }

    return readPipe.valid() && writePipe.valid();
}

} // namespace

int wmain(int argc, wchar_t** argv) {
    bool reset = false;
    bool installShim = false;
    bool repairAndLaunch = false;
#if defined(LIQUID_CHANNEL_LAUNCHER)
    repairAndLaunch = argc == 1;
#endif
    for (int index = 1; index < argc; ++index) {
        const std::wstring argument = lowercase(argv[index]);
        reset = reset || argument == L"--reset";
        installShim = installShim || argument == L"--install-shim";
        repairAndLaunch =
            repairAndLaunch || argument == L"--repair-and-launch";
    }

#if defined(_WIN64)
    std::wcout << L"Liquid Channel x64 diagnostic\n";
#else
    std::wcout << L"Liquid Channel x86 diagnostic\n";
#endif
    printDriverState();

    const auto devices = findLiquidDevices();
    if (devices.empty()) {
        std::wcout
            << L"\nNo active Liquid Channel interface was found.\n"
            << L"Power the unit on before connecting USB, connect it directly "
               L"or through a USB 2.0 hub, and verify its Setup > USB ID.\n";
        return 2;
    }

    if ((installShim || repairAndLaunch) && !isElevated()) {
        if (!runElevatedInstall()) {
            return 4;
        }
        return repairAndLaunch && !launchLiquidControl() ? 5 : 0;
    }

    if (installShim || repairAndLaunch) {
        bool installed = true;
        for (const auto& device : devices) {
            installed = installLegacyShim(device) && installed;
        }
        if (!installed) {
            return 4;
        }
        if (repairAndLaunch && !launchLiquidControl()) {
            return 5;
        }
        return 0;
    }

    bool allEndpointsOpened = true;
    for (const auto& device : devices) {
        allEndpointsOpened = testDevice(device, reset) && allEndpointsOpened;
    }

    if (allEndpointsOpened) {
        std::wcout << L"\nResult: Windows and the x64 driver can communicate "
                      L"with the Liquid Channel endpoints.\n";
        return 0;
    }

    std::wcout << L"\nResult: Windows found the unit, but one or more driver "
                  L"endpoints could not be opened.\n";
    return 3;
}
