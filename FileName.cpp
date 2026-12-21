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
#include <cstdio>
#include <cstdlib>

#ifdef _WIN32
    #include <conio.h>
    #include <windows.h>
    #include <wininet.h>
    #pragma comment(lib, "wininet.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "user32.lib")
#else
    #include <unistd.h>
    #include <termios.h>
    #include <fcntl.h>
    #include <sys/utsname.h>
    #include <sys/sysinfo.h>
    #include <sys/statvfs.h>
#endif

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
    size_t first = s.find_first_not_of(" \t\r\n\"'");
    if (first == std::string::npos) return "";
    size_t last = s.find_last_not_of(" \t\r\n\"'");
    return s.substr(first, last - first + 1);
}

#ifndef _WIN32
static struct termios origTermios;
void disableRawMode() { tcsetattr(STDIN_FILENO, TCSAFLUSH, &origTermios); }
void enableRawMode() {
    tcgetattr(STDIN_FILENO, &origTermios);
    atexit(disableRawMode);
    struct termios raw = origTermios;
    raw.c_lflag &= ~(ECHO | ICANON);
    tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw);
}
int linuxKbhit() {
    int oldf = fcntl(STDIN_FILENO, F_GETFL, 0);
    fcntl(STDIN_FILENO, F_SETFL, oldf | O_NONBLOCK);
    int ch = getchar();
    fcntl(STDIN_FILENO, F_SETFL, oldf);
    if (ch != EOF) { ungetc(ch, stdin); return 1; }
    return 0;
}
#endif

OSInfo detectOS() {
#ifdef _WIN32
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
#else
    std::ifstream file("/etc/os-release");
    std::string line, pretty = "Linux", id = "linux";
    while (std::getline(file, line)) {
        if (line.rfind("PRETTY_NAME=", 0) == 0) pretty = trimStr(line.substr(12));
        else if (line.rfind("ID=", 0) == 0) id = trimStr(line.substr(3));
    }
    for (auto& ch : id) ch = (char)std::tolower((unsigned char)ch);
    if (id == "mint") id = "linuxmint";
    return { pretty, id };
#endif
}

std::string getCachePath(const std::string& logoName) {
#ifdef _WIN32
    char tempPath[MAX_PATH] = { 0 };
    GetTempPathA(MAX_PATH, tempPath);
    return std::string(tempPath) + "larpfetch_" + logoName + ".txt";
#else
    return "/tmp/larpfetch_" + logoName + ".txt";
#endif
}

std::string getLogoData(const std::string& logoName, std::string& sourceLabel) {
    if (logoName.empty()) return "";
    std::string cacheFile = getCachePath(logoName);
    std::ifstream inCache(cacheFile);
    if (inCache.is_open()) {
        std::stringstream buffer; buffer << inCache.rdbuf();
        std::string cached = buffer.str();
        if (!cached.empty()) { sourceLabel = "\x1b[36m[Cache]\x1b[0m"; return cached; }
    }
    char firstChar = (char)std::tolower((unsigned char)logoName.at(0));
    std::string folder(1, firstChar);
    std::string fullUrl = std::string("https://") + "raw." + "githubusercontent" + ".com/fastfetch-cli/fastfetch/dev/src/logo/ascii/" + folder + "/" + logoName + ".txt";
    std::string result;
#ifdef _WIN32
    HINTERNET hInternet = InternetOpenA("LarpFetch/1.0", INTERNET_OPEN_TYPE_PRECONFIG, NULL, NULL, 0);
    if (hInternet) {
        HINTERNET hConnect = InternetOpenUrlA(hInternet, fullUrl.c_str(), NULL, 0, INTERNET_FLAG_RELOAD | INTERNET_FLAG_SECURE, 0);
        if (hConnect) {
            DWORD statusCode = 0, statusSize = sizeof(statusCode);
            HttpQueryInfoA(hConnect, HTTP_QUERY_STATUS_CODE | HTTP_QUERY_FLAG_NUMBER, &statusCode, &statusSize, NULL);
            if (statusCode == 200) {
                char buffer[4096] = { 0 }; DWORD bytesRead = 0;
                while (InternetReadFile(hConnect, buffer, sizeof(buffer), &bytesRead) && bytesRead > 0) result.append(buffer, bytesRead);
            }
            InternetCloseHandle(hConnect);
        }
        InternetCloseHandle(hInternet);
    }
#else
    std::string cmd = "curl -fsSL \"" + fullUrl + "\" 2>/dev/null || wget -qO- \"" + fullUrl + "\" 2>/dev/null";
    FILE* pipe = popen(cmd.c_str(), "r");
    if (pipe) {
        char buffer[4096];
        while (fgets(buffer, sizeof(buffer), pipe) != nullptr) result += buffer;
        pclose(pipe);
    }
#endif
    if (!result.empty()) {
        std::ofstream outCache(cacheFile); outCache << result;
        sourceLabel = "\x1b[32m[GitHub]\x1b[0m";
    }
    return result;
}
std::vector<struct Color> getPaletteForLogo(const std::string& logoName) {
    static const std::map<std::string, std::vector<struct Color>> customPalettes = {
        {"windows_11",  {{0, 120, 212}, {0, 164, 239}, {80, 200, 255}, {0, 90, 180}}},
        {"windows",     {{242, 80, 34}, {127, 186, 0}, {0, 164, 239}, {255, 185, 0}}},
        {"macos",       {{225, 225, 230}, {175, 180, 190}, {135, 140, 150}}},
        {"arch",        {{23, 147, 209}, {60, 180, 240}, {20, 110, 170}}},
        {"endeavouros", {{127, 63, 191}, {255, 127, 127}, {63, 127, 255}}},
        {"manjaro",     {{53, 191, 92}, {90, 225, 125}, {35, 145, 65}}},
        {"artix",       {{16, 160, 204}, {60, 195, 235}, {15, 115, 150}}},
        {"rhel",        {{238, 0, 0}, {255, 65, 65}, {175, 0, 0}}},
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
        {"freebsd",     {{171, 43, 40}, {225, 75, 70}, {130, 25, 25}}},
        {"netbsd",      {{242, 103, 17}, {255, 145, 50}, {220, 220, 225}}},
        {"openbsd",     {{242, 202, 48}, {255, 230, 100}, {80, 130, 200}}},
        {"crux",        {{30, 75, 165}, {245, 195, 40}, {235, 235, 240}}}
    };
    auto it = customPalettes.find(logoName);
    if (it != customPalettes.end()) return it->second;
    return {{0, 164, 239}, {0, 210, 255}, {127, 186, 0}, {255, 185, 0}, {242, 80, 34}, {180, 100, 255}};
}

std::vector<struct Voxel> buildVoxels(const std::string& rawData, const std::string& logoName) {
    std::vector<std::string> lines;
    std::stringstream ss(rawData);
    std::string line;
    if (!rawData.empty()) {
        while (std::getline(ss, line)) {
            if (!line.empty() && line.at(0) == '#') continue;
            lines.push_back(line);
        }
    } else {
        lines = { "$1██████████  $2██████████", "$1██████████  $2██████████", "", "$3██████████  $4██████████", "$3██████████  $4██████████" };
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
                i += 2; continue;
            }
            unsigned char c = rawLine.at(i);
            size_t charLen = 1;
            if ((c & 0xE0) == 0xC0) charLen = 2; else if ((c & 0xF0) == 0xE0) charLen = 3; else if ((c & 0xF8) == 0xF0) charLen = 4;
            if (c == ' ' || c == '\r' || c == '\n' || c == '\t') row.push_back({ 0, {0, 0, 0} });
            else row.push_back({ 1, currentCol });
            i += charLen;
        }
        maxW = std::max(maxW, row.size());
        grid.push_back(row);
    }
    std::vector<struct Voxel> voxels;
    float h = (float)grid.size(), w = (float)maxW;
    if (w == 0 || h == 0) return voxels;
    float aspectX = 0.54f, scale = 2.45f / std::max(w * aspectX, h);
    auto isFilled = [&](int yy, int xx) -> unsigned char {
        if (yy < 0 || yy >= (int)grid.size() || xx < 0 || xx >= (int)grid.at(yy).size()) return 0;
        return grid.at(yy).at(xx).first;
    };
    for (size_t y = 0; y < grid.size(); ++y) {
        for (size_t x = 0; x < grid.at(y).size(); ++x) {
            if (!grid.at(y).at(x).first) continue;
            unsigned char isEdge = !isFilled((int)y - 1, (int)x) || !isFilled((int)y + 1, (int)x) || !isFilled((int)y, (int)x - 1) || !isFilled((int)y, (int)x + 1);
            float gradY = 1.0f - ((float)y / h) * 0.18f;
            Color baseC = grid.at(y).at(x).second;
            for (float sy = -0.33f; sy <= 0.34f; sy += 0.33f) {
                for (float sx = -0.33f; sx <= 0.34f; sx += 0.33f) {
                    for (int z = -2; z <= 2; ++z) {
                        float depthShade = (std::abs(z) == 2) ? 1.0f : 0.42f;
                        if (isEdge && std::abs(z) == 2) depthShade = 1.12f;
                        Color c = { (uint8_t)std::min(255.0f, baseC.r * gradY * depthShade), (uint8_t)std::min(255.0f, baseC.g * gradY * depthShade), (uint8_t)std::min(255.0f, baseC.b * gradY * depthShade) };
                        voxels.push_back({ { ((x + sx) - w / 2.0f) * scale * aspectX, ((y + sy) - h / 2.0f) * scale, z * scale * 0.32f }, c });
                    }
                }
            }
        }
    }
    return voxels;
}
std::vector<std::string> collectSystemInfo(const OSInfo& osInfo, const std::string& activeLogo, const std::string& sourceLabel, unsigned char paused) {
#ifdef _WIN32
    char compName[MAX_COMPUTERNAME_LENGTH + 1] = { 0 }; DWORD size = sizeof(compName); GetComputerNameA(compName, &size);
    char userName[256] = { 0 }; DWORD uSize = sizeof(userName); GetUserNameA(userName, &uSize);
    std::string cpuName = "Unknown CPU"; HKEY hKey;
    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, "HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        char buf[256] = { 0 }; DWORD sz = sizeof(buf);
        if (RegQueryValueExA(hKey, "ProcessorNameString", NULL, NULL, (LPBYTE)buf, &sz) == ERROR_SUCCESS) cpuName = trimStr(buf);
        RegCloseKey(hKey);
    }
    std::string gpuName = "Integrated GPU"; DISPLAY_DEVICEA dd = { 0 }; dd.cb = sizeof(dd);
    for (DWORD i = 0; EnumDisplayDevicesA(NULL, i, &dd, 0); ++i) {
        if ((dd.StateFlags & DISPLAY_DEVICE_ACTIVE) && !(dd.StateFlags & DISPLAY_DEVICE_MIRRORING_DRIVER)) {
            std::string g = trimStr(dd.DeviceString); if (!g.empty()) { gpuName = g; break; }
        }
    }
    std::string build = "26300", ubr = "0";
    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, "SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        char buf[128] = { 0 }; DWORD sz = sizeof(buf);
        if (RegQueryValueExA(hKey, "CurrentBuildNumber", NULL, NULL, (LPBYTE)buf, &sz) == ERROR_SUCCESS) build = buf;
        DWORD ubrVal = 0; sz = sizeof(ubrVal);
        if (RegQueryValueExA(hKey, "UBR", NULL, NULL, (LPBYTE)&ubrVal, &sz) == ERROR_SUCCESS) ubr = std::to_string(ubrVal);
        RegCloseKey(hKey);
    }
    SYSTEM_INFO sysInfo; GetSystemInfo(&sysInfo);
    MEMORYSTATUSEX memInfo = { 0 }; memInfo.dwLength = sizeof(MEMORYSTATUSEX); GlobalMemoryStatusEx(&memInfo);
    DWORDLONG totalRAM = memInfo.ullTotalPhys / (1024 * 1024), usedRAM = (memInfo.ullTotalPhys - memInfo.ullAvailPhys) / (1024 * 1024);
    ULONGLONG uptimeSec = GetTickCount64() / 1000;
    int resX = GetSystemMetrics(SM_CXSCREEN), resY = GetSystemMetrics(SM_CYSCREEN);
    ULARGE_INTEGER freeBytes, totalBytes, totalFree; std::string diskStr = "N/A";
    if (GetDiskFreeSpaceExA("C:\\", &freeBytes, &totalBytes, &totalFree)) {
        uint64_t tGB = totalBytes.QuadPart / (1024ULL * 1024ULL * 1024ULL), uGB = (totalBytes.QuadPart - totalFree.QuadPart) / (1024ULL * 1024ULL * 1024ULL);
        diskStr = std::to_string(uGB) + " GiB / " + std::to_string(tGB) + " GiB (" + std::to_string(tGB ? (int)(uGB * 100 / tGB) : 0) + "%) - NTFS";
    }
    char envBuf[256] = { 0 };
    std::string term = (GetEnvironmentVariableA("WT_SESSION", envBuf, sizeof(envBuf)) > 0) ? "Windows Terminal" : "Console Host";
    std::string shell = (GetEnvironmentVariableA("PSModulePath", envBuf, sizeof(envBuf)) > 0) ? "PowerShell" : "cmd.exe";
    return {
        "\x1b[1;36m" + std::string(userName) + "@" + std::string(compName) + "\x1b[0m",
        "\x1b[90m----------------------------------------------\x1b[0m",
        "\x1b[1;33mOS:\x1b[0m        " + osInfo.prettyName,
        "\x1b[1;33mKernel:\x1b[0m    WIN32_NT 10.0." + build + "." + ubr + " (x86_64)",
        "\x1b[1;33mUptime:\x1b[0m    " + std::to_string(uptimeSec / 3600) + "h " + std::to_string((uptimeSec % 3600) / 60) + "m",
        "\x1b[1;33mShell:\x1b[0m     " + shell,
        "\x1b[1;33mTerminal:\x1b[0m  " + term,
        "\x1b[1;33mDisplay:\x1b[0m   " + std::to_string(resX) + "x" + std::to_string(resY),
        "\x1b[1;33mCPU:\x1b[0m       " + cpuName + " (" + std::to_string(sysInfo.dwNumberOfProcessors) + " threads)",
        "\x1b[1;33mGPU:\x1b[0m       " + gpuName,
        "\x1b[1;33mMemory:\x1b[0m    " + std::to_string(usedRAM) + " MiB / " + std::to_string(totalRAM) + " MiB (" + std::to_string(memInfo.dwMemoryLoad) + "%)",
        "\x1b[1;33mDisk (C:):\x1b[0m " + diskStr,
        "\x1b[1;33mLogo:\x1b[0m      \x1b[1;37m" + activeLogo + "\x1b[0m " + sourceLabel + (paused ? " \x1b[33m[PAUSED]\x1b[0m" : ""),
        "\x1b[90m[Space] Pause   [Q] Exit\x1b[0m"
    };
#else
    struct utsname uts; uname(&uts);
    const char* user = getenv("USER"); if (!user) user = "user";
    struct sysinfo si; sysinfo(&si); long up = si.uptime;
    unsigned long totalRAM = (si.totalram * si.mem_unit) / (1024 * 1024), freeRAM = (si.freeram * si.mem_unit) / (1024 * 1024);
    unsigned long usedRAM = totalRAM > freeRAM ? totalRAM - freeRAM : 0;
    std::string cpuName = "Unknown CPU", line; std::ifstream cpuFile("/proc/cpuinfo"); int cores = 0;
    while (std::getline(cpuFile, line)) {
        if (line.rfind("model name", 0) == 0) { size_t c = line.find(':'); if (c != std::string::npos) cpuName = trimStr(line.substr(c + 1)); }
        else if (line.rfind("processor", 0) == 0) cores++;
    }
    struct statvfs vfs; std::string diskStr = "N/A";
    if (statvfs("/", &vfs) == 0) {
        uint64_t tGB = ((uint64_t)vfs.f_blocks * vfs.f_frsize) / (1024ULL * 1024ULL * 1024ULL), fGB = ((uint64_t)vfs.f_bfree * vfs.f_frsize) / (1024ULL * 1024ULL * 1024ULL);
        uint64_t uGB = tGB > fGB ? tGB - fGB : 0;
        diskStr = std::to_string(uGB) + " GiB / " + std::to_string(tGB) + " GiB (" + std::to_string(tGB ? (int)(uGB * 100 / tGB) : 0) + "%)";
    }
    const char* sh = getenv("SHELL"); const char* tm = getenv("TERM");
    return {
        "\x1b[1;36m" + std::string(user) + "@" + std::string(uts.nodename) + "\x1b[0m",
        "\x1b[90m----------------------------------------------\x1b[0m",
        "\x1b[1;33mOS:\x1b[0m        " + osInfo.prettyName,
        "\x1b[1;33mKernel:\x1b[0m    " + std::string(uts.sysname) + " " + std::string(uts.release) + " (" + std::string(uts.machine) + ")",
        "\x1b[1;33mUptime:\x1b[0m    " + std::to_string(up / 3600) + "h " + std::to_string((up % 3600) / 60) + "m",
        "\x1b[1;33mShell:\x1b[0m     " + std::string(sh ? sh : "sh"),
        "\x1b[1;33mTerminal:\x1b[0m  " + std::string(tm ? tm : "xterm-256color"),
        "\x1b[1;33mCPU:\x1b[0m       " + cpuName + " (" + std::to_string(cores) + " threads)",
        "\x1b[1;33mMemory:\x1b[0m    " + std::to_string(usedRAM) + " MiB / " + std::to_string(totalRAM) + " MiB (" + std::to_string(totalRAM ? (int)(usedRAM * 100 / totalRAM) : 0) + "%)",
        "\x1b[1;33mDisk (/):\x1b[0m  " + diskStr,
        "\x1b[1;33mLogo:\x1b[0m      \x1b[1;37m" + activeLogo + "\x1b[0m " + sourceLabel + (paused ? " \x1b[33m[PAUSED]\x1b[0m" : ""),
        "\x1b[90m[Space] Pause   [Q] Exit\x1b[0m"
    };
#endif
}

void runSelfInstaller(const char* selfExe) {
#ifdef _WIN32
    char fullExe[MAX_PATH] = { 0 }; GetModuleFileNameA(NULL, fullExe, MAX_PATH);
    std::string installDir = "C:\\Tools\\larpfetch";
    CreateDirectoryA("C:\\Tools", NULL); CreateDirectoryA(installDir.c_str(), NULL);
    std::string dest = installDir + "\\larpfetch.exe";
    if (CopyFileA(fullExe, dest.c_str(), FALSE)) std::cout << "\x1b[32m[OK]\x1b[0m Installed to: " << dest << "\n";
    HKEY hKey;
    if (RegOpenKeyExA(HKEY_CURRENT_USER, "Environment", 0, KEY_READ | KEY_WRITE, &hKey) == ERROR_SUCCESS) {
        char pathBuf[8192] = { 0 }; DWORD sz = sizeof(pathBuf);
        RegQueryValueExA(hKey, "Path", NULL, NULL, (LPBYTE)pathBuf, &sz);
        std::string curPath(pathBuf);
        if (curPath.find(installDir) == std::string::npos) {
            if (!curPath.empty() && curPath.back() != ';') curPath += ';';
            curPath += installDir;
            RegSetValueExA(hKey, "Path", 0, REG_EXPAND_SZ, (const BYTE*)curPath.c_str(), (DWORD)curPath.size() + 1);
            SendMessageTimeoutA(HWND_BROADCAST, WM_SETTINGCHANGE, 0, (LPARAM)"Environment", SMTO_ABORTIFHUNG, 1000, NULL);
            std::cout << "\x1b[32m[OK]\x1b[0m Added to User PATH!\n";
        }
        RegCloseKey(hKey);
    }
    std::cout << "Restart terminal and run: \x1b[1;36mlarpfetch\x1b[0m\n";
#else
    const char* home = getenv("HOME"); if (!home) return;
    std::string binDir = std::string(home) + "/.local/bin";
    std::string mkCmd = "mkdir -p \"" + binDir + "\" && cp \"" + std::string(selfExe) + "\" \"" + binDir + "/larpfetch\" && chmod +x \"" + binDir + "/larpfetch\"";
    if (system(mkCmd.c_str()) == 0) std::cout << "\x1b[32m[OK]\x1b[0m Installed to " << binDir << "/larpfetch\n";
    const char* pathEnv = getenv("PATH");
    if (!pathEnv || std::string(pathEnv).find(binDir) == std::string::npos) {
        system("grep -qxF 'export PATH=\"$HOME/.local/bin:$PATH\"' ~/.bashrc || echo 'export PATH=\"$HOME/.local/bin:$PATH\"' >> ~/.bashrc");
        std::cout << "\x1b[32m[OK]\x1b[0m Added ~/.local/bin to ~/.bashrc\n";
    }
    std::cout << "Run \x1b[1;36msource ~/.bashrc\x1b[0m and type \x1b[1;36mlarpfetch\x1b[0m!\n";
#endif
}

int main(int argc, char** argv) {
    bool onceMode = false; std::string requestedLogo = "";
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--install" || arg == "-i") { runSelfInstaller(argv[0]); return 0; }
        else if (arg == "-h" || arg == "--help") { std::cout << "Usage: larpfetch [logo_name] [--once] [--install]\n"; return 0; }
        else if (arg == "--once" || arg == "-1") onceMode = true;
        else if (arg.at(0) != '-') requestedLogo = arg;
    }
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE); DWORD dwMode = 0; GetConsoleMode(hOut, &dwMode);
    SetConsoleMode(hOut, dwMode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
#else
    enableRawMode();
#endif
    std::ios::sync_with_stdio(false);
    std::cout << "\x1b[?25l\x1b[2J" << std::flush;
        OSInfo osInfo = detectOS();
    std::string savedLogo = "";
    {
        std::ifstream cfgIn(getCachePath("GLOBAL_CONFIG"));
        if (cfgIn.is_open()) std::getline(cfgIn, savedLogo);
    }
    std::string targetLogo = !requestedLogo.empty() ? requestedLogo : (!savedLogo.empty() ? savedLogo : osInfo.logoName);
std::string sourceLabel = "\x1b[31m[Fallback]\x1b[0m";
    auto voxels = buildVoxels(getLogoData(targetLogo, sourceLabel), targetLogo);

    const int W = 62, H = 58, SS = 2, SW = W * SS, SH = H * SS;
    const float camDist = 4.25f; float ay = 0.0f; unsigned char paused = 0;
    std::vector<struct Color> ssColor(SW * SH), colorBuf(W * H);
    std::vector<unsigned char> ssMask(SW * SH), maskBuf(W * H);
    std::vector<float> ssZ(SW * SH);
    std::string frame; frame.reserve(W * H * 28);

    while (true) {
#ifdef _WIN32
        if (_kbhit()) { int ch = _getch(); if (ch == ' ') paused = !paused; else if (ch == 'q' || ch == 'Q' || ch == 27) break; }
#else
        if (linuxKbhit()) { int ch = getchar(); if (ch == ' ') paused = !paused; else if (ch == 'q' || ch == 'Q' || ch == 27) break; }
#endif
        auto sysInfo = collectSystemInfo(osInfo, targetLogo, sourceLabel, paused);
        std::fill(ssMask.begin(), ssMask.end(), 0); std::fill(ssZ.begin(), ssZ.end(), 1e9f);
        for (const auto& v : voxels) {
            Vec3 rp = rotate(v.pos, 0.18f, ay, 0.0f); float z = rp.z + camDist; if (z <= 0.1f) continue;
            float ooz = 1.0f / z;
            int xp = (int)(SW / 2.0f + (SW * 0.85f) * ooz * rp.x), yp = (int)(SH / 2.0f + (SH * 0.85f) * ooz * rp.y);
            if (xp >= 0 && xp < SW && yp >= 0 && yp < SH) {
                int idx = yp * SW + xp;
                if (z < ssZ.at(idx)) {
                    ssZ.at(idx) = z; float shade = std::clamp(1.25f - (z - 3.0f) * 0.35f, 0.40f, 1.0f);
                    ssColor.at(idx) = { (uint8_t)(v.col.r * shade), (uint8_t)(v.col.g * shade), (uint8_t)(v.col.b * shade) };
                    ssMask.at(idx) = 1;
                }
            }
        }
        for (int y = 0; y < H; ++y) {
            for (int x = 0; x < W; ++x) {
                int rSum = 0, gSum = 0, bSum = 0, hits = 0;
                for (int sy = 0; sy < SS; ++sy) for (int sx = 0; sx < SS; ++sx) {
                    int sIdx = (y * SS + sy) * SW + (x * SS + sx);
                    if (ssMask.at(sIdx)) { rSum += ssColor.at(sIdx).r; gSum += ssColor.at(sIdx).g; bSum += ssColor.at(sIdx).b; hits++; }
                }
                int outIdx = y * W + x;
                if (hits < 2) maskBuf.at(outIdx) = 0;
                else { colorBuf.at(outIdx) = { (uint8_t)(rSum / hits), (uint8_t)(gSum / hits), (uint8_t)(bSum / hits) }; maskBuf.at(outIdx) = 1; }
            }
        }
        frame.clear(); frame += "\x1b[H"; char escBuf[64];
        for (int y = 0; y < H; y += 2) {
            for (int x = 0; x < W; ++x) {
                int topIdx = y * W + x, botIdx = (y + 1) * W + x;
                unsigned char hasTop = maskBuf.at(topIdx), hasBot = maskBuf.at(botIdx);
                if (!hasTop && !hasBot) frame += ' ';
                else if (hasTop && hasBot) {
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
            if (lineIdx >= 7 && lineIdx - 7 < (int)sysInfo.size()) frame += "  " + sysInfo.at(lineIdx - 7);
            frame += "\x1b[K\n";
        }
#ifdef _WIN32
        DWORD written = 0; WriteConsoleA(hOut, frame.data(), (DWORD)frame.size(), &written, NULL);
#else
        std::cout << frame << std::flush;
#endif
        if (onceMode) break;
        if (!paused) ay += 0.055f;
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
    }
    std::cout << "\x1b[?25h\x1b[0m\n" << std::flush;
    return 0;
}


// larpfetch
