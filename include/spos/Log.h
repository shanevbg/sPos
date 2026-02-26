#pragma once

#include <Windows.h>
#include <filesystem>

namespace Log {
    enum class Level { Debug, Info, Warning, Error };

    void Init(const std::filesystem::path& logFile = L"");
    void SetLevel(Level level);
    void Write(Level level, const wchar_t* fmt, ...);
    void Shutdown();
}

#define LOG_DEBUG(fmt, ...)   Log::Write(Log::Level::Debug,   fmt, __VA_ARGS__)
#define LOG_INFO(fmt, ...)    Log::Write(Log::Level::Info,    fmt, __VA_ARGS__)
#define LOG_WARN(fmt, ...)    Log::Write(Log::Level::Warning, fmt, __VA_ARGS__)
#define LOG_ERROR(fmt, ...)   Log::Write(Log::Level::Error,   fmt, __VA_ARGS__)
