#include "spos/Json.h"
#include "spos/Log.h"

#include <fstream>
#include <iomanip>
#include <sstream>

namespace JsonUtil {

std::string WideToUtf8(const std::wstring& wide) {
    if (wide.empty()) return "";
    int size = WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), (int)wide.size(), nullptr, 0, nullptr, nullptr);
    std::string utf8(size, '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), (int)wide.size(), utf8.data(), size, nullptr, nullptr);
    return utf8;
}

std::wstring Utf8ToWide(const std::string& utf8) {
    if (utf8.empty()) return L"";
    int size = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), (int)utf8.size(), nullptr, 0);
    std::wstring wide(size, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), (int)utf8.size(), wide.data(), size);
    return wide;
}

static std::string TimePointToIso(const std::chrono::system_clock::time_point& tp) {
    auto time = std::chrono::system_clock::to_time_t(tp);
    std::tm tm = {};
    gmtime_s(&tm, &time);
    std::ostringstream oss;
    oss << std::put_time(&tm, "%Y-%m-%dT%H:%M:%SZ");
    return oss.str();
}

static std::chrono::system_clock::time_point IsoToTimePoint(const std::string& iso) {
    std::tm tm = {};
    std::istringstream iss(iso);
    iss >> std::get_time(&tm, "%Y-%m-%dT%H:%M:%SZ");
    if (iss.fail()) return std::chrono::system_clock::now();
    return std::chrono::system_clock::from_time_t(_mkgmtime(&tm));
}

static nlohmann::json RectToJson(const WindowRect& r) {
    return { {"x", r.x}, {"y", r.y}, {"width", r.width}, {"height", r.height} };
}

static WindowRect JsonToRect(const nlohmann::json& j) {
    return {
        j.value("x", 0),
        j.value("y", 0),
        j.value("width", 0),
        j.value("height", 0)
    };
}

static std::string ShowStateToString(WindowShowState state) {
    switch (state) {
        case WindowShowState::Maximized: return "maximized";
        case WindowShowState::Minimized: return "minimized";
        default: return "normal";
    }
}

static WindowShowState StringToShowState(const std::string& s) {
    if (s == "maximized") return WindowShowState::Maximized;
    if (s == "minimized") return WindowShowState::Minimized;
    return WindowShowState::Normal;
}

static std::string TitleMatchModeToString(TitleMatchMode mode) {
    switch (mode) {
        case TitleMatchMode::Contains: return "contains";
        case TitleMatchMode::Ignore:   return "ignore";
        case TitleMatchMode::Pattern:  return "pattern";
        default:                       return "exact";
    }
}

static TitleMatchMode StringToTitleMatchMode(const std::string& s) {
    if (s == "contains") return TitleMatchMode::Contains;
    if (s == "ignore")   return TitleMatchMode::Ignore;
    if (s == "pattern")  return TitleMatchMode::Pattern;
    return TitleMatchMode::Exact;
}

static std::string PersistModeToString(PersistMode mode) {
    switch (mode) {
        case PersistMode::WinEvent: return "winevent";
        case PersistMode::Polling:  return "polling";
        default:                    return "none";
    }
}

static PersistMode StringToPersistMode(const std::string& s) {
    if (s == "winevent") return PersistMode::WinEvent;
    if (s == "polling")  return PersistMode::Polling;
    return PersistMode::None;
}

nlohmann::json ProfileToJson(const ProfileData& profile) {
    nlohmann::json j;
    j["name"] = WideToUtf8(profile.name);
    j["description"] = WideToUtf8(profile.description);
    j["createdAt"] = TimePointToIso(profile.createdAt);
    j["modifiedAt"] = TimePointToIso(profile.modifiedAt);
    j["version"] = 2;

    auto& windows = j["windows"];
    windows = nlohmann::json::array();

    for (const auto& w : profile.windows) {
        nlohmann::json wj;
        wj["exePath"] = WideToUtf8(w.exePath);
        wj["windowTitle"] = WideToUtf8(w.windowTitle);
        wj["className"] = WideToUtf8(w.className);
        wj["normalRect"] = RectToJson(w.normalRect);
        wj["showState"] = ShowStateToString(w.showState);
        wj["zOrder"] = w.zOrder;
        wj["monitor"] = {
            {"deviceName", WideToUtf8(w.monitorDeviceName)},
            {"workArea", RectToJson(w.monitorWorkArea)}
        };
        wj["dpiAtSave"] = w.dpiAtSave;
        wj["titleMatchMode"] = TitleMatchModeToString(w.titleMatchMode);
        if (!w.titlePattern.empty())
            wj["titlePattern"] = WideToUtf8(w.titlePattern);
        wj["isVolatile"] = w.isVolatile;
        wj["persistMode"] = PersistModeToString(w.persistMode);
        if (!w.cliArguments.empty())
            wj["cliArguments"] = WideToUtf8(w.cliArguments);
        wj["launchAsAdmin"] = w.launchAsAdmin;
        wj["moveExisting"] = w.moveExisting;
        windows.push_back(std::move(wj));
    }

    return j;
}

ProfileData JsonToProfile(const nlohmann::json& j) {
    ProfileData profile;
    profile.name = Utf8ToWide(j.value("name", ""));
    profile.description = Utf8ToWide(j.value("description", ""));
    profile.createdAt = IsoToTimePoint(j.value("createdAt", ""));
    profile.modifiedAt = IsoToTimePoint(j.value("modifiedAt", ""));

    if (j.contains("windows") && j["windows"].is_array()) {
        for (const auto& wj : j["windows"]) {
            SavedWindowState w;
            w.exePath = Utf8ToWide(wj.value("exePath", ""));
            w.windowTitle = Utf8ToWide(wj.value("windowTitle", ""));
            w.className = Utf8ToWide(wj.value("className", ""));
            w.normalRect = JsonToRect(wj.value("normalRect", nlohmann::json::object()));
            w.showState = StringToShowState(wj.value("showState", "normal"));
            w.zOrder = wj.value("zOrder", 0);
            w.dpiAtSave = wj.value("dpiAtSave", 96u);

            if (wj.contains("monitor")) {
                const auto& mj = wj["monitor"];
                w.monitorDeviceName = Utf8ToWide(mj.value("deviceName", ""));
                w.monitorWorkArea = JsonToRect(mj.value("workArea", nlohmann::json::object()));
            }

            w.titleMatchMode = StringToTitleMatchMode(wj.value("titleMatchMode", "exact"));
            w.titlePattern = Utf8ToWide(wj.value("titlePattern", ""));
            w.isVolatile = wj.value("isVolatile", false);
            w.persistMode = StringToPersistMode(wj.value("persistMode", "none"));
            w.cliArguments = Utf8ToWide(wj.value("cliArguments", ""));
            w.launchAsAdmin = wj.value("launchAsAdmin", false);
            w.moveExisting = wj.value("moveExisting", true);

            profile.windows.push_back(std::move(w));
        }
    }

    return profile;
}

bool WriteJsonToFile(const std::filesystem::path& path, const nlohmann::json& j) {
    try {
        std::ofstream file(path);
        if (!file.is_open()) {
            LOG_ERROR(L"Failed to open file for writing: %s", path.c_str());
            return false;
        }
        file << j.dump(2);
        return true;
    } catch (const std::exception& e) {
        LOG_ERROR(L"Failed to write JSON: %S", e.what());
        return false;
    }
}

std::optional<nlohmann::json> ReadJsonFromFile(const std::filesystem::path& path) {
    try {
        std::ifstream file(path);
        if (!file.is_open()) {
            LOG_ERROR(L"Failed to open file for reading: %s", path.c_str());
            return std::nullopt;
        }
        return nlohmann::json::parse(file);
    } catch (const std::exception& e) {
        LOG_ERROR(L"Failed to parse JSON: %S", e.what());
        return std::nullopt;
    }
}

} // namespace JsonUtil
