#define NOMINMAX
#include <iostream>
#include <vector>
#include <string>
#include <fstream>
#include <sstream>
#include <cmath>
#include <thread>
#include <chrono>
#include <algorithm>
#include <cctype>
#include <map>
#include <conio.h>
#include <windows.h>
#include <tlhelp32.h>
#include <wininet.h>

#pragma comment(lib, "wininet.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "user32.lib")

struct Vec3 { float x, y, z; };
struct Color { uint8_t r, g, b; };
struct Voxel { Vec3 pos; Color col; };
struct OSInfo { std::string prettyName; std::string logoName; };

Vec3 rotate(Vec3 p, float ax, float ay, float az) {
    float cy = cos(ay), sy = sin(ay);
    float x1 = p.x * cy + p.z * sy;
    float z1 = -p.x * sy + p.z * cy;
    float cx = cos(ax), sx = sin(ax);
    float y2 = p.y * cx - z1 * sx;
    float z2 = p.y * sx + z1 * cx;
    float cz = cos(az), sz = sin(az);
    return { x1 * cz - y2 * sz, x1 * sz + y2 * cz, z2 };
}

std::string trimStr(const std::string& s) {
    size_t first = s.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return "";
    size_t last = s.find_last_not_of(" \t\r\n");
    return s.substr(first, last - first + 1);
}

OSInfo detectWindowsVersion() {
    typedef LONG(WINAPI* RtlGetVersionPtr)(PRTL_OSVERSIONINFOW);
    HMODULE hMod = GetModuleHandleW(L"ntdll.dll");
    if (hMod) {
        auto fxPtr = (RtlGetVersionPtr)GetProcAddress(hMod, "RtlGetVersion");
        if (fxPtr != nullptr) {
            RTL_OSVERSIONINFOW rovi = { 0 };
            rovi.dwOSVersionInfoSize = sizeof(rovi);
            if (fxPtr(&rovi) == 0) {
                if (rovi.dwMajorVersion == 10 && rovi.dwBuildNumber >= 22000)
                    return { "Windows 11 x64 (Build " + std::to_string(rovi.dwBuildNumber) + ")", "windows_11" };
                else if (rovi.dwMajorVersion == 10)
                    return { "Windows 10 x64 (Build " + std::to_string(rovi.dwBuildNumber) + ")", "windows" };
            }
        }
    }
    return { "Windows x64", "windows_11" };
}

std::string getCPUName() {
    HKEY hKey;
    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, "HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        char cpuName[256] = { 0 };
        DWORD size = sizeof(cpuName);
        if (RegQueryValueExA(hKey, "ProcessorNameString", NULL, NULL, (LPBYTE)cpuName, &size) == ERROR_SUCCESS) {
            RegCloseKey(hKey);
            return trimStr(std::string(cpuName));
        }
        RegCloseKey(hKey);
    }
    return "Unknown x64 CPU";
}

std::string getGPUName() {
    DISPLAY_DEVICEA dd = { 0 };
    dd.cb = sizeof(dd);
    for (DWORD i = 0; EnumDisplayDevicesA(NULL, i, &dd, 0); ++i) {
        if ((dd.StateFlags & DISPLAY_DEVICE_ACTIVE) && !(dd.StateFlags & DISPLAY_DEVICE_MIRRORING_DRIVER)) {
            std::string gpu = trimStr(dd.DeviceString);
            if (!gpu.empty()) return gpu;
        }
    }
    return "Integrated / Virtual GPU";
}

std::string getKernelVersion() {
    HKEY hKey;
    std::string build = "26300", ubr = "0";
    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, "SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        char buf[128] = { 0 };
        DWORD sz = sizeof(buf);
        if (RegQueryValueExA(hKey, "CurrentBuildNumber", NULL, NULL, (LPBYTE)buf, &sz) == ERROR_SUCCESS) build = buf;
        DWORD ubrVal = 0;
        sz = sizeof(ubrVal);
        if (RegQueryValueExA(hKey, "UBR", NULL, NULL, (LPBYTE)&ubrVal, &sz) == ERROR_SUCCESS) ubr = std::to_string(ubrVal);
        RegCloseKey(hKey);
    }
    return "WIN32_NT 10.0." + build + "." + ubr + " (x86_64)";
}

std::string getParentShell() {
    DWORD pid = GetCurrentProcessId(), ppid = 0;
    HANDLE hSnap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (hSnap != INVALID_HANDLE_VALUE) {
        PROCESSENTRY32 pe = { 0 };
        pe.dwSize = sizeof(pe);
        if (Process32First(hSnap, &pe)) {
            do {
                if (pe.th32ProcessID == pid) { ppid = pe.th32ParentProcessID; break; }
            } while (Process32Next(hSnap, &pe));
        }
        if (ppid != 0 && Process32First(hSnap, &pe)) {
            do {
                if (pe.th32ProcessID == ppid) {
                    std::wstring ws(pe.szExeFile);
                    std::string exe(ws.begin(), ws.end());
                    CloseHandle(hSnap);
                    if (exe == "pwsh.exe") return "PowerShell 7 (pwsh)";
                    if (exe == "powershell.exe") return "Windows PowerShell 5.1";
                    if (exe == "cmd.exe") return "Command Prompt (cmd.exe)";
                    if (exe == "devenv.exe") return "Visual Studio Debug Host";
                    return exe;
                }
            } while (Process32Next(hSnap, &pe));
        }
        CloseHandle(hSnap);
    }
    return "Unknown Shell";
}

std::string getTerminalName() {
    char buf[256] = { 0 };
    if (GetEnvironmentVariableA("WT_SESSION", buf, sizeof(buf)) > 0) return "Windows Terminal";
    if (GetEnvironmentVariableA("TERM_PROGRAM", buf, sizeof(buf)) > 0) return std::string(buf);
    if (GetEnvironmentVariableA("ALACRITTY_WINDOW_ID", buf, sizeof(buf)) > 0) return "Alacritty";
    if (GetEnvironmentVariableA("WEZTERM_EXECUTABLE", buf, sizeof(buf)) > 0) return "WezTerm";
    return "Windows Console Host (conhost)";
}

std::string getDiskInfo() {
    ULARGE_INTEGER freeBytes, totalBytes, totalFree;
    if (GetDiskFreeSpaceExA("C:\\", &freeBytes, &totalBytes, &totalFree)) {
        uint64_t totalGB = totalBytes.QuadPart / (1024ULL * 1024ULL * 1024ULL);
        uint64_t usedGB = (totalBytes.QuadPart - totalFree.QuadPart) / (1024ULL * 1024ULL * 1024ULL);
        int pct = totalGB > 0 ? (int)((usedGB * 100) / totalGB) : 0;
        return std::to_string(usedGB) + " GiB / " + std::to_string(totalGB) + " GiB (" + std::to_string(pct) + "%) - NTFS";
    }
    return "N/A";
}

std::vector<struct Color> getPaletteForLogo(const std::string& logoName) {
    static const std::map<std::string, std::vector<struct Color>> customPalettes = {
        {"windows_11",  {{0, 120, 212}, {0, 164, 239}, {80, 200, 255}, {0, 90, 180}}},
        {"windows",     {{242, 80, 34}, {127, 186, 0}, {0, 164, 239}, {255, 185, 0}}},
        {"macos",       {{225, 225, 230}, {175, 180, 190}, {135, 140, 150}}},
        {"arch",        {{23, 147, 209}, {60, 180, 240}, {20, 110, 170}}},
        {"endeavouros", {{127, 63, 191}, {255, 127, 127}, {63, 127, 255}}},
        {"crux", {{30, 75, 165}, {245, 195, 40}, {235, 235, 240}}},
        {"manjaro",     {{53, 191, 92}, {90, 225, 125}, {35, 145, 65}}},
        {"artix",       {{16, 160, 204}, {60, 195, 235}, {15, 115, 150}}},
        {"cachyos",     {{0, 204, 170}, {60, 235, 200}, {0, 145, 120}}},
        {"rhel",      {{238, 0, 0}, {255, 65, 65}, {175, 0, 0}}},
        {"centos",      {{147, 34, 121}, {239, 167, 36}, {38, 37, 119}, {156, 180, 38}}},
        {"rocky",       {{16, 185, 129}, {52, 211, 153}, {5, 150, 105}}},
        {"almalinux",   {{255, 70, 70}, {255, 180, 0}, {0, 160, 230}, {120, 200, 60}}},
        {"fedora",      {{60, 110, 180}, {100, 155, 230}, {40, 80, 140}}},
        {"opensuse",    {{115, 186, 37}, {155, 220, 75}, {80, 140, 20}}},
        {"debian",      {{215, 10, 83}, {245, 50, 110}, {160, 10, 60}}},
        {"ubuntu",      {{233, 84, 32}, {255, 130, 60}, {180, 50, 20}}},
        {"linuxmint",   {{135, 207, 62}, {170, 230, 100}, {95, 160, 40}}},
        {"pop",         {{72, 185, 199}, {250, 164, 26}, {45, 140, 155}}},
        {"kali",        {{54, 123, 240}, {90, 160, 255}, {30, 80, 180}}},
        {"gentoo",      {{84, 72, 122}, {135, 115, 190}, {60, 50, 95}}},
        {"void",        {{71, 128, 97}, {110, 175, 140}, {45, 90, 65}}},
        {"alpine",      {{13, 89, 127}, {50, 140, 185}, {10, 60, 90}}},
        {"nixos",       {{82, 119, 195}, {126, 186, 228}, {65, 95, 160}}},
        {"slackware",   {{95, 115, 185}, {140, 160, 225}, {65, 80, 140}}},
        {"freebsd",     {{171, 43, 40}, {225, 75, 70}, {130, 25, 25}}}
    };
    auto it = customPalettes.find(logoName);
    if (it != customPalettes.end()) return it->second;
    return {{0, 164, 239}, {0, 210, 255}, {127, 186, 0}, {255, 185, 0}, {242, 80, 34}, {180, 100, 255}};
}

std::string getPrettyLogoTitle(const std::string& id) {
    static const std::map<std::string, std::string> names = {
        {"windows_11", "Windows 11"}, {"windows", "Windows 8/10"}, {"macos", "macOS"},
        {"arch", "Arch Linux"}, {"endeavouros", "EndeavourOS"}, {"crux", "CRUX Linux"},
        {"manjaro", "Manjaro"}, {"artix", "Artix Linux"}, {"cachyos", "CachyOS"},
        {"rhel", "Red Hat Enterprise Linux"}, {"centos", "CentOS"}, {"rocky", "Rocky Linux"},
        {"almalinux", "AlmaLinux"}, {"fedora", "Fedora Linux"}, {"opensuse", "openSUSE"},
        {"debian", "Debian GNU/Linux"}, {"ubuntu", "Ubuntu"}, {"linuxmint", "Linux Mint"},
        {"pop", "Pop!_OS"}, {"kali", "Kali Linux"}, {"gentoo", "Gentoo Linux"},
        {"void", "Void Linux"}, {"alpine", "Alpine Linux"}, {"nixos", "NixOS"},
        {"slackware", "Slackware"}, {"freebsd", "FreeBSD"}
    };
    auto it = names.find(id);
    return (it != names.end()) ? it->second : id;
}
std::string getCachePath(const std::string& logoName) {
    char tempPath[MAX_PATH] = { 0 };
    GetTempPathA(MAX_PATH, tempPath);
    return std::string(tempPath) + "larpfetch_" + logoName + ".txt";
}

std::string getLogoData(const std::string& logoName, std::string& sourceLabel) {
    if (logoName.empty()) return "";
    std::string cacheFile = getCachePath(logoName);
    std::ifstream inCache(cacheFile);
    if (inCache.is_open()) {
        std::stringstream buffer;
        buffer << inCache.rdbuf();
        std::string cached = buffer.str();
        if (!cached.empty()) {
            sourceLabel = "\x1b[36m[Cache]\x1b[0m";
            return cached;
        }
    }
    char firstChar = (char)std::tolower((unsigned char)logoName.at(0));
    std::string folder(1, firstChar);
    std::string host = "https://" + std::string("raw.") + "githubusercontent.com";
    std::string fullUrl = host + "/fastfetch-cli/fastfetch/dev/src/logo/ascii/" + folder + "/" + logoName + ".txt";

    HINTERNET hInternet = InternetOpenA("LarpFetch/1.0", INTERNET_OPEN_TYPE_PRECONFIG, NULL, NULL, 0);
    if (!hInternet) return "";
    HINTERNET hConnect = InternetOpenUrlA(hInternet, fullUrl.c_str(), NULL, 0, INTERNET_FLAG_RELOAD | INTERNET_FLAG_SECURE, 0);
    if (!hConnect) { InternetCloseHandle(hInternet); return ""; }

    DWORD statusCode = 0, statusSize = sizeof(statusCode);
    HttpQueryInfoA(hConnect, HTTP_QUERY_STATUS_CODE | HTTP_QUERY_FLAG_NUMBER, &statusCode, &statusSize, NULL);

    std::string result;
    if (statusCode == 200) {
        char buffer[4096] = { 0 };
        DWORD bytesRead = 0;
        while (InternetReadFile(hConnect, buffer, sizeof(buffer), &bytesRead) && bytesRead > 0) {
            result.append(buffer, bytesRead);
        }
        if (!result.empty()) {
            std::ofstream outCache(cacheFile);
            outCache << result;
            sourceLabel = "\x1b[32m[GitHub]\x1b[0m";
        }
    }
    InternetCloseHandle(hConnect);
    InternetCloseHandle(hInternet);
    return result;
}

std::vector<struct Voxel> buildVoxelsFromFastfetch(const std::string& rawData, const std::string& logoName) {
    std::vector<std::string> lines;
    std::stringstream ss(rawData);
    std::string line;
    if (!rawData.empty()) {
        while (std::getline(ss, line)) {
            if (!line.empty() && line.at(0) == '#') continue;
            lines.push_back(line);
        }
    }
    else {
        lines = {
            "$1██████████  $2██████████",
            "$1██████████  $2██████████",
            "",
            "$3██████████  $4██████████",
            "$3██████████  $4██████████"
        };
    }

    auto palette = getPaletteForLogo(logoName);
    std::vector<std::vector<std::pair<unsigned char, struct Color>>> grid;
    size_t maxW = 0;

    for (const auto& rawLine : lines) {
        std::vector<std::pair<unsigned char, struct Color>> row;
        Color currentCol = palette.at(0);
        for (size_t i = 0; i < rawLine.size(); ) {
            if (rawLine.at(i) == '$' && i + 1 < rawLine.size() && std::isdigit((unsigned char)rawLine.at(i + 1))) {
                int idx = (rawLine.at(i + 1) - '1') % (int)palette.size();
                if (idx >= 0) currentCol = palette.at(idx);
                i += 2;
                continue;
            }
            unsigned char c = rawLine.at(i);
            size_t charLen = 1;
            if ((c & 0xE0) == 0xC0) charLen = 2;
            else if ((c & 0xF0) == 0xE0) charLen = 3;
            else if ((c & 0xF8) == 0xF0) charLen = 4;
            if (c == ' ' || c == '\r' || c == '\n' || c == '\t') row.push_back({ 0,{ 0, 0, 0 } });
            else row.push_back({ 1, currentCol });
            i += charLen;
        }
        maxW = std::max(maxW, row.size());
        grid.push_back(row);
    }
    std::vector<struct Voxel> voxels;
    float h = (float)grid.size();
    float w = (float)maxW;
    if (w == 0 || h == 0) return voxels;
    float aspectX = 0.54f;
    float scale = 2.45f / std::max(w * aspectX, h);
    auto isFilled = [&](int yy, int xx) -> unsigned char {
        if (yy < 0 || yy >= (int)grid.size()) return 0;
        if (xx < 0 || xx >= (int)grid.at(yy).size()) return 0;
        return grid.at(yy).at(xx).first;
        };
    for (size_t y = 0; y < grid.size(); ++y) {
        for (size_t x = 0; x < grid.at(y).size(); ++x) {
            if (!grid.at(y).at(x).first) continue;
            unsigned char isEdge = !isFilled((int)y - 1, (int)x) || !isFilled((int)y + 1, (int)x) ||
                !isFilled((int)y, (int)x - 1) || !isFilled((int)y, (int)x + 1);
            float gradY = 1.0f - ((float)y / h) * 0.18f;
            Color baseC = grid.at(y).at(x).second;
            for (float sy = -0.33f; sy <= 0.34f; sy += 0.33f) {
                for (float sx = -0.33f; sx <= 0.34f; sx += 0.33f) {
                    for (int z = -2; z <= 2; ++z) {
                        float depthShade = (std::abs(z) == 2) ? 1.0f : 0.42f;
                        if (isEdge && std::abs(z) == 2) depthShade = 1.12f;
                        Color c = {
                        (uint8_t)std::min(255.0f, baseC.r * gradY * depthShade),
                        (uint8_t)std::min(255.0f, baseC.g * gradY * depthShade),
                        (uint8_t)std::min(255.0f, baseC.b * gradY * depthShade)
                        };
                        voxels.push_back({
                        { ((x + sx) - w / 2.0f) * scale * aspectX,
                        ((y + sy) - h / 2.0f) * scale,
                        z * scale * 0.32f },
                        c
                            });
                    }
                }
            }
        }
    }
    return voxels;
}
std::vector<std::string> fetchAllFastfetchLogos(const std::string& defaultLogo) {
    char tempPath[MAX_PATH] = { 0 };
    GetTempPathA(MAX_PATH, tempPath);
    std::string indexCache = std::string(tempPath) + "larpfetch_all_logos_v1.txt";

    std::vector<std::string> list;
    std::ifstream inFile(indexCache);
    if (inFile.is_open()) {
        std::string line;
        while (std::getline(inFile, line)) {
            if (!line.empty()) list.push_back(line);
        }
    }

    if (list.size() < 50) {
        list.clear();
        std::string apiUrl = std::string("https://") + "api." + "github" + ".com/repos/" + "fastfetch-cli/fastfetch/git/trees/dev?recursive=1";
        HINTERNET hInternet = InternetOpenA("LarpFetch/1.0", INTERNET_OPEN_TYPE_PRECONFIG, NULL, NULL, 0);
        if (hInternet) {
            HINTERNET hConnect = InternetOpenUrlA(hInternet, apiUrl.c_str(), NULL, 0, INTERNET_FLAG_RELOAD | INTERNET_FLAG_SECURE, 0);
            if (hConnect) {
                std::string json;
                char buf[8192];
                DWORD bytesRead = 0;
                while (InternetReadFile(hConnect, buf, sizeof(buf), &bytesRead) && bytesRead > 0) {
                    json.append(buf, bytesRead);
                }
                InternetCloseHandle(hConnect);

                // Ищем все пути вида "src/logo/ascii/x/name.txt"
                std::string prefix = "src/logo/ascii/";
                size_t pos = 0;
                while ((pos = json.find(prefix, pos)) != std::string::npos) {
                    pos += prefix.size();
                    size_t endQuote = json.find('"', pos);
                    if (endQuote != std::string::npos) {
                        std::string sub = json.substr(pos, endQuote - pos); // "a/arch.txt"
                        size_t slash = sub.find('/');
                        size_t ext = sub.rfind(".txt");
                        if (slash != std::string::npos && ext != std::string::npos && ext > slash + 1) {
                            std::string name = sub.substr(slash + 1, ext - (slash + 1));
                            // Отсекаем мелкие дубликаты _small, чтобы оставить ~250+ полноценных лого
                            if (name.find("_small") == std::string::npos) {
                                list.push_back(name);
                            }
                        }
                    }
                }
            }
            InternetCloseHandle(hInternet);
        }

        if (list.size() > 50) {
            std::ofstream outFile(indexCache);
            for (const auto& item : list) outFile << item << "\n";
        }
    }

    // Гарантированно ставим текущую ОС первой, а следом популярные + derive
    std::vector<std::string> priority = {
        defaultLogo, "trispike", "derive", "rhel", "arch", "void", "gentoo", "slackware",
        "netbsd", "openbsd", "freebsd", "dragonfly", "macos", "linuxmint",
        "pop", "rocky", "almalinux", "debian", "ubuntu", "fedora", "nixos", "crux"
    };

    std::vector<std::string> finalPresets;
    for (const auto& p : priority) {
        if (std::find(finalPresets.begin(), finalPresets.end(), p) == finalPresets.end()) {
            finalPresets.push_back(p);
        }
    }
    for (const auto& item : list) {
        if (std::find(finalPresets.begin(), finalPresets.end(), item) == finalPresets.end()) {
            finalPresets.push_back(item);
        }
    }
    return finalPresets;
}
std::vector<std::string> getSystemInfo(const OSInfo& osInfo, const std::string& cpuName, const std::string& activeLogo, int currentIdx, int totalPresets, const std::string& sourceLabel, unsigned char paused) {
    static const std::string gpuName = getGPUName();
    static const std::string kernelVer = getKernelVersion();
    static const std::string shellName = getParentShell();
    static const std::string termName = getTerminalName();
    static const std::string diskInfo = getDiskInfo();
    char compName[MAX_COMPUTERNAME_LENGTH + 1] = { 0 };
    DWORD size = sizeof(compName);
    GetComputerNameA(compName, &size);
    char userName[256] = { 0 };
    DWORD uSize = sizeof(userName);
    GetUserNameA(userName, &uSize);
    SYSTEM_INFO sysInfo;
    GetSystemInfo(&sysInfo);
    MEMORYSTATUSEX memInfo = { 0 };
    memInfo.dwLength = sizeof(MEMORYSTATUSEX);
    GlobalMemoryStatusEx(&memInfo);
    DWORDLONG totalRAM = memInfo.ullTotalPhys / (1024 * 1024);
    DWORDLONG usedRAM = (memInfo.ullTotalPhys - memInfo.ullAvailPhys) / (1024 * 1024);
    ULONGLONG uptimeSec = GetTickCount64() / 1000;
    int resX = GetSystemMetrics(SM_CXSCREEN);
    int resY = GetSystemMetrics(SM_CYSCREEN);
    return {
    "\x1b[1;36m" + std::string(userName) + "@" + std::string(compName) + "\x1b[0m",
    "\x1b[90m----------------------------------------------\x1b[0m",
    "\x1b[1;33mOS:\x1b[0m        " + osInfo.prettyName,
    "\x1b[1;33mKernel:\x1b[0m    " + kernelVer,
    "\x1b[1;33mUptime:\x1b[0m    " + std::to_string(uptimeSec / 3600) + "h " + std::to_string((uptimeSec % 3600) / 60) + "m",
    "\x1b[1;33mShell:\x1b[0m     " + shellName,
    "\x1b[1;33mTerminal:\x1b[0m  " + termName,
    "\x1b[1;33mDisplay:\x1b[0m   " + std::to_string(resX) + "x" + std::to_string(resY),
    "\x1b[1;33mCPU:\x1b[0m       " + cpuName + " (" + std::to_string(sysInfo.dwNumberOfProcessors) + " threads)",
    "\x1b[1;33mGPU:\x1b[0m       " + gpuName,
    "\x1b[1;33mMemory:\x1b[0m    " + std::to_string(usedRAM) + " MiB / " + std::to_string(totalRAM) + " MiB (" + std::to_string(memInfo.dwMemoryLoad) + "%)",
    "\x1b[1;33mDisk (C:):\x1b[0m " + diskInfo,
    "\x1b[1;33mLogo:\x1b[0m      \x1b[1;37m" + getPrettyLogoTitle(activeLogo) + " (" + std::to_string(currentIdx + 1) + "/" + std::to_string(totalPresets) + ")" + "\x1b[0m " + sourceLabel + (paused ? " \x1b[33m[PAUSED]\x1b[0m" : ""),
    "\x1b[90m[<-/->] Switch [R] Rand [S] Save [D] Reset [Q] Exit\x1b[0m"
    };
}
void runDevInstaller(const char* selfExe) {
#ifdef _WIN32
    char fullExe[MAX_PATH] = { 0 };
    GetModuleFileNameA(NULL, fullExe, MAX_PATH);
    std::string installDir = "C:\\Tools\\larpfetch";
    CreateDirectoryA("C:\\Tools", NULL);
    CreateDirectoryA(installDir.c_str(), NULL);
    std::string dest = installDir + "\\larpfetch-dev.exe";

    if (CopyFileA(fullExe, dest.c_str(), FALSE)) {
        std::cout << "\x1b[32m[OK]\x1b[0m Dev version installed to: " << dest << "\n";
    }

    HKEY hKey;
    if (RegOpenKeyExA(HKEY_CURRENT_USER, "Environment", 0, KEY_READ | KEY_WRITE, &hKey) == ERROR_SUCCESS) {
        char pathBuf[8192] = { 0 };
        DWORD sz = sizeof(pathBuf);
        RegQueryValueExA(hKey, "Path", NULL, NULL, (LPBYTE)pathBuf, &sz);
        std::string curPath(pathBuf);
        if (curPath.find(installDir) == std::string::npos) {
            if (!curPath.empty() && curPath.back() != ';') curPath += ';';
            curPath += installDir;
            RegSetValueExA(hKey, "Path", 0, REG_EXPAND_SZ, (const BYTE*)curPath.c_str(), (DWORD)curPath.size() + 1);
            SendMessageTimeoutA(HWND_BROADCAST, WM_SETTINGCHANGE, 0, (LPARAM)"Environment", SMTO_ABORTIFHUNG, 1000, NULL);
            std::cout << "\x1b[32m[OK]\x1b[0m Added " << installDir << " to User PATH!\n";
        }
        RegCloseKey(hKey);
    }
    std::cout << "Run in any terminal: \x1b[1;36mlarpfetch-dev\x1b[0m\n";
#else
    const char* home = getenv("HOME");
    if (!home) return;
    std::string binDir = std::string(home) + "/.local/bin";
    std::string mkCmd = "mkdir -p \"" + binDir + "\" && cp \"" + std::string(selfExe) + "\" \"" + binDir + "/larpfetch-dev\" && chmod +x \"" + binDir + "/larpfetch-dev\"";
    if (system(mkCmd.c_str()) == 0) {
        std::cout << "\x1b[32m[OK]\x1b[0m Installed to " << binDir << "/larpfetch-dev\n";
    }
#endif
}
int main(int argc, char** argv) {
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--install" || arg == "-i") { runDevInstaller(argv[0]); return 0; }
        if (arg == "-h" || arg == "--help") {
            std::cout << "Usage: larpfetch-dev [logo_name] [--install]\n"
                      << "Controls: [<-/->] Switch Logo  [R] Random  [Space] Pause  [Q] Exit\n";
            return 0;
        }
    }
    SetConsoleOutputCP(CP_UTF8);
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD dwMode = 0;
    GetConsoleMode(hOut, &dwMode);
    SetConsoleMode(hOut, dwMode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
    std::cout << "\x1b[?25l\x1b[2J";
    OSInfo osInfo = detectWindowsVersion();
    std::string cpuName = getCPUName();
    std::vector<std::string> presets = fetchAllFastfetchLogos(osInfo.logoName);
    int currentIdx = 0;
    bool onceMode = false;
    std::string requestedLogo = "";
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "-h" || arg == "--help") {
            std::cout << "\x1b[?25hUsage: larpfetch [logo_name] [--once]\n"
                      << "Examples:\n"
                      << "  larpfetch            # Auto-detect OS and spin 3D logo\n"
                      << "  larpfetch arch       # Spin Arch Linux 3D logo\n"
                      << "  larpfetch --once     # Print 1 static frame and exit\n";
            return 0;
        } else if (arg == "--once" || arg == "-1") {
            onceMode = true;
        } else if (arg == "-l" && i + 1 < argc) {
            requestedLogo = argv[++i];
        } else if (arg[0] != '-') {
            requestedLogo = arg;
        }
    }
    if (!requestedLogo.empty()) {
        auto it = std::find(presets.begin(), presets.end(), requestedLogo);
        if (it != presets.end()) {
            currentIdx = (int)std::distance(presets.begin(), it);
        } else {
            presets.insert(presets.begin(), requestedLogo);
            currentIdx = 0;
        }
    }
    auto loadCurrent = [&](std::vector<struct Voxel>& voxels, std::string& sourceLabel) {
        sourceLabel = "\x1b[31m[Fallback]\x1b[0m";
        std::string raw = getLogoData(presets.at(currentIdx), sourceLabel);
        voxels = buildVoxelsFromFastfetch(raw, presets.at(currentIdx));
        };
    std::vector<struct Voxel> voxels;
    std::string sourceLabel;
    loadCurrent(voxels, sourceLabel);
    std::ios::sync_with_stdio(false);
    const int W = 62;
    const int H = 58;
    const float camDist = 4.25f;
    float ay = 0.0f;
    unsigned char paused = 0;

    std::vector<struct Color> colorBuf(W * H);
    std::vector<unsigned char> maskBuf(W * H);
    std::vector<float> zBuf(W * H);
    std::string frame;
    frame.reserve(W * H * 25);

    while (true) {
        if (_kbhit()) {
            int ch = _getch();
            if (ch == 0 || ch == 224) {
                int ext = _getch();
                if (ext == 75) {
                    currentIdx = (currentIdx - 1 + (int)presets.size()) % (int)presets.size();
                    loadCurrent(voxels, sourceLabel);
                } else if (ext == 77) {
                    currentIdx = (currentIdx + 1) % (int)presets.size();
                    loadCurrent(voxels, sourceLabel);
                }
            } else if (ch == 'r' || ch == 'R') { currentIdx = rand() % (int)presets.size(); loadCurrent(voxels, sourceLabel); } else if (ch == 's' || ch == 'S') {
                std::ofstream cfgOut(getCachePath("GLOBAL_CONFIG"));
                cfgOut << presets.at(currentIdx);
                sourceLabel = "\x1b[35m[SAVED!]\x1b[0m";
            } else if (ch == 'd' || ch == 'D') {
                std::remove(getCachePath("GLOBAL_CONFIG").c_str());
                sourceLabel = "\x1b[33m[AUTO-OS]\x1b[0m";
            } else if (ch == ' ') {
                paused = !paused;
            } else if (ch == 'q' || ch == 'Q' || ch == 27) {
                break;
            }
        }

        auto sysInfo = getSystemInfo(osInfo, cpuName, presets.at(currentIdx), currentIdx, (int)presets.size(), sourceLabel, paused);

        std::fill(maskBuf.begin(), maskBuf.end(), 0);
        std::fill(zBuf.begin(), zBuf.end(), 1e9f);

        for (const auto& v : voxels) {
            Vec3 rp = rotate(v.pos, 0.18f, ay, 0.0f);
            float z = rp.z + camDist;
            if (z <= 0.1f) continue;

            float ooz = 1.0f / z;
            int xp = (int)(W / 2.0f + (W * 0.85f) * ooz * rp.x);
            int yp = (int)(H / 2.0f + (H * 0.85f) * ooz * rp.y);

            if (xp >= 0 && xp < W && yp >= 0 && yp < H) {
                int idx = yp * W + xp;
                if (z < zBuf.at(idx)) {
                    zBuf.at(idx) = z;
                    float shade = std::clamp(1.25f - (z - 3.0f) * 0.35f, 0.40f, 1.0f);
                    colorBuf.at(idx) = {
                        (uint8_t)(v.col.r * shade),
                        (uint8_t)(v.col.g * shade),
                        (uint8_t)(v.col.b * shade)
                    };
                    maskBuf.at(idx) = 1;
                }
            }
        }

        frame.clear();
        frame += "\x1b[H";
        char escBuf[64];

        for (int y = 0; y < H; y += 2) {
            for (int x = 0; x < W; ++x) {
                int topIdx = y * W + x;
                int botIdx = (y + 1) * W + x;
                unsigned char hasTop = maskBuf.at(topIdx);
                unsigned char hasBot = maskBuf.at(botIdx);

                if (!hasTop && !hasBot) {
                    frame += ' ';
                } else if (hasTop && hasBot) {
                    Color t = colorBuf.at(topIdx), b = colorBuf.at(botIdx);
                    int len = snprintf(escBuf, sizeof(escBuf), "\x1b[38;2;%d;%d;%d;48;2;%d;%d;%dm\xE2\x96\x80\x1b[0m", t.r, t.g, t.b, b.r, b.g, b.b);
                    frame.append(escBuf, len);
                } else if (hasTop) {
                    Color t = colorBuf.at(topIdx);
                    int len = snprintf(escBuf, sizeof(escBuf), "\x1b[38;2;%d;%d;%dm\xE2\x96\x80\x1b[0m", t.r, t.g, t.b);
                    frame.append(escBuf, len);
                } else {
                    Color b = colorBuf.at(botIdx);
                    int len = snprintf(escBuf, sizeof(escBuf), "\x1b[38;2;%d;%d;%dm\xE2\x96\x84\x1b[0m", b.r, b.g, b.b);
                    frame.append(escBuf, len);
                }
            }

            int lineIdx = y / 2;
            if (lineIdx >= 7 && lineIdx - 7 < (int)sysInfo.size()) {
                frame += "  " + sysInfo.at(lineIdx - 7);
            }
            frame += "\x1b[K\n";
        }

        DWORD written = 0;
        WriteConsoleA(hOut, frame.data(), (DWORD)frame.size(), &written, NULL);

        if (onceMode) break; if (!paused) ay += 0.055f;
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
    }

    std::cout << "\x1b[?25h\x1b[0m\n";
    return 0;
}