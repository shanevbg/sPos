#include "spos/Log.h"

#include <cstdarg>
#include <cstdio>
#include <fstream>
#include <mutex>

namespace {
    Log::Level g_level = Log::Level::Debug;
    std::wofstream g_logFile;
    bool g_useFile = false;

    const wchar_t* LevelToString(Log::Level level) {
        switch (level) {
            case Log::Level::Debug:   return L"DEBUG";
            case Log::Level::Info:    return L"INFO";
            case Log::Level::Warning: return L"WARN";
            case Log::Level::Error:   return L"ERROR";
            default:                  return L"?";
        }
    }
}

namespace Log {

void Init(const std::filesystem::path& logFile) {
    if (!logFile.empty()) {
        g_logFile.open(logFile, std::ios::app);
        g_useFile = g_logFile.is_open();
    }
}

void SetLevel(Level level) {
    g_level = level;
}

void Write(Level level, const wchar_t* fmt, ...) {
    if (level < g_level) return;

    wchar_t buffer[2048];
    va_list args;
    va_start(args, fmt);
    _vsnwprintf_s(buffer, _countof(buffer), _TRUNCATE, fmt, args);
    va_end(args);

    wchar_t line[2200];
    _snwprintf_s(line, _countof(line), _TRUNCATE, L"[sPos][%s] %s\n", LevelToString(level), buffer);

    OutputDebugStringW(line);

    if (g_useFile) {
        g_logFile << line;
        g_logFile.flush();
    }
}

void Shutdown() {
    if (g_useFile) {
        g_logFile.close();
        g_useFile = false;
    }
}

} // namespace Log
