// SPDX-License-Identifier: GPL-3.0-or-later
//
// sdr4atv-drivers.exe: gives the radios that Windows leaves without a driver the
// one that SDR4ATV needs, WinUSB. It does what Zadig does by hand, with the same
// code for the signature (libwdi): WinUSB itself is a part of Windows; the
// package only says for which devices to use it. Started by the installer of
// SDR4ATV, by the button of the settings, or by hand.
//
//   sdr4atv-drivers.exe [/quiet] [/force] [/list]
//     /quiet  no message at the end (exit code 0 = fine, 2 = failed,
//             3010 = Windows has to restart)
//     /force  also for the radios that have WinUSB already
//     /list   only write down what is connected
//
// What it does is written to %ProgramData%\SDR4ATV\drivers.log.

#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <string>
#include <vector>

#include <windows.h>
extern "C" { // not in all versions of the header
#include <newdev.h>
}
#include <sddl.h>
#include <setupapi.h>
#include <shellapi.h>
#include <shlobj.h>

extern "C" {
// libwdi, pki.c
BOOL CreateCat(LPCSTR catPath, LPCSTR hardwareId, LPCSTR searchDir, LPCSTR* files, DWORD count);
BOOL SelfSignFile(LPCSTR path, LPCSTR certificateSubject);
// what it expects from the rest of libwdi
void wdi_log(int level, const char* function, const char* format, ...);
char* wdi_windows_error_str(uint32_t error);
void GetWindowsVersion(void);
int nWindowsVersion = 0xA0; // 10 or later: signs with SHA-256
}

namespace {

FILE* g_log = nullptr;

void log(const char* format, ...)
{
    if (!g_log)
        return;
    va_list a;
    va_start(a, format);
    vfprintf(g_log, format, a);
    va_end(a);
    fputc('\n', g_log);
    fflush(g_log);
}

std::string narrow(const std::wstring& w)
{
    std::string s(w.size() * 3 + 1, '\0');
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, s.data(), int(s.size()), nullptr, nullptr);
    s.resize(n > 0 ? size_t(n) - 1 : 0);
    return s;
}

// ------------------------------------------------------------------- devices

struct Known {
    uint32_t id; // vendor << 16 | product
    const char* name;
    // generic numbers of the RTL-SDR dongles: also prepared when none is
    // connected, and taken from the television driver that Windows may give them
    bool dongle;
};

const Known kKnown[] = {
    { 0x0bda2832, "RTL-SDR", true },
    { 0x0bda2838, "RTL-SDR", true },
    { 0x1d506089, "HackRF One", false },
    { 0x1d50604b, "HackRF Jawbreaker", false },
    { 0x1d50cc15, "rad1o", false },
    { 0x1d5060a1, "Airspy", false },
    { 0x38af0001, "HydraSDR RFOne", false },
    { 0x16d0132e, "Fobos SDR", false },
};

// Television sticks that librtlsdr can use. They get WinUSB only when they have
// no driver at all: somebody may watch television with them.
const uint32_t kSticks[] = {
    0x04136680, 0x04136f0f, 0x0458707f, 0x0ccd00a9, 0x0ccd00b3, 0x0ccd00b4, 0x0ccd00b5, 0x0ccd00b7, 0x0ccd00b8, 0x0ccd00b9,
    0x0ccd00c0, 0x0ccd00c6, 0x0ccd00d3, 0x0ccd00d7, 0x0ccd00e0, 0x15545020, 0x15f40131, 0x15f40133, 0x185b0620, 0x185b0650,
    0x185b0680, 0x1b80d393, 0x1b80d394, 0x1b80d395, 0x1b80d397, 0x1b80d398, 0x1b80d39d, 0x1b80d3a4, 0x1b80d3a8, 0x1b80d3af,
    0x1b80d3b0, 0x1d191101, 0x1d191102, 0x1d191103, 0x1d191104, 0x1f4da803, 0x1f4db803, 0x1f4dc803, 0x1f4dd286, 0x1f4dd803,
};

const Known* known(uint32_t id)
{
    for (const Known& k : kKnown)
        if (k.id == id)
            return &k;
    static Known stick{ 0, "RTL2832U", false };
    for (uint32_t s : kSticks)
        if (s == id)
            return &stick;
    return nullptr;
}

struct Device {
    const Known* kind;
    std::wstring hardwareId; // USB\VID_xxxx&PID_xxxx, with &MI_00 for one of several interfaces
    std::wstring service;    // of its driver; empty: none
    bool ready() const
    {
        for (const wchar_t* s : { L"WinUSB", L"libusbK", L"libusb0" })
            if (_wcsicmp(service.c_str(), s) == 0)
                return true;
        return false;
    }
};

std::vector<wchar_t> property(HDEVINFO set, SP_DEVINFO_DATA& d, DWORD which)
{
    DWORD size = 0;
    SetupDiGetDeviceRegistryPropertyW(set, &d, which, nullptr, nullptr, 0, &size);
    std::vector<wchar_t> v(size / sizeof(wchar_t) + 2, L'\0');
    if (!size || !SetupDiGetDeviceRegistryPropertyW(set, &d, which, nullptr, reinterpret_cast<BYTE*>(v.data()), size, nullptr))
        return { L'\0', L'\0' };
    return v;
}

std::vector<Device> connected()
{
    std::vector<Device> out;
    HDEVINFO set = SetupDiGetClassDevsW(nullptr, L"USB", nullptr, DIGCF_PRESENT | DIGCF_ALLCLASSES);
    if (set == INVALID_HANDLE_VALUE)
        return out;
    SP_DEVINFO_DATA d{};
    d.cbSize = sizeof(d);
    for (DWORD i = 0; SetupDiEnumDeviceInfo(set, i, &d); i++) {
        const auto ids = property(set, d, SPDRP_HARDWAREID);
        for (const wchar_t* id = ids.data(); *id; id += wcslen(id) + 1) {
            unsigned vendor = 0, product = 0, interface_ = 0;
            if (wcsstr(id, L"&REV_") || swscanf(id, L"USB\\VID_%4x&PID_%4x", &vendor, &product) != 2)
                continue;
            const wchar_t* mi = wcsstr(id, L"&MI_");
            if (mi && (swscanf(mi, L"&MI_%2x", &interface_) != 1 || interface_ != 0))
                break;
            const Known* k = known(vendor << 16 | product);
            if (!k)
                break;
            Device x{ k, id, property(set, d, SPDRP_SERVICE).data() };
            // the parent of the interfaces keeps the driver of Windows
            if (_wcsicmp(x.service.c_str(), L"usbccgp") != 0)
                out.push_back(x);
            break;
        }
    }
    SetupDiDestroyDeviceInfoList(set);
    return out;
}

// -------------------------------------------------------------------- package

const char kInfHead[] =
    "; Written by SDR4ATV: WinUSB, the driver of Windows, for software-defined radios\r\n"
    "[Version]\r\n"
    "Signature   = \"$Windows NT$\"\r\n"
    "Class       = USBDevice\r\n"
    "ClassGuid   = {88BAE032-5A81-49F0-BC3D-A4FF138216D6}\r\n"
    "Provider    = %Provider%\r\n"
    "CatalogFile = sdr4atv-winusb.cat\r\n"
    "DriverVer   = 12/29/2026,1.0.0.0\r\n"
    "\r\n"
    "[Manufacturer]\r\n"
    "%Provider% = Radios,NTamd64,NTarm64\r\n";

const char kInfTail[] =
    "\r\n"
    "[USB_Install]\r\n"
    "Include = winusb.inf\r\n"
    "Needs   = WINUSB.NT\r\n"
    "\r\n"
    "[USB_Install.Services]\r\n"
    "Include = winusb.inf\r\n"
    "Needs   = WINUSB.NT.Services\r\n"
    "\r\n"
    "[USB_Install.HW]\r\n"
    "AddReg = Interface_AddReg\r\n"
    "\r\n"
    "[USB_Install.Wdf]\r\n"
    "KmdfService = WINUSB, WinUsb_Install\r\n"
    "\r\n"
    "[WinUsb_Install]\r\n"
    "KmdfLibraryVersion = 1.11\r\n"
    "\r\n"
    "[Interface_AddReg]\r\n"
    "HKR,,DeviceInterfaceGUIDs,0x10000,\"{65659F3D-5C52-4E47-8B33-6BF5612894B3}\"\r\n"
    "\r\n"
    "[Strings]\r\n"
    "Provider = \"SDR4ATV\"\r\n";

struct Entry {
    std::string name, hardwareId;
};

std::string inf(const std::vector<Entry>& entries)
{
    std::string s = kInfHead;
    for (const char* arch : { "NTamd64", "NTarm64" }) {
        s += std::string("\r\n[Radios.") + arch + "]\r\n";
        for (const Entry& e : entries)
            s += "\"" + e.name + "\" = USB_Install," + e.hardwareId + "\r\n";
    }
    return s + kInfTail;
}

// A folder where nobody but the administrators can replace the files
std::wstring workFolder()
{
    wchar_t windows[MAX_PATH] = {};
    GetWindowsDirectoryW(windows, MAX_PATH);
    const std::wstring dir = std::wstring(windows) + L"\\Temp\\sdr4atv-" + std::to_wstring(GetCurrentProcessId()) + L"-" +
                             std::to_wstring(GetTickCount64());
    SECURITY_ATTRIBUTES sa{ sizeof(sa), nullptr, FALSE };
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(L"D:P(A;OICI;FA;;;BA)(A;OICI;FA;;;SY)", SDDL_REVISION_1,
                                                              &sa.lpSecurityDescriptor, nullptr))
        return {};
    const BOOL made = CreateDirectoryW(dir.c_str(), &sa);
    LocalFree(sa.lpSecurityDescriptor);
    return made ? dir : std::wstring();
}

DWORD failed(const char* what)
{
    const DWORD e = GetLastError();
    log("%s: error 0x%08lx %s", what, e, wdi_windows_error_str(e));
    return e ? e : ERROR_GEN_FAILURE;
}

// 0, or the error of Windows
DWORD install(const std::vector<Entry>& entries, const std::vector<Device>& now, bool& restart)
{
    const std::wstring dir = workFolder();
    if (dir.empty())
        return failed("work folder");
    const std::wstring infPath = dir + L"\\sdr4atv-winusb.inf", catPath = dir + L"\\sdr4atv-winusb.cat";
    DWORD error = 0;
    const std::string text = inf(entries);
    if (FILE* f = _wfopen(infPath.c_str(), L"wb")) {
        fwrite(text.data(), 1, text.size(), f);
        fclose(f);
    } else {
        error = failed("sdr4atv-winusb.inf");
    }
    const char* files[] = { "sdr4atv-winusb.inf" };
    if (!error && !CreateCat(narrow(catPath).c_str(), entries.front().hardwareId.c_str() + 4, narrow(dir).c_str(), files, 1))
        error = failed("catalogue");
    // The certificate is made here for this one file, and its private key is
    // deleted at once: it cannot sign anything else.
    if (!error && !SelfSignFile(narrow(catPath).c_str(), "CN=SDR4ATV WinUSB package (made on this computer)"))
        error = failed("signature");
    // for the radios to come...
    wchar_t stored[MAX_PATH] = {};
    if (!error && !SetupCopyOEMInfW(infPath.c_str(), dir.c_str(), SPOST_PATH, 0, stored, MAX_PATH, nullptr, nullptr))
        error = failed("driver store");
    if (!error)
        log("package stored as %s", narrow(stored).c_str());
    // ... and for those that are connected
    for (const Device& d : now) {
        if (error)
            break;
        bool wanted = false;
        for (const Entry& e : entries)
            wanted = wanted || _stricmp(e.hardwareId.c_str(), narrow(d.hardwareId).c_str()) == 0;
        if (!wanted)
            continue;
        BOOL reboot = FALSE;
        if (UpdateDriverForPlugAndPlayDevicesW(nullptr, d.hardwareId.c_str(), infPath.c_str(), INSTALLFLAG_FORCE, &reboot))
            log("%s: WinUSB installed", narrow(d.hardwareId).c_str());
        else
            error = failed(narrow(d.hardwareId).c_str());
        restart = restart || reboot;
    }
    DeleteFileW(infPath.c_str());
    DeleteFileW(catPath.c_str());
    RemoveDirectoryW(dir.c_str());
    return error;
}

// ------------------------------------------------------------------- messages

bool french() { return PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_FRENCH; }

// Starts again with the rights of the administrator, which Windows asks the user
// for. Returns the exit code of that one.
int elevated(const std::wstring& options)
{
    wchar_t self[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    SHELLEXECUTEINFOW x{};
    x.cbSize = sizeof(x);
    x.fMask = SEE_MASK_NOCLOSEPROCESS;
    x.lpVerb = L"runas";
    x.lpFile = self;
    x.lpParameters = options.c_str();
    x.nShow = SW_SHOWNORMAL;
    if (!ShellExecuteExW(&x) || !x.hProcess)
        return 2; // the user said no
    WaitForSingleObject(x.hProcess, INFINITE);
    DWORD code = 2;
    GetExitCodeProcess(x.hProcess, &code);
    CloseHandle(x.hProcess);
    return int(code);
}

void say(const std::wstring& en, const std::wstring& fr, UINT icon)
{
    MessageBoxW(nullptr, (french() ? fr : en).c_str(), L"SDR4ATV", MB_OK | MB_SETFOREGROUND | icon);
}

} // namespace

void wdi_log(int, const char*, const char* format, ...)
{
    if (!g_log)
        return;
    va_list a;
    va_start(a, format);
    vfprintf(g_log, format, a);
    va_end(a);
    fputc('\n', g_log);
    fflush(g_log);
}

void GetWindowsVersion(void) {}

char* wdi_windows_error_str(uint32_t error)
{
    static char text[256];
    text[0] = '\0';
    FormatMessageA(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, error, 0, text, sizeof(text), nullptr);
    text[strcspn(text, "\r\n")] = '\0';
    return text;
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR commandLine, int)
{
    const std::wstring options = commandLine ? commandLine : L"";
    const auto has = [&](const wchar_t* o) { return options.find(o) != std::wstring::npos; };
    const bool quiet = has(L"/quiet"), force = has(L"/force"), list = has(L"/list");
    if (!IsUserAnAdmin() && !list && !has(L"/elevated")) // never twice
        return elevated(options + L" /elevated");

    wchar_t folder[MAX_PATH] = {};
    ExpandEnvironmentStringsW(L"%ProgramData%\\SDR4ATV", folder, MAX_PATH);
    CreateDirectoryW(folder, nullptr);
    const std::wstring logPath = std::wstring(folder) + L"\\drivers.log";
    g_log = _wfopen(logPath.c_str(), L"w");

    const std::vector<Device> now = connected();
    std::vector<Entry> entries;
    const auto add = [&](const char* name, const std::string& id) {
        for (const Entry& e : entries)
            if (_stricmp(e.hardwareId.c_str(), id.c_str()) == 0)
                return;
        entries.push_back({ name, id });
    };
    bool dongleReady = false;
    for (const Device& d : now) {
        log("connected: %s, %s, driver: %s", d.kind->name, narrow(d.hardwareId).c_str(),
            d.service.empty() ? "none" : narrow(d.service).c_str());
        dongleReady = dongleReady || (d.kind->dongle && d.ready());
        if (force || (!d.ready() && (d.service.empty() || d.kind->dongle)))
            add(d.kind->name, narrow(d.hardwareId));
    }
    if (now.empty())
        log("connected: none of the radios that need WinUSB");
    // For the RTL-SDR that comes later. One that works already has a package.
    // The Fobos asks Windows for nothing either, and is the only one with its numbers.
    if (!dongleReady || force) {
        for (const Known& k : kKnown)
            if (k.dongle) {
                char id[40];
                snprintf(id, sizeof(id), "USB\\VID_%04X&PID_%04X&MI_00", unsigned(k.id >> 16), unsigned(k.id & 0xffff));
                add(k.name, id);
            }
        add("Fobos SDR", "USB\\VID_16D0&PID_132E");
    }

    if (list || entries.empty()) {
        log("nothing to install");
        if (!quiet)
            say(L"Nothing to install: the radios that are connected have their driver.\n\n" + logPath,
                L"Rien \u00e0 installer : les radios branch\u00e9es ont leur pilote.\n\n" + logPath, MB_ICONINFORMATION);
        return 0;
    }
    bool restart = false;
    DWORD error = install(entries, now, restart);
    if (!error)
        for (const Device& d : connected()) {
            log("now: %s, driver: %s", narrow(d.hardwareId).c_str(), d.service.empty() ? "none" : narrow(d.service).c_str());
            if (!d.ready() && d.kind->dongle)
                restart = true;
        }
    log(error ? "failed" : restart ? "done, Windows has to restart" : "done");
    if (!quiet) {
        if (error)
            say(L"The driver could not be installed (" + std::to_wstring(error) + L").\n\nDetails: " + logPath,
                L"Le pilote n'a pas pu \u00eatre install\u00e9 (" + std::to_wstring(error) + L").\n\nD\u00e9tails : " + logPath, MB_ICONERROR);
        else if (restart)
            say(L"The driver is installed. Unplug the radio and plug it in again; if it is still not found, restart Windows.",
                L"Le pilote est install\u00e9. D\u00e9branchez la radio et rebranchez-la ; si elle reste introuvable, red\u00e9marrez Windows.",
                MB_ICONINFORMATION);
        else
            say(L"The driver is installed: plug in the radio, or use it now if it is connected.",
                L"Le pilote est install\u00e9 : branchez la radio, ou utilisez-la d\u00e8s maintenant si elle est branch\u00e9e.",
                MB_ICONINFORMATION);
    }
    return error ? 2 : restart ? 3010 : 0;
}
