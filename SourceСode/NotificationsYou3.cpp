#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>
#include <shellapi.h>
#include <d2d1.h>
#include <dwrite.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <cwctype>
#include <deque>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

// =============================================================================
// Конфигурация
// =============================================================================
static constexpr double DEFAULT_DURATION_MS = 5000.0; // Обычное время жизни (5 сек)
static constexpr double HOVER_BONUS_MS      = 5000.0; // +5 сек при наведении курсора
static constexpr double DEDUP_WINDOW_MS     = 4000.0; // Защита от дублей в течение 4 сек
static constexpr float  CARD_WIDTH_DIP      = 396.0f;
static constexpr float  CARD_PAD_DIP        = 4.0f;   // Запас под толщину рамки
static constexpr float  TOP_MARGIN_DIP      = 18.0f;
static constexpr float  STACK_GAP_DIP       = 10.0f;
static constexpr float  CORNER_RADIUS_DIP   = 26.0f;
static constexpr size_t MAX_VISIBLE_CARDS   = 4;
static constexpr UINT   POLL_INTERVAL_MS    = 400;

static constexpr UINT WM_TRAYICON          = WM_APP + 1;
static constexpr UINT ID_TRAY_TIMER_POLL   = 101;
static constexpr UINT ID_TRAY_TIMER_DEMO   = 103;

enum MenuCmd : UINT {
    CMD_TEST_DISCORD = 1001,
    CMD_TEST_TELEGRAM,
    CMD_TEST_FIREFOX,
    CMD_TEST_SPOTIFY,
    CMD_TEST_DEMO,
    CMD_TOGGLE_HIDE_BANNERS,
    CMD_WIN_SETTINGS,
    CMD_EXIT,
};

// =============================================================================
// Утилиты времени, строк, цветов и реестра
// =============================================================================
static double NowMs() {
    static LARGE_INTEGER freq = [] {
        LARGE_INTEGER f{};
        QueryPerformanceFrequency(&f);
        return f;
    }();
    LARGE_INTEGER counter{};
    QueryPerformanceCounter(&counter);
    return (static_cast<double>(counter.QuadPart) * 1000.0) / static_cast<double>(freq.QuadPart);
}

static std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return L"";
    int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    if (len <= 0) return L"";
    std::wstring out(len, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), &out[0], len);
    return out;
}

static std::string WideToUtf8(const std::wstring& s) {
    if (s.empty()) return "";
    int len = WideCharToMultiByte(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0, nullptr, nullptr);
    if (len <= 0) return "";
    std::string out(len, '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), &out[0], len, nullptr, nullptr);
    return out;
}

static std::wstring ToLower(std::wstring s) {
    for (auto& ch : s) ch = static_cast<wchar_t>(std::towlower(ch));
    return s;
}

static uint64_t HashString64(const std::wstring& s) {
    uint64_t h = 14695981039346656037ULL;
    for (wchar_t ch : s) {
        h ^= static_cast<uint64_t>(ch);
        h *= 1099511628211ULL;
    }
    return h;
}

static D2D1_COLOR_F ColorFromRgb(uint32_t rgb, float alpha = 1.0f) {
    return D2D1_COLOR_F{
        static_cast<float>((rgb >> 16) & 0xFF) / 255.0f,
        static_cast<float>((rgb >> 8) & 0xFF) / 255.0f,
        static_cast<float>(rgb & 0xFF) / 255.0f,
        alpha
    };
}

static uint32_t HslToRgb(float hDeg, float s, float l) {
    auto hue2rgb = [](float p, float q, float t) {
        if (t < 0.0f) t += 1.0f;
        if (t > 1.0f) t -= 1.0f;
        if (t < 1.0f / 6.0f) return p + (q - p) * 6.0f * t;
        if (t < 1.0f / 2.0f) return q;
        if (t < 2.0f / 3.0f) return p + (q - p) * (2.0f / 3.0f - t) * 6.0f;
        return p;
    };
    float h = hDeg / 360.0f;
    float q = (l < 0.5f) ? (l * (1.0f + s)) : (l + s - l * s);
    float p = 2.0f * l - q;
    uint32_t r = static_cast<uint32_t>(std::clamp(hue2rgb(p, q, h + 1.0f / 3.0f), 0.0f, 1.0f) * 255.0f);
    uint32_t g = static_cast<uint32_t>(std::clamp(hue2rgb(p, q, h), 0.0f, 1.0f) * 255.0f);
    uint32_t b = static_cast<uint32_t>(std::clamp(hue2rgb(p, q, h - 1.0f / 3.0f), 0.0f, 1.0f) * 255.0f);
    return (r << 16) | (g << 8) | b;
}

static float EaseOutQuint(float t) {
    float u = 1.0f - t;
    return 1.0f - u * u * u * u * u;
}

static float EaseOutCubic(float t) {
    float u = 1.0f - t;
    return 1.0f - u * u * u;
}

static float EaseInCubic(float t) {
    return t * t * t;
}

// Управление скрытием стандартных баннеров Windows
static const wchar_t* kOwnRegKey = L"Software\\NotificationsYou3";
static const wchar_t* kWinNotifSettingsKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Notifications\\Settings";

static bool ReadHideStockBannersSetting() {
    DWORD val = 0, sz = sizeof(val);
    if (RegGetValueW(HKEY_CURRENT_USER, kOwnRegKey, L"HideStockBanners", RRF_RT_REG_DWORD, nullptr, &val, &sz) == ERROR_SUCCESS) {
        return val != 0;
    }
    return false;
}

static void SetAppBannerHidden(const std::wstring& appId, bool hide) {
    if (appId.empty()) return;
    std::wstring sub = std::wstring(kWinNotifSettingsKey) + L"\\" + appId;
    HKEY hk = nullptr;
    if (hide) {
        if (RegCreateKeyExW(HKEY_CURRENT_USER, sub.c_str(), 0, nullptr, 0, KEY_SET_VALUE, nullptr, &hk, nullptr) == ERROR_SUCCESS) {
            DWORD zero = 0;
            RegSetValueExW(hk, L"ShowBanner", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&zero), sizeof(zero));
            RegCloseKey(hk);
        }
    } else {
        if (RegOpenKeyExW(HKEY_CURRENT_USER, sub.c_str(), 0, KEY_SET_VALUE, &hk) == ERROR_SUCCESS) {
            RegDeleteValueW(hk, L"ShowBanner");
            RegCloseKey(hk);
        }
    }
}

static void SetHideStockBannersAll(bool hide) {
    HKEY ownKey = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kOwnRegKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &ownKey, nullptr) == ERROR_SUCCESS) {
        DWORD v = hide ? 1 : 0;
        RegSetValueExW(ownKey, L"HideStockBanners", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&v), sizeof(v));
        RegCloseKey(ownKey);
    }

    HKEY root = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kWinNotifSettingsKey, 0, KEY_READ, &root) == ERROR_SUCCESS) {
        wchar_t name[512]{};
        DWORD idx = 0;
        while (true) {
            DWORD nameLen = _countof(name);
            if (RegEnumKeyExW(root, idx++, name, &nameLen, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) break;
            SetAppBannerHidden(name, hide);
        }
        RegCloseKey(root);
    }
}

// =============================================================================
// Палитра приложений (Обрамление в цвет приложения)
// =============================================================================
struct AppTheme {
    std::wstring displayName;
    uint32_t     borderRgb;
    uint32_t     borderLightRgb;
};

static const std::pair<const wchar_t*, AppTheme> kAppThemes[] = {
    { L"discord",  { L"Discord",              0x5865F2, 0x818CF8 } },
    { L"telegram", { L"Telegram",             0x29B6F6, 0x7DD3FC } },
    { L"firefox",  { L"Firefox",              0xFF7139, 0xFFA94D } },
    { L"spotify",  { L"Spotify",              0x1DB954, 0x4ADE80 } },
    { L"whatsapp", { L"WhatsApp",             0x25D366, 0x6EE7B7 } },
    { L"steam",    { L"Steam",                0x3B82F6, 0x66C0F4 } },
    { L"chrome",   { L"Google Chrome",        0x4285F4, 0x93C5FD } },
    { L"msedge",   { L"Microsoft Edge",       0x00B4D8, 0x67E8F9 } },
    { L"edge",     { L"Microsoft Edge",       0x00B4D8, 0x67E8F9 } },
    { L"vscode",   { L"VS Code",              0x007ACC, 0x38BDF8 } },
    { L"code",     { L"VS Code",              0x007ACC, 0x38BDF8 } },
    { L"youtube",  { L"YouTube",              0xFF2E4C, 0xFB7185 } },
    { L"opera",    { L"Opera",                0xFA1E4E, 0xFF6B8B } },
    { L"twitch",   { L"Twitch",               0x9146FF, 0xC084FC } },
    { L"slack",    { L"Slack",                0xE01E5A, 0xF472B6 } },
    { L"vk",       { L"\x0412\x041A\x043E\x043D\x0442\x0430\x043A\x0442\x0435", 0x0077FF, 0x60A5FA } },
    { L"viber",    { L"Viber",                0x7360F2, 0xA78BFA } },
    { L"teams",    { L"Microsoft Teams",      0x6264A7, 0x9396E6 } },
    { L"outlook",  { L"Outlook",              0x0078D4, 0x60A5FA } },
    { L"defender", { L"\x0411\x0435\x0437\x043E\x043F\x0430\x0441\x043D\x043E\x0441\x0442\x044C Windows", 0x38BDF8, 0x7DD3FC } },
    { L"security", { L"\x0411\x0435\x0437\x043E\x043F\x0430\x0441\x043D\x043E\x0441\x0442\x044C Windows", 0x38BDF8, 0x7DD3FC } },
    { L"nvidia",   { L"NVIDIA",               0x76B900, 0xA3E635 } },
    { L"obs",      { L"OBS Studio",           0x3B82F6, 0x93C5FD } },
    { L"system",   { L"Windows",              0x60A5FA, 0x93C5FD } },
};

static const std::pair<const wchar_t*, const wchar_t*> kKnownAumids[] = {
    { L"308046b0af4a39cb",       L"firefox" },
    { L"6f193ccc56814779",       L"firefox" },
    { L"e7cf176e110c211b",       L"firefox" },
    { L"mozilla.firefox",        L"firefox" },
    { L"com.squirrel.discord",   L"discord" },
    { L"telegram.telegramdesktop", L"telegram" },
    { L"org.telegram.desktop",   L"telegram" },
};

static const AppTheme* FindThemeByKey(const wchar_t* key) {
    for (const auto& kv : kAppThemes) {
        if (wcscmp(kv.first, key) == 0) return &kv.second;
    }
    return &kAppThemes[0].second;
}

static std::wstring BeautifyPrimaryId(const std::wstring& pid) {
    if (pid.empty()) return L"Windows";
    size_t bang = pid.find(L'!');
    std::wstring s = (bang != std::wstring::npos) ? pid.substr(0, bang) : pid;
    size_t slash = s.find_last_of(L"\\/");
    if (slash != std::wstring::npos) s = s.substr(slash + 1);
    if (s.size() > 4 && ToLower(s.substr(s.size() - 4)) == L".exe") {
        s.resize(s.size() - 4);
    }
    size_t dot = s.find_last_of(L'.');
    if (dot != std::wstring::npos && dot + 1 < s.size()) {
        s = s.substr(dot + 1);
    }
    if (s.size() > 22) s.resize(22);
    return s.empty() ? L"Windows" : s;
}

static AppTheme ResolveAppTheme(const std::wstring& primaryId, const std::wstring& hintName) {
    std::wstring pidLow = ToLower(primaryId);
    for (const auto& ka : kKnownAumids) {
        if (pidLow.find(ka.first) != std::wstring::npos) {
            return *FindThemeByKey(ka.second);
        }
    }

    std::wstring combined = pidLow + L" " + ToLower(hintName);
    for (const auto& kv : kAppThemes) {
        if (combined.find(kv.first) != std::wstring::npos) {
            return kv.second;
        }
    }

    std::wstring display = hintName.empty() ? BeautifyPrimaryId(primaryId) : hintName;
    uint32_t hash = 2166136261u;
    for (wchar_t ch : ToLower(display)) {
        hash ^= static_cast<uint32_t>(ch);
        hash *= 16777619u;
    }
    float hue = static_cast<float>(hash % 360);
    return AppTheme{
        display,
        HslToRgb(hue, 0.82f, 0.62f),
        HslToRgb(hue, 0.90f, 0.76f)
    };
}

// =============================================================================
// Парсер Toast XML и чтение wpndatabase.db с защитой от дублирования
// =============================================================================
struct NotificationItem {
    std::wstring title;
    std::wstring body;
    AppTheme     theme;
    std::wstring appLabel;
    std::wstring primaryId;
};

static std::string DecodeXmlEntities(const std::string& in) {
    std::string out;
    out.reserve(in.size());
    for (size_t i = 0; i < in.size(); ++i) {
        if (in[i] == '&') {
            size_t semi = in.find(';', i + 1);
            if (semi != std::string::npos && semi - i <= 10) {
                std::string ent = in.substr(i + 1, semi - i - 1);
                if (ent == "amp") out.push_back('&');
                else if (ent == "lt") out.push_back('<');
                else if (ent == "gt") out.push_back('>');
                else if (ent == "quot") out.push_back('"');
                else if (ent == "apos") out.push_back('\'');
                else if (ent.size() >= 2 && ent[0] == '#') {
                    unsigned long cp = 0;
                    if (ent[1] == 'x' || ent[1] == 'X') cp = strtoul(ent.c_str() + 2, nullptr, 16);
                    else cp = strtoul(ent.c_str() + 1, nullptr, 10);
                    if (cp > 0 && cp < 0x80) out.push_back(static_cast<char>(cp));
                    else if (cp >= 0x80 && cp < 0x800) {
                        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
                        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
                    } else if (cp >= 0x800 && cp < 0x10000) {
                        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
                        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
                        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
                    }
                } else {
                    out.append(in, i, semi - i + 1);
                }
                i = semi;
                continue;
            }
        }
        out.push_back(in[i]);
    }
    return out;
}

static bool ParseToastXml(const std::string& xmlUtf8, std::vector<std::wstring>& outTexts) {
    outTexts.clear();

    size_t pos = 0;
    while ((pos = xmlUtf8.find("<text", pos)) != std::string::npos) {
        size_t gt = xmlUtf8.find('>', pos + 5);
        if (gt == std::string::npos) break;
        if (gt > pos && xmlUtf8[gt - 1] == '/') {
            pos = gt + 1;
            continue;
        }
        size_t closeTag = xmlUtf8.find("</text>", gt + 1);
        if (closeTag == std::string::npos) break;
        std::string raw = DecodeXmlEntities(xmlUtf8.substr(gt + 1, closeTag - gt - 1));
        std::wstring w = Utf8ToWide(raw);
        while (!w.empty() && iswspace(w.front())) w.erase(w.begin());
        while (!w.empty() && iswspace(w.back())) w.pop_back();
        if (!w.empty()) outTexts.push_back(std::move(w));
        pos = closeTag + 7;
    }
    return !outTexts.empty();
}

class WinSqliteApi {
public:
    struct sqlite3;
    struct sqlite3_stmt;

    using FnOpenV2   = int (WINAPI*)(const char*, sqlite3**, int, const char*);
    using FnClose    = int (WINAPI*)(sqlite3*);
    using FnPrepare  = int (WINAPI*)(sqlite3*, const char*, int, sqlite3_stmt**, const char**);
    using FnStep     = int (WINAPI*)(sqlite3_stmt*);
    using FnFinalize = int (WINAPI*)(sqlite3_stmt*);
    using FnColInt64 = int64_t (WINAPI*)(sqlite3_stmt*, int);
    using FnColText  = const unsigned char* (WINAPI*)(sqlite3_stmt*, int);
    using FnColBlob  = const void* (WINAPI*)(sqlite3_stmt*, int);
    using FnColBytes = int (WINAPI*)(sqlite3_stmt*, int);

    HMODULE dll = nullptr;
    FnOpenV2   open_v2 = nullptr;
    FnClose    close = nullptr;
    FnPrepare  prepare_v2 = nullptr;
    FnStep     step = nullptr;
    FnFinalize finalize = nullptr;
    FnColInt64 column_int64 = nullptr;
    FnColText  column_text = nullptr;
    FnColBlob  column_blob = nullptr;
    FnColBytes column_bytes = nullptr;

    bool Load() {
        dll = LoadLibraryW(L"winsqlite3.dll");
        if (!dll) dll = LoadLibraryW(L"sqlite3.dll");
        if (!dll) return false;

        open_v2      = reinterpret_cast<FnOpenV2>(GetProcAddress(dll, "sqlite3_open_v2"));
        close        = reinterpret_cast<FnClose>(GetProcAddress(dll, "sqlite3_close"));
        prepare_v2   = reinterpret_cast<FnPrepare>(GetProcAddress(dll, "sqlite3_prepare_v2"));
        step         = reinterpret_cast<FnStep>(GetProcAddress(dll, "sqlite3_step"));
        finalize     = reinterpret_cast<FnFinalize>(GetProcAddress(dll, "sqlite3_finalize"));
        column_int64 = reinterpret_cast<FnColInt64>(GetProcAddress(dll, "sqlite3_column_int64"));
        column_text  = reinterpret_cast<FnColText>(GetProcAddress(dll, "sqlite3_column_text"));
        column_blob  = reinterpret_cast<FnColBlob>(GetProcAddress(dll, "sqlite3_column_blob"));
        column_bytes = reinterpret_cast<FnColBytes>(GetProcAddress(dll, "sqlite3_column_bytes"));

        return open_v2 && close && prepare_v2 && step && finalize && column_int64 && column_text && column_blob && column_bytes;
    }

    ~WinSqliteApi() {
        if (dll) FreeLibrary(dll);
    }
};

class WindowsNotificationWatcher {
public:
    bool Init() {
        if (!sql_.Load()) return false;

        wchar_t localApp[MAX_PATH]{};
        if (GetEnvironmentVariableW(L"LOCALAPPDATA", localApp, MAX_PATH) == 0) return false;
        dbPath_ = std::wstring(localApp) + L"\\Microsoft\\Windows\\Notifications\\wpndatabase.db";

        wchar_t tempPath[MAX_PATH]{};
        GetTempPathW(MAX_PATH, tempPath);
        tempDir_ = std::wstring(tempPath) + L"notificationsyou3_cache";
        CreateDirectoryW(tempDir_.c_str(), nullptr);
        return true;
    }

    std::vector<NotificationItem> PollNew() {
        std::vector<NotificationItem> result;
        if (!sql_.dll || dbPath_.empty()) return result;

        FileStamp stamp{};
        if (!GetStamp(stamp)) return result;
        if (initialized_ && stamp == lastStamp_) return result;

        std::wstring tempDb = CopyDbToTemp();
        if (tempDb.empty()) return result;

        WinSqliteApi::sqlite3* db = nullptr;
        std::string utf8Path = WideToUtf8(tempDb);
        if (sql_.open_v2(utf8Path.c_str(), &db, 1, nullptr) != 0 || !db) {
            if (db) sql_.close(db);
            return result;
        }

        if (!initialized_) {
            WinSqliteApi::sqlite3_stmt* st = nullptr;
            if (sql_.prepare_v2(db, "SELECT Id, ArrivalTime FROM Notification", -1, &st, nullptr) == 0 && st) {
                while (sql_.step(st) == 100) {
                    int64_t id = sql_.column_int64(st, 0);
                    int64_t arr = sql_.column_int64(st, 1);
                    seenIds_.insert(id);
                    if (id > lastId_) lastId_ = id;
                    if (arr > startArrivalTime_) startArrivalTime_ = arr;
                }
                sql_.finalize(st);
            }
            RefreshHandlerNames(db);
            initialized_ = true;
            lastStamp_ = stamp;
            sql_.close(db);
            return result;
        }

        int64_t currentMaxId = 0;
        {
            WinSqliteApi::sqlite3_stmt* st = nullptr;
            if (sql_.prepare_v2(db, "SELECT COALESCE(MAX(Id), 0) FROM Notification", -1, &st, nullptr) == 0 && st) {
                if (sql_.step(st) == 100) currentMaxId = sql_.column_int64(st, 0);
                sql_.finalize(st);
            }
        }
        if (currentMaxId < lastId_) {
            seenIds_.clear();
            lastId_ = currentMaxId;
            lastStamp_ = stamp;
            sql_.close(db);
            return result;
        }

        RefreshHandlerNames(db);

        char query[512]{};
        std::snprintf(
            query,
            sizeof(query),
            "SELECT n.Id, n.ArrivalTime, n.Payload, h.PrimaryId, h.RecordId "
            "FROM Notification n "
            "LEFT JOIN NotificationHandler h ON n.HandlerId = h.RecordId "
            "WHERE n.Id > %lld AND n.Type = 'toast' "
            "ORDER BY n.Id ASC",
            static_cast<long long>(lastId_)
        );

        WinSqliteApi::sqlite3_stmt* st = nullptr;
        if (sql_.prepare_v2(db, query, -1, &st, nullptr) == 0 && st) {
            while (sql_.step(st) == 100) {
                int64_t id = sql_.column_int64(st, 0);
                int64_t arrival = sql_.column_int64(st, 1);
                if (id > lastId_) lastId_ = id;

                if (seenIds_.find(id) != seenIds_.end()) continue;
                seenIds_.insert(id);

                if (arrival > 0 && startArrivalTime_ > 0 && arrival < startArrivalTime_) continue;

                const void* blob = sql_.column_blob(st, 2);
                int blobBytes = sql_.column_bytes(st, 2);
                std::string payload;
                if (blob && blobBytes > 0) {
                    payload.assign(reinterpret_cast<const char*>(blob), static_cast<size_t>(blobBytes));
                }

                const unsigned char* pidPtr = sql_.column_text(st, 3);
                std::wstring primaryId = pidPtr ? Utf8ToWide(reinterpret_cast<const char*>(pidPtr)) : L"";
                int64_t handlerId = sql_.column_int64(st, 4);

                NotificationItem item{};
                if (BuildItem(payload, primaryId, handlerId, item)) {
                    result.push_back(std::move(item));
                }
            }
            sql_.finalize(st);
        }

        if (seenIds_.size() > 8000) seenIds_.clear();

        lastStamp_ = stamp;
        sql_.close(db);
        return result;
    }

private:
    struct FileStamp {
        uint64_t dbTime = 0, dbSize = 0, walTime = 0, walSize = 0;
        bool operator==(const FileStamp& o) const {
            return dbTime == o.dbTime && dbSize == o.dbSize && walTime == o.walTime && walSize == o.walSize;
        }
    };

    bool GetStamp(FileStamp& out) const {
        WIN32_FILE_ATTRIBUTE_DATA fad{};
        if (!GetFileAttributesExW(dbPath_.c_str(), GetFileExInfoStandard, &fad)) return false;
        out.dbTime = (static_cast<uint64_t>(fad.ftLastWriteTime.dwHighDateTime) << 32) | fad.ftLastWriteTime.dwLowDateTime;
        out.dbSize = (static_cast<uint64_t>(fad.nFileSizeHigh) << 32) | fad.nFileSizeLow;

        std::wstring wal = dbPath_ + L"-wal";
        WIN32_FILE_ATTRIBUTE_DATA wad{};
        if (GetFileAttributesExW(wal.c_str(), GetFileExInfoStandard, &wad)) {
            out.walTime = (static_cast<uint64_t>(wad.ftLastWriteTime.dwHighDateTime) << 32) | wad.ftLastWriteTime.dwLowDateTime;
            out.walSize = (static_cast<uint64_t>(wad.nFileSizeHigh) << 32) | wad.nFileSizeLow;
        }
        return true;
    }

    std::wstring CopyDbToTemp() const {
        std::wstring dst = tempDir_ + L"\\wpndatabase.db";
        if (!CopyFileW(dbPath_.c_str(), dst.c_str(), FALSE)) return L"";
        for (const wchar_t* suf : { L"-wal", L"-shm" }) {
            std::wstring s = dbPath_ + suf;
            std::wstring d = dst + suf;
            if (GetFileAttributesW(s.c_str()) != INVALID_FILE_ATTRIBUTES) {
                CopyFileW(s.c_str(), d.c_str(), FALSE);
            } else {
                DeleteFileW(d.c_str());
            }
        }
        return dst;
    }

    void RefreshHandlerNames(WinSqliteApi::sqlite3* db) {
        WinSqliteApi::sqlite3_stmt* st = nullptr;
        if (sql_.prepare_v2(db, "PRAGMA table_info(HandlerAssets)", -1, &st, nullptr) != 0 || !st) return;

        std::vector<std::string> cols;
        while (sql_.step(st) == 100) {
            const unsigned char* name = sql_.column_text(st, 1);
            if (name) cols.emplace_back(reinterpret_cast<const char*>(name));
        }
        sql_.finalize(st);
        if (cols.size() < 3) return;

        std::string hidCol = cols[0], keyCol = cols[1], valCol = cols[2];
        for (const auto& c : cols) {
            std::wstring lc = ToLower(Utf8ToWide(c));
            if (lc.find(L"handler") != std::wstring::npos) hidCol = c;
            else if (lc.find(L"key") != std::wstring::npos) keyCol = c;
            else if (lc.find(L"val") != std::wstring::npos) valCol = c;
        }

        std::string q = "SELECT \"" + hidCol + "\", \"" + keyCol + "\", \"" + valCol + "\" FROM HandlerAssets";
        if (sql_.prepare_v2(db, q.c_str(), -1, &st, nullptr) != 0 || !st) return;

        while (sql_.step(st) == 100) {
            int64_t hid = sql_.column_int64(st, 0);
            const unsigned char* kPtr = sql_.column_text(st, 1);
            const unsigned char* vPtr = sql_.column_text(st, 2);
            if (!kPtr || !vPtr) continue;
            std::wstring k = ToLower(Utf8ToWide(reinterpret_cast<const char*>(kPtr)));
            std::wstring v = Utf8ToWide(reinterpret_cast<const char*>(vPtr));

            if (k.find(L"displayname") != std::wstring::npos && !v.empty() && v.rfind(L"@{", 0) != 0) {
                handlerNames_[hid] = v;
            }
        }
        sql_.finalize(st);
    }

    bool BuildItem(const std::string& payload, const std::wstring& primaryId, int64_t handlerId, NotificationItem& out) {
        size_t xmlStart = payload.find('<');
        if (xmlStart == std::string::npos) return false;

        std::vector<std::wstring> texts;
        if (!ParseToastXml(payload.substr(xmlStart), texts)) return false;

        std::wstring assetName;
        auto it = handlerNames_.find(handlerId);
        if (it != handlerNames_.end()) assetName = it->second;

        out.theme = ResolveAppTheme(primaryId, assetName);
        out.appLabel = assetName.empty() ? out.theme.displayName : assetName;
        out.primaryId = primaryId;

        if (texts.size() == 1) {
            out.title = out.appLabel;
            out.body = texts[0];
        } else {
            out.title = texts[0];
            out.body = texts[1];
            for (size_t i = 2; i < texts.size(); ++i) {
                out.body += L"\n" + texts[i];
            }
        }
        return true;
    }

    WinSqliteApi sql_;
    std::wstring dbPath_;
    std::wstring tempDir_;
    FileStamp lastStamp_{};
    int64_t lastId_ = 0;
    int64_t startArrivalTime_ = 0;
    bool initialized_ = false;
    std::unordered_set<int64_t> seenIds_;
    std::unordered_map<int64_t, std::wstring> handlerNames_;
};

// =============================================================================
// Карточка уведомления (Чистый чёрный фон, рамка в цвет приложения, таймер)
// =============================================================================
class NotificationManager;

class NotificationCard {
public:
    NotificationItem item;
    HWND hwnd = nullptr;

    float cardHeightDip = 90.0f;
    int winPxW = 0;
    int winPxH = 0;
    UINT dpi = 96;
    float scale = 1.0f;

    int targetCardLeftPx = 0;
    int targetCardTopPx = 0;
    float animStartY = 0.0f;
    float animCurrentY = 0.0f;
    float animTargetY = 0.0f;
    double posAnimStartMs = 0.0;
    double posAnimDurMs = 340.0;
    bool isEntranceAnim = true;

    double createdMs = 0.0;
    double closeStartMs = 0.0;
    double totalMs = DEFAULT_DURATION_MS;
    double remainingMs = DEFAULT_DURATION_MS;
    bool hoverBonusGiven = false;
    bool isHovered = false;
    bool isCloseBtnHovered = false;
    bool isClosing = false;
    bool readyToRemove = false;

    NotificationCard(NotificationItem it, NotificationManager* mgr)
        : item(std::move(it)), manager_(mgr) {}

    ~NotificationCard() {
        CleanupResources();
        if (hwnd) {
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
            DestroyWindow(hwnd);
            hwnd = nullptr;
        }
    }

    bool Init(
        HINSTANCE hInst,
        ID2D1Factory* d2dFactory,
        IDWriteFactory* dwriteFactory,
        int targetLeftPx,
        int targetTopPx,
        UINT screenDpi
    );

    void SetSlotTarget(int newLeftPx, int newTopPx);
    void StartDismiss();
    void UpdateFrame(double nowMs, double dtMs);

    static LRESULT CALLBACK WndProc(HWND h, UINT msg, WPARAM wParam, LPARAM lParam);

private:
    NotificationManager* manager_ = nullptr;
    ID2D1Factory* d2dFactory_ = nullptr;
    IDWriteFactory* dwriteFactory_ = nullptr;

    HDC memDC_ = nullptr;
    HBITMAP dibBmp_ = nullptr;
    HGDIOBJ oldObj_ = nullptr;
    ID2D1DCRenderTarget* rt_ = nullptr;
    ID2D1StrokeStyle* roundCapStyle_ = nullptr;

    ID2D1SolidColorBrush* solidBrush_ = nullptr;
    ID2D1LinearGradientBrush* borderBrush_ = nullptr;

    IDWriteTextFormat* fmtApp_ = nullptr;
    IDWriteTextFormat* fmtStatus_ = nullptr;
    IDWriteTextFormat* fmtTitle_ = nullptr;
    IDWriteTextFormat* fmtBody_ = nullptr;
    IDWriteTextLayout* layoutApp_ = nullptr;
    IDWriteTextLayout* layoutTitle_ = nullptr;
    IDWriteTextLayout* layoutBody_ = nullptr;

    float chipWidthDip_ = 80.0f;
    int lastRenderedSecTenths_ = -1;
    bool lastRenderedHover_ = false;
    bool lastRenderedCloseHover_ = false;
    bool lastRenderedBonus_ = false;
    bool hasRenderedOnce_ = false;

    void CleanupResources();
    void CreateRenderTargetAndCache();
    void RenderContent(float opacity);
    void PresentOnly(float opacity);

    D2D1_RECT_F CloseBtnRectDip() const {
        return D2D1_RECT_F{
            CARD_PAD_DIP + CARD_WIDTH_DIP - 38.0f,
            CARD_PAD_DIP + 12.0f,
            CARD_PAD_DIP + CARD_WIDTH_DIP - 14.0f,
            CARD_PAD_DIP + 36.0f
        };
    }
};

// =============================================================================
// Менеджер стека и системный трей
// =============================================================================
class NotificationManager {
public:
    HINSTANCE hInst = nullptr;
    HWND msgHwnd = nullptr;
    NOTIFYICONDATAW nid{};
    HICON trayIcon = nullptr;

    ID2D1Factory* d2dFactory = nullptr;
    IDWriteFactory* dwriteFactory = nullptr;

    WindowsNotificationWatcher watcher;
    std::vector<NotificationCard*> activeCards;
    std::deque<NotificationItem> queue;
    std::vector<NotificationItem> demoPending;

    std::unordered_map<uint64_t, double> recentSignatures;
    std::unordered_set<std::wstring> silencedInSession;
    bool hideStockBanners = false;

    double lastTickMs = 0.0;

    bool Init(HINSTANCE inst) {
        hInst = inst;
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

        D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory), nullptr, reinterpret_cast<void**>(&d2dFactory));
        DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(&dwriteFactory));

        hideStockBanners = ReadHideStockBannersSetting();
        watcher.Init();

        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = ManagerWndProc;
        wc.hInstance = hInst;
        wc.lpszClassName = L"NotificationsYou3ManagerClass";
        RegisterClassExW(&wc);

        WNDCLASSEXW cwc{};
        cwc.cbSize = sizeof(cwc);
        cwc.lpfnWndProc = NotificationCard::WndProc;
        cwc.hInstance = hInst;
        cwc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        cwc.lpszClassName = L"NotificationsYou3CardClass";
        RegisterClassExW(&cwc);

        msgHwnd = CreateWindowExW(0, wc.lpszClassName, L"NotificationsYou3Manager", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, hInst, this);
        SetupTrayIcon();

        lastTickMs = NowMs();
        SetTimer(msgHwnd, ID_TRAY_TIMER_POLL, POLL_INTERVAL_MS, nullptr);
        return true;
    }

    void Shutdown() {
        KillTimer(msgHwnd, ID_TRAY_TIMER_POLL);
        KillTimer(msgHwnd, ID_TRAY_TIMER_DEMO);

        for (auto* c : activeCards) delete c;
        activeCards.clear();

        Shell_NotifyIconW(NIM_DELETE, &nid);
        if (trayIcon) DestroyIcon(trayIcon);
        if (dwriteFactory) dwriteFactory->Release();
        if (d2dFactory) d2dFactory->Release();
        CoUninitialize();
    }

    void Push(NotificationItem item, bool checkDedup = true) {
        double now = NowMs();

        if (hideStockBanners && !item.primaryId.empty()) {
            if (silencedInSession.find(item.primaryId) == silencedInSession.end()) {
                silencedInSession.insert(item.primaryId);
                SetAppBannerHidden(item.primaryId, true);
            }
        }

        if (checkDedup) {
            for (auto it = recentSignatures.begin(); it != recentSignatures.end();) {
                if (now - it->second > 10000.0) it = recentSignatures.erase(it);
                else ++it;
            }
            uint64_t sig = HashString64(item.appLabel + L"\n" + item.title + L"\n" + item.body);
            auto found = recentSignatures.find(sig);
            if (found != recentSignatures.end() && (now - found->second) < DEDUP_WINDOW_MS) {
                return;
            }
            recentSignatures[sig] = now;
        }

        if (activeCards.size() >= MAX_VISIBLE_CARDS) {
            queue.push_back(std::move(item));
            return;
        }

        RECT monRc{};
        UINT dpi = GetPrimaryMonitorInfo(monRc);
        float scale = static_cast<float>(dpi) / 96.0f;

        int cardWpx = static_cast<int>(std::round(CARD_WIDTH_DIP * scale));
        int leftPx = monRc.left + (monRc.right - monRc.left - cardWpx) / 2;
        int topPx = ComputeSlotTopPx(activeCards.size(), monRc, scale);

        auto* card = new NotificationCard(std::move(item), this);
        if (!card->Init(hInst, d2dFactory, dwriteFactory, leftPx, topPx, dpi)) {
            delete card;
            return;
        }
        activeCards.push_back(card);
    }

    void OnAnimTick() {
        double now = NowMs();
        double dt = std::min(32.0, std::max(0.0, now - lastTickMs));
        lastTickMs = now;

        bool removedAny = false;
        for (size_t i = 0; i < activeCards.size();) {
            activeCards[i]->UpdateFrame(now, dt);
            if (activeCards[i]->readyToRemove) {
                delete activeCards[i];
                activeCards.erase(activeCards.begin() + static_cast<ptrdiff_t>(i));
                removedAny = true;
            } else {
                ++i;
            }
        }

        if (removedAny) {
            Relayout();
            while (!queue.empty() && activeCards.size() < MAX_VISIBLE_CARDS) {
                NotificationItem next = std::move(queue.front());
                queue.pop_front();
                Push(std::move(next), false);
            }
        }
    }

private:
    static UINT GetPrimaryMonitorInfo(RECT& outRc) {
        HMONITOR mon = MonitorFromPoint(POINT{ 0, 0 }, MONITOR_DEFAULTTOPRIMARY);
        MONITORINFO mi{};
        mi.cbSize = sizeof(mi);
        GetMonitorInfoW(mon, &mi);
        outRc = mi.rcMonitor;

        UINT dpi = 96;
        if (HMODULE user32 = GetModuleHandleW(L"user32.dll")) {
            using FnGetDpiForSystem = UINT (WINAPI*)();
            if (auto fn = reinterpret_cast<FnGetDpiForSystem>(GetProcAddress(user32, "GetDpiForSystem"))) {
                dpi = fn();
            }
        }
        return dpi ? dpi : 96;
    }

    int ComputeSlotTopPx(size_t index, const RECT& monRc, float scale) const {
        float yDip = TOP_MARGIN_DIP;
        for (size_t i = 0; i < index && i < activeCards.size(); ++i) {
            yDip += activeCards[i]->cardHeightDip + STACK_GAP_DIP;
        }
        return monRc.top + static_cast<int>(std::round(yDip * scale));
    }

    void Relayout() {
        RECT monRc{};
        UINT dpi = GetPrimaryMonitorInfo(monRc);
        float scale = static_cast<float>(dpi) / 96.0f;
        int cardWpx = static_cast<int>(std::round(CARD_WIDTH_DIP * scale));
        int leftPx = monRc.left + (monRc.right - monRc.left - cardWpx) / 2;

        for (size_t i = 0; i < activeCards.size(); ++i) {
            int topPx = ComputeSlotTopPx(i, monRc, scale);
            activeCards[i]->SetSlotTarget(leftPx, topPx);
        }
    }

    void SetupTrayIcon() {
        const int sz = 32;
        HDC scDC = GetDC(nullptr);
        BITMAPINFO bmi{};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = sz;
        bmi.bmiHeader.biHeight = -sz;
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;
        uint8_t* bits = nullptr;
        HBITMAP colorBmp = CreateDIBSection(scDC, &bmi, DIB_RGB_COLORS, reinterpret_cast<void**>(&bits), nullptr, 0);
        HBITMAP maskBmp = CreateBitmap(sz, sz, 1, 1, nullptr);

        if (bits) {
            for (int y = 0; y < sz; ++y) {
                for (int x = 0; x < sz; ++x) {
                    float dx = std::max(0.0f, std::abs(x - 15.5f) - 7.5f);
                    float dy = std::max(0.0f, std::abs(y - 15.5f) - 7.5f);
                    float d = std::sqrt(dx * dx + dy * dy) - 6.0f;
                    float a = std::clamp(0.5f - d, 0.0f, 1.0f);

                    float t = (x + y) / 62.0f;
                    uint8_t r = static_cast<uint8_t>((56 * (1.0f - t) + 88 * t) * a);
                    uint8_t g = static_cast<uint8_t>((189 * (1.0f - t) + 101 * t) * a);
                    uint8_t b = static_cast<uint8_t>((248 * (1.0f - t) + 242 * t) * a);

                    float cx = x - 15.5f, cy = y - 15.5f;
                    if (cx * cx + cy * cy < 20.0f) {
                        r = static_cast<uint8_t>(255 * a);
                        g = static_cast<uint8_t>(255 * a);
                        b = static_cast<uint8_t>(255 * a);
                    }
                    uint8_t* p = bits + (y * sz + x) * 4;
                    p[0] = b; p[1] = g; p[2] = r; p[3] = static_cast<uint8_t>(a * 255.0f);
                }
            }
        }
        ReleaseDC(nullptr, scDC);

        ICONINFO ii{};
        ii.fIcon = TRUE;
        ii.hbmColor = colorBmp;
        ii.hbmMask = maskBmp;
        trayIcon = CreateIconIndirect(&ii);
        DeleteObject(colorBmp);
        DeleteObject(maskBmp);

        nid.cbSize = sizeof(nid);
        nid.hWnd = msgHwnd;
        nid.uID = 1;
        nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
        nid.uCallbackMessage = WM_TRAYICON;
        nid.hIcon = trayIcon;
        wcsncpy_s(nid.szTip, L"NotificationsYou3", _TRUNCATE);
        Shell_NotifyIconW(NIM_ADD, &nid);
    }

    void ShowTrayMenu() {
        HMENU menu = CreatePopupMenu();
        AppendMenuW(menu, MF_STRING, CMD_TEST_DISCORD,  L"\x0422\x0435\x0441\x0442: Discord (\x0441\x0438\x043D\x044F\x044F \x0440\x0430\x043C\x043A\x0430)");
        AppendMenuW(menu, MF_STRING, CMD_TEST_TELEGRAM, L"\x0422\x0435\x0441\x0442: Telegram (\x0433\x043E\x043B\x0443\x0431\x0430\x044F \x0440\x0430\x043C\x043A\x0430)");
        AppendMenuW(menu, MF_STRING, CMD_TEST_FIREFOX,  L"\x0422\x0435\x0441\x0442: Firefox (\x043E\x0440\x0430\x043D\x0436\x0435\x0432\x0430\x044F \x0440\x0430\x043C\x043A\x0430)");
        AppendMenuW(menu, MF_STRING, CMD_TEST_SPOTIFY,  L"\x0422\x0435\x0441\x0442: Spotify (\x0437\x0435\x043B\x0451\x043D\x0430\x044F \x0440\x0430\x043C\x043A\x0430)");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING, CMD_TEST_DEMO,     L"\x0414\x0435\x043C\x043E-\x0441\x0435\x0440\x0438\x044F (\x0432\x0441\x0435 \x0441\x0440\x0430\x0437\x0443)");
        AppendMenuW(menu, MF_STRING | (hideStockBanners ? MF_CHECKED : MF_UNCHECKED), CMD_TOGGLE_HIDE_BANNERS, L"\x0421\x043A\x0440\x044B\x0432\x0430\x0442\x044C \x0441\x0442\x0430\x043D\x0434\x0430\x0440\x0442\x043D\x044B\x0435 \x0431\x0430\x043D\x043D\x0435\x0440\x044B Windows");
        AppendMenuW(menu, MF_STRING, CMD_WIN_SETTINGS,  L"\x041D\x0430\x0441\x0442\x0440\x043E\x0439\x043A\x0438 \x0443\x0432\x0435\x0434\x043E\x043C\x043B\x0435\x043D\x0438\x0439 Windows...");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING, CMD_EXIT,          L"\x0412\x044B\x0445\x043E\x0434");

        POINT pt{};
        GetCursorPos(&pt);
        SetForegroundWindow(msgHwnd);
        TrackPopupMenuEx(menu, TPM_RIGHTALIGN | TPM_BOTTOMALIGN, pt.x, pt.y, msgHwnd, nullptr);
        PostMessageW(msgHwnd, WM_NULL, 0, 0);
        DestroyMenu(menu);
    }

    static LRESULT CALLBACK ManagerWndProc(HWND h, UINT msg, WPARAM wParam, LPARAM lParam) {
        auto* self = reinterpret_cast<NotificationManager*>(GetWindowLongPtrW(h, GWLP_USERDATA));
        if (msg == WM_NCCREATE) {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
            self = reinterpret_cast<NotificationManager*>(cs->lpCreateParams);
            SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
            return TRUE;
        }
        if (!self) return DefWindowProcW(h, msg, wParam, lParam);

        switch (msg) {
        case WM_CLOSE:
            PostQuitMessage(0);
            return 0;

        case WM_TIMER:
            if (wParam == ID_TRAY_TIMER_POLL) {
                for (auto& item : self->watcher.PollNew()) {
                    self->Push(std::move(item), true);
                }
            } else if (wParam == ID_TRAY_TIMER_DEMO) {
                if (!self->demoPending.empty()) {
                    NotificationItem next = std::move(self->demoPending.front());
                    self->demoPending.erase(self->demoPending.begin());
                    self->Push(std::move(next), false);
                }
                if (self->demoPending.empty()) KillTimer(h, ID_TRAY_TIMER_DEMO);
            }
            return 0;

        case WM_TRAYICON:
            if (LOWORD(lParam) == WM_RBUTTONUP || LOWORD(lParam) == WM_LBUTTONUP) {
                self->ShowTrayMenu();
            }
            return 0;

        case WM_COMMAND:
            switch (LOWORD(wParam)) {
            case CMD_TEST_DISCORD:
                self->Push(NotificationItem{ L"Alex \x2022 #general", L"\x0417\x0430\x043B\x0435\x0442\x0430\x0439 \x0432 \x0433\x043E\x043B\x043E\x0441\x043E\x0432\x043E\x0439 \x043A\x0430\x043D\x0430\x043B, \x043C\x044B \x0443\x0436\x0435 \x043D\x0430\x0447\x0430\x043B\x0438 \x043A\x0430\x0442\x043A\x0443!", *FindThemeByKey(L"discord"), L"Discord", L"" }, false);
                break;
            case CMD_TEST_TELEGRAM:
                self->Push(NotificationItem{ L"\x041C\x0430\x0440\x0438\x044F", L"\x0421\x043A\x0438\x043D\x0443\x043B\x0430 \x0430\x0440\x0445\x0438\x0432 \x0441 \x043C\x0430\x043A\x0435\x0442\x0430\x043C\x0438, \x043F\x043E\x0441\x043C\x043E\x0442\x0440\x0438 \x043A\x0430\x043A \x0431\x0443\x0434\x0435\x0442 \x0432\x0440\x0435\x043C\x044F \xD83D\xDE42", *FindThemeByKey(L"telegram"), L"Telegram", L"" }, false);
                break;
            case CMD_TEST_FIREFOX:
                self->Push(NotificationItem{ L"\x0417\x0430\x0433\x0440\x0443\x0437\x043A\x0430 \x0437\x0430\x0432\x0435\x0440\x0448\x0435\x043D\x0430", L"\x0424\x0430\x0439\x043B notificationsyou3-theme.zip \x0443\x0441\x043F\x0435\x0448\x043D\x043E \x0441\x043A\x0430\x0447\x0430\x043D.", *FindThemeByKey(L"firefox"), L"Firefox", L"" }, false);
                break;
            case CMD_TEST_SPOTIFY:
                self->Push(NotificationItem{ L"\x0421\x0435\x0439\x0447\x0430\x0441 \x0438\x0433\x0440\x0430\x0435\x0442", L"M83 \x2014 Midnight City \x2022 Hurry Up, We're Dreaming", *FindThemeByKey(L"spotify"), L"Spotify", L"" }, false);
                break;
            case CMD_TEST_DEMO:
                self->demoPending = {
                    { L"Alex \x2022 #dev", L"\x041D\x043E\x0432\x044B\x0439 \x0431\x0438\x043B\x0434 \x0437\x0430\x0434\x0435\x043F\x043B\x043E\x0435\x043D \x0431\x0435\x0437 \x043E\x0448\x0438\x0431\x043E\x043A!", *FindThemeByKey(L"discord"), L"Discord", L"" },
                    { L"\x0418\x0437\x0431\x0440\x0430\x043D\x043D\x043E\x0435", L"\x041D\x0430\x0432\x0435\x0434\x0438\x0442\x0435 \x043A\x0443\x0440\x0441\x043E\x0440, \x0447\x0442\x043E\x0431\x044B \x043F\x0440\x0438\x0431\x0430\x0432\x0438\x0442\x044C +5 \x0441\x0435\x043A\x0443\x043D\x0434.", *FindThemeByKey(L"telegram"), L"Telegram", L"" },
                    { L"Firefox Update", L"\x0414\x043E\x0441\x0442\x0443\x043F\x043D\x043E \x043E\x0431\x043D\x043E\x0432\x043B\x0435\x043D\x0438\x0435 \x0431\x0435\x0437\x043E\x043F\x0430\x0441\x043D\x043E\x0441\x0442\x0438 \x0431\x0440\x0430\x0443\x0437\x0435\x0440\x0430.", *FindThemeByKey(L"firefox"), L"Firefox", L"" }
                };
                SetTimer(h, ID_TRAY_TIMER_DEMO, 240, nullptr);
                break;
            case CMD_TOGGLE_HIDE_BANNERS:
                self->hideStockBanners = !self->hideStockBanners;
                self->silencedInSession.clear();
                SetHideStockBannersAll(self->hideStockBanners);
                break;
            case CMD_WIN_SETTINGS:
                ShellExecuteW(nullptr, L"open", L"ms-settings:notifications", nullptr, nullptr, SW_SHOWNORMAL);
                break;
            case CMD_EXIT:
                PostQuitMessage(0);
                break;
            }
            return 0;
        }
        return DefWindowProcW(h, msg, wParam, lParam);
    }
};

// =============================================================================
// Реализация NotificationCard (Чистый чёрный фон, рамка в цвет приложения, таймер)
// =============================================================================
bool NotificationCard::Init(
    HINSTANCE hInst,
    ID2D1Factory* d2dFactory,
    IDWriteFactory* dwriteFactory,
    int targetLeftPx,
    int targetTopPx,
    UINT screenDpi
) {
    d2dFactory_ = d2dFactory;
    dwriteFactory_ = dwriteFactory;
    dpi = screenDpi;
    scale = static_cast<float>(dpi) / 96.0f;

    dwriteFactory_->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 11.0f, L"", &fmtApp_);
    dwriteFactory_->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_MEDIUM,    DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 10.8f, L"", &fmtStatus_);
    dwriteFactory_->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_BOLD,      DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 13.8f, L"", &fmtTitle_);
    dwriteFactory_->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_REGULAR,   DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 12.4f, L"", &fmtBody_);

    if (fmtApp_) {
        fmtApp_->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        fmtApp_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
        fmtApp_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    }
    if (fmtStatus_) {
        fmtStatus_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    }
    if (fmtTitle_) {
        fmtTitle_->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        IDWriteInlineObject* ellipsis = nullptr;
        if (SUCCEEDED(dwriteFactory_->CreateEllipsisTrimmingSign(fmtTitle_, &ellipsis)) && ellipsis) {
            DWRITE_TRIMMING trim{ DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0 };
            fmtTitle_->SetTrimming(&trim, ellipsis);
            ellipsis->Release();
        }
    }
    if (fmtBody_) {
        fmtBody_->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);
    }

    D2D1_STROKE_STYLE_PROPERTIES ssp{};
    ssp.startCap = D2D1_CAP_STYLE_ROUND;
    ssp.endCap = D2D1_CAP_STYLE_ROUND;
    d2dFactory_->CreateStrokeStyle(&ssp, nullptr, 0, &roundCapStyle_);

    const float textMaxW = CARD_WIDTH_DIP - 40.0f;

    const std::wstring& appName = item.appLabel.empty() ? item.theme.displayName : item.appLabel;
    if (fmtApp_) {
        dwriteFactory_->CreateTextLayout(appName.c_str(), static_cast<UINT32>(appName.size()), fmtApp_, 180.0f, 20.0f, &layoutApp_);
        if (layoutApp_) {
            DWRITE_TEXT_METRICS tm{};
            if (SUCCEEDED(layoutApp_->GetMetrics(&tm))) {
                chipWidthDip_ = std::min(180.0f, tm.widthIncludingTrailingWhitespace) + 18.0f;
                layoutApp_->SetMaxWidth(chipWidthDip_);
            }
        }
    }
    if (fmtTitle_) {
        dwriteFactory_->CreateTextLayout(item.title.c_str(), static_cast<UINT32>(item.title.size()), fmtTitle_, textMaxW, 22.0f, &layoutTitle_);
    }

    float bodyLinesH = 18.0f;
    if (fmtBody_) {
        if (SUCCEEDED(dwriteFactory_->CreateTextLayout(item.body.c_str(), static_cast<UINT32>(item.body.size()), fmtBody_, textMaxW, 120.0f, &layoutBody_)) && layoutBody_) {
            DWRITE_TEXT_METRICS tm{};
            if (SUCCEEDED(layoutBody_->GetMetrics(&tm))) {
                bodyLinesH = std::clamp(tm.height, 18.0f, 58.0f);
            }
        }
    }

    cardHeightDip = std::max(82.0f, 70.0f + bodyLinesH);

    winPxW = static_cast<int>(std::ceil((CARD_WIDTH_DIP + CARD_PAD_DIP * 2.0f) * scale));
    winPxH = static_cast<int>(std::ceil((cardHeightDip + CARD_PAD_DIP * 2.0f) * scale));

    targetCardLeftPx = targetLeftPx;
    targetCardTopPx = targetTopPx;
    animStartY = static_cast<float>(targetTopPx) - 96.0f * scale;
    animCurrentY = animStartY;
    animTargetY = static_cast<float>(targetTopPx);

    createdMs = NowMs();
    posAnimStartMs = createdMs;
    posAnimDurMs = 340.0;
    isEntranceAnim = true;

    int winX = targetLeftPx - static_cast<int>(std::round(CARD_PAD_DIP * scale));
    int winY = static_cast<int>(std::round(animCurrentY)) - static_cast<int>(std::round(CARD_PAD_DIP * scale));

    hwnd = CreateWindowExW(
        WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
        L"NotificationsYou3CardClass",
        L"",
        WS_POPUP,
        winX, winY, winPxW, winPxH,
        nullptr, nullptr, hInst, this
    );
    if (!hwnd) return false;

    CreateRenderTargetAndCache();
    RenderContent(0.0f);
    ShowWindow(hwnd, SW_SHOWNOACTIVATE);
    return true;
}

void NotificationCard::CreateRenderTargetAndCache() {
    HDC screenDC = GetDC(nullptr);
    memDC_ = CreateCompatibleDC(screenDC);

    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = winPxW;
    bmi.bmiHeader.biHeight = -winPxH;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void* dummy = nullptr;
    dibBmp_ = CreateDIBSection(screenDC, &bmi, DIB_RGB_COLORS, &dummy, nullptr, 0);
    oldObj_ = SelectObject(memDC_, dibBmp_);
    ReleaseDC(nullptr, screenDC);

    D2D1_RENDER_TARGET_PROPERTIES props{
        D2D1_RENDER_TARGET_TYPE_DEFAULT,
        D2D1_PIXEL_FORMAT{ DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED },
        static_cast<float>(dpi), static_cast<float>(dpi),
        D2D1_RENDER_TARGET_USAGE_NONE,
        D2D1_FEATURE_LEVEL_DEFAULT
    };
    if (FAILED(d2dFactory_->CreateDCRenderTarget(&props, &rt_)) || !rt_) return;

    rt_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    RECT rc{ 0, 0, winPxW, winPxH };
    rt_->BindDC(memDC_, &rc);

    rt_->CreateSolidColorBrush(D2D1_COLOR_F{ 0, 0, 0, 1 }, &solidBrush_);

    const D2D1_RECT_F cardRc{ CARD_PAD_DIP, CARD_PAD_DIP, CARD_PAD_DIP + CARD_WIDTH_DIP, CARD_PAD_DIP + cardHeightDip };
    const D2D1_BRUSH_PROPERTIES identityBp{ 1.0f, D2D1_MATRIX_3X2_F{ 1,0,0,1,0,0 } };

    // Градиент рамки в цвет приложения
    D2D1_GRADIENT_STOP stops[2]{
        { 0.0f, ColorFromRgb(item.theme.borderLightRgb, 1.0f) },
        { 1.0f, ColorFromRgb(item.theme.borderRgb, 1.0f) }
    };
    ID2D1GradientStopCollection* gsc = nullptr;
    if (SUCCEEDED(rt_->CreateGradientStopCollection(stops, 2, D2D1_GAMMA_2_2, D2D1_EXTEND_MODE_CLAMP, &gsc)) && gsc) {
        D2D1_LINEAR_GRADIENT_BRUSH_PROPERTIES lgbp{ D2D1_POINT_2F{ cardRc.left, cardRc.top }, D2D1_POINT_2F{ cardRc.right, cardRc.bottom } };
        rt_->CreateLinearGradientBrush(&lgbp, &identityBp, gsc, &borderBrush_);
        gsc->Release();
    }
}

void NotificationCard::CleanupResources() {
    auto safeRel = [](auto*& p) { if (p) { p->Release(); p = nullptr; } };
    safeRel(solidBrush_);
    safeRel(borderBrush_);
    safeRel(roundCapStyle_);
    safeRel(layoutApp_);
    safeRel(layoutTitle_);
    safeRel(layoutBody_);
    safeRel(fmtApp_);
    safeRel(fmtStatus_);
    safeRel(fmtTitle_);
    safeRel(fmtBody_);
    safeRel(rt_);

    if (memDC_) {
        if (oldObj_) SelectObject(memDC_, oldObj_);
        if (dibBmp_) DeleteObject(dibBmp_);
        DeleteDC(memDC_);
        memDC_ = nullptr;
        dibBmp_ = nullptr;
        oldObj_ = nullptr;
    }
}

void NotificationCard::SetSlotTarget(int newLeftPx, int newTopPx) {
    if (isClosing) return;
    targetCardLeftPx = newLeftPx;
    if (std::abs(static_cast<float>(newTopPx) - animTargetY) < 0.5f) return;

    animStartY = animCurrentY;
    animTargetY = static_cast<float>(newTopPx);
    posAnimStartMs = NowMs();
    posAnimDurMs = 240.0;
    isEntranceAnim = false;
}

void NotificationCard::StartDismiss() {
    if (isClosing) return;
    isClosing = true;
    closeStartMs = NowMs();
    animStartY = animCurrentY;
    animTargetY = animCurrentY - 48.0f * scale;
    posAnimStartMs = closeStartMs;
    posAnimDurMs = 220.0;
}

void NotificationCard::UpdateFrame(double nowMs, double dtMs) {
    if (!isClosing) {
        remainingMs -= dtMs;
        if (remainingMs <= 0.0) {
            remainingMs = 0.0;
            StartDismiss();
        }
    }

    float posT = static_cast<float>(std::clamp((nowMs - posAnimStartMs) / posAnimDurMs, 0.0, 1.0));
    float eased = isClosing ? EaseInCubic(posT) : (isEntranceAnim ? EaseOutQuint(posT) : EaseOutCubic(posT));
    animCurrentY = animStartY + (animTargetY - animStartY) * eased;

    float opacity = 1.0f;
    if (isClosing) {
        float closeT = static_cast<float>(std::clamp((nowMs - closeStartMs) / 210.0, 0.0, 1.0));
        opacity = 1.0f - EaseInCubic(closeT);
        if (closeT >= 1.0f) {
            readyToRemove = true;
            return;
        }
    } else {
        float enterT = static_cast<float>(std::clamp((nowMs - createdMs) / 200.0, 0.0, 1.0));
        opacity = EaseOutCubic(enterT);
    }

    int secTenths = static_cast<int>(std::ceil(std::max(0.0, remainingMs) / 100.0));

    bool needRedraw = !hasRenderedOnce_
        || (secTenths != lastRenderedSecTenths_)
        || (isHovered != lastRenderedHover_)
        || (isCloseBtnHovered != lastRenderedCloseHover_)
        || (hoverBonusGiven != lastRenderedBonus_);

    if (needRedraw) {
        lastRenderedSecTenths_ = secTenths;
        lastRenderedHover_ = isHovered;
        lastRenderedCloseHover_ = isCloseBtnHovered;
        lastRenderedBonus_ = hoverBonusGiven;
        hasRenderedOnce_ = true;
        RenderContent(opacity);
    } else {
        PresentOnly(opacity);
    }
}

void NotificationCard::RenderContent(float opacity) {
    if (!rt_ || !hwnd || !solidBrush_) return;

    rt_->BeginDraw();
    rt_->Clear(D2D1_COLOR_F{ 0.0f, 0.0f, 0.0f, 0.0f });

    const float pad = CARD_PAD_DIP;
    const D2D1_RECT_F cardRc{ pad, pad, pad + CARD_WIDTH_DIP, pad + cardHeightDip };
    const D2D1_ROUNDED_RECT cardRR{ cardRc, CORNER_RADIUS_DIP, CORNER_RADIUS_DIP };

    const uint32_t bRgb  = item.theme.borderRgb;
    const uint32_t blRgb = item.theme.borderLightRgb;

    // 1. Чистый чёрный однотонный фон без градиента
    solidBrush_->SetColor(ColorFromRgb(isHovered ? 0x101012 : 0x0A0A0A, 1.0f));
    rt_->FillRoundedRectangle(&cardRR, solidBrush_);

    // 2. Чёткое обрамление в цвет приложения
    if (borderBrush_) {
        rt_->DrawRoundedRectangle(&cardRR, borderBrush_, 2.2f, nullptr);
    }

    // 3. Верхняя строка: M3-пилюля приложения + маленький таймер + кнопка закрытия
    const float contentX = cardRc.left + 20.0f;
    const float contentRight = cardRc.right - 44.0f;

    const D2D1_RECT_F chipRc{ contentX, cardRc.top + 13.0f, contentX + chipWidthDip_, cardRc.top + 33.0f };
    const D2D1_ROUNDED_RECT chipRR{ chipRc, 10.0f, 10.0f };
    solidBrush_->SetColor(ColorFromRgb(bRgb, 0.24f));
    rt_->FillRoundedRectangle(&chipRR, solidBrush_);

    if (layoutApp_) {
        solidBrush_->SetColor(ColorFromRgb(blRgb, 1.0f));
        rt_->DrawTextLayout(D2D1_POINT_2F{ chipRc.left, chipRc.top }, layoutApp_, solidBrush_, D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }

    wchar_t statusBuf[48]{};
    double secLeft = std::max(0.0, remainingMs / 1000.0);
    if (hoverBonusGiven) {
        std::swprintf(statusBuf, _countof(statusBuf), L"+5\x0441 \x2022 %.1f\x0441", secLeft);
        solidBrush_->SetColor(ColorFromRgb(0x7DD3FC, 1.0f));
    } else {
        std::swprintf(statusBuf, _countof(statusBuf), L"%.1f\x0441", secLeft);
        solidBrush_->SetColor(D2D1_COLOR_F{ 0.78f, 0.82f, 0.88f, 0.65f });
    }
    if (fmtStatus_) {
        D2D1_RECT_F stRc{ chipRc.right + 10.0f, chipRc.top, contentRight, chipRc.bottom };
        rt_->DrawText(statusBuf, static_cast<UINT32>(wcslen(statusBuf)), fmtStatus_, &stRc, solidBrush_, D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }

    // Кнопка закрытия с векторным крестиком строго по центру круга
    const D2D1_RECT_F closeRc = CloseBtnRectDip();
    const float cx = (closeRc.left + closeRc.right) * 0.5f;
    const float cy = (closeRc.top + closeRc.bottom) * 0.5f;
    if (isHovered || isCloseBtnHovered) {
        D2D1_ELLIPSE ce{ D2D1_POINT_2F{ cx, cy }, 12.0f, 12.0f };
        solidBrush_->SetColor(D2D1_COLOR_F{ 1.0f, 1.0f, 1.0f, isCloseBtnHovered ? 0.22f : 0.11f });
        rt_->FillEllipse(&ce, solidBrush_);
        solidBrush_->SetColor(D2D1_COLOR_F{ 1.0f, 1.0f, 1.0f, 0.94f });
    } else {
        solidBrush_->SetColor(D2D1_COLOR_F{ 1.0f, 1.0f, 1.0f, 0.48f });
    }
    const float crossD = 4.0f;
    rt_->DrawLine(D2D1_POINT_2F{ cx - crossD, cy - crossD }, D2D1_POINT_2F{ cx + crossD, cy + crossD }, solidBrush_, 1.8f, roundCapStyle_);
    rt_->DrawLine(D2D1_POINT_2F{ cx + crossD, cy - crossD }, D2D1_POINT_2F{ cx - crossD, cy + crossD }, solidBrush_, 1.8f, roundCapStyle_);

    // 4. Заголовок и текст (без нижней полоски)
    const float titleY = chipRc.bottom + 5.0f;
    if (layoutTitle_) {
        solidBrush_->SetColor(D2D1_COLOR_F{ 0.98f, 0.98f, 1.0f, 0.98f });
        rt_->DrawTextLayout(D2D1_POINT_2F{ contentX, titleY }, layoutTitle_, solidBrush_, static_cast<D2D1_DRAW_TEXT_OPTIONS>(D2D1_DRAW_TEXT_OPTIONS_CLIP | 0x4));
    }
    if (layoutBody_) {
        solidBrush_->SetColor(D2D1_COLOR_F{ 0.84f, 0.87f, 0.92f, 0.86f });
        rt_->DrawTextLayout(D2D1_POINT_2F{ contentX, titleY + 21.0f }, layoutBody_, solidBrush_, static_cast<D2D1_DRAW_TEXT_OPTIONS>(D2D1_DRAW_TEXT_OPTIONS_CLIP | 0x4));
    }

    HRESULT hr = rt_->EndDraw();
    if (hr == D2DERR_RECREATE_TARGET) {
        if (rt_) { rt_->Release(); rt_ = nullptr; }
    }

    int winX = targetCardLeftPx - static_cast<int>(std::round(CARD_PAD_DIP * scale));
    int winY = static_cast<int>(std::round(animCurrentY)) - static_cast<int>(std::round(CARD_PAD_DIP * scale));

    POINT ptDst{ winX, winY };
    SIZE szWin{ winPxW, winPxH };
    POINT ptSrc{ 0, 0 };
    BLENDFUNCTION bf{};
    bf.BlendOp = AC_SRC_OVER;
    bf.SourceConstantAlpha = static_cast<BYTE>(std::clamp(opacity, 0.0f, 1.0f) * 255.0f);
    bf.AlphaFormat = AC_SRC_ALPHA;

    UpdateLayeredWindow(hwnd, nullptr, &ptDst, &szWin, memDC_, &ptSrc, 0, &bf, ULW_ALPHA);
}

void NotificationCard::PresentOnly(float opacity) {
    if (!hwnd) return;
    int winX = targetCardLeftPx - static_cast<int>(std::round(CARD_PAD_DIP * scale));
    int winY = static_cast<int>(std::round(animCurrentY)) - static_cast<int>(std::round(CARD_PAD_DIP * scale));
    POINT ptDst{ winX, winY };
    BLENDFUNCTION bf{};
    bf.BlendOp = AC_SRC_OVER;
    bf.SourceConstantAlpha = static_cast<BYTE>(std::clamp(opacity, 0.0f, 1.0f) * 255.0f);
    bf.AlphaFormat = AC_SRC_ALPHA;
    UpdateLayeredWindow(hwnd, nullptr, &ptDst, nullptr, nullptr, nullptr, 0, &bf, ULW_ALPHA);
}

LRESULT CALLBACK NotificationCard::WndProc(HWND h, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* card = reinterpret_cast<NotificationCard*>(GetWindowLongPtrW(h, GWLP_USERDATA));
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        card = reinterpret_cast<NotificationCard*>(cs->lpCreateParams);
        SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(card));
        return TRUE;
    }
    if (!card) return DefWindowProcW(h, msg, wParam, lParam);

    switch (msg) {
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;

    case WM_MOUSEMOVE: {
        if (!card->isHovered) {
            card->isHovered = true;
            if (!card->hoverBonusGiven && !card->isClosing) {
                card->hoverBonusGiven = true;
                card->remainingMs += HOVER_BONUS_MS;
                card->totalMs += HOVER_BONUS_MS;
            }
            TRACKMOUSEEVENT tme{ sizeof(tme), TME_LEAVE, h, 0 };
            TrackMouseEvent(&tme);
        }
        float mx = static_cast<float>(static_cast<short>(LOWORD(lParam))) / card->scale;
        float my = static_cast<float>(static_cast<short>(HIWORD(lParam))) / card->scale;
        D2D1_RECT_F cr = card->CloseBtnRectDip();
        card->isCloseBtnHovered = (mx >= cr.left && mx <= cr.right && my >= cr.top && my <= cr.bottom);
        return 0;
    }

    case WM_MOUSELEAVE:
        card->isHovered = false;
        card->isCloseBtnHovered = false;
        return 0;

    case WM_LBUTTONUP:
    case WM_RBUTTONUP:
        card->StartDismiss();
        return 0;
    }
    return DefWindowProcW(h, msg, wParam, lParam);
}

// =============================================================================
// Точка входа WinMain
// =============================================================================
static LONG GetMonitorFramePeriodMs() {
    DEVMODEW dm{};
    dm.dmSize = sizeof(dm);
    DWORD hz = 60;
    if (EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &dm) && dm.dmDisplayFrequency >= 60 && dm.dmDisplayFrequency <= 240) {
        hz = dm.dmDisplayFrequency;
    }
    LONG ms = static_cast<LONG>(std::round(1000.0 / static_cast<double>(hz)));
    return std::clamp(ms, 6L, 16L);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE, LPSTR, int) {
    HANDLE hMutex = CreateMutexW(nullptr, TRUE, L"Global\\NotificationsYou3SingleInstance");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        if (hMutex) CloseHandle(hMutex);
        return 0;
    }

    if (HMODULE user32 = GetModuleHandleW(L"user32.dll")) {
        using FnDpiCtx = BOOL (WINAPI*)(HANDLE);
        if (auto fn = reinterpret_cast<FnDpiCtx>(GetProcAddress(user32, "SetProcessDpiAwarenessContext"))) {
            fn(reinterpret_cast<HANDLE>(-4));
        }
    }

    NotificationManager manager;
    if (!manager.Init(hInst)) {
        if (hMutex) CloseHandle(hMutex);
        return 1;
    }

    HANDLE hFrameTimer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    if (!hFrameTimer) {
        hFrameTimer = CreateWaitableTimerW(nullptr, FALSE, nullptr);
    }
    const LONG frameMs = GetMonitorFramePeriodMs();
    bool timerArmed = false;

    auto ensureTimerArmed = [&]() {
        if (!manager.activeCards.empty() && !timerArmed && hFrameTimer) {
            manager.lastTickMs = NowMs();
            LARGE_INTEGER due{};
            due.QuadPart = -static_cast<LONGLONG>(frameMs) * 10000LL;
            SetWaitableTimer(hFrameTimer, &due, frameMs, nullptr, nullptr, FALSE);
            timerArmed = true;
        }
    };

    manager.Push(NotificationItem{
        L"NotificationsYou3",
        L"\x041D\x0430\x0442\x0438\x0432\x043D\x044B\x0435 \x0443\x0432\x0435\x0434\x043E\x043C\x043B\x0435\x043D\x0438\x044F \x0430\x043A\x0442\x0438\x0432\x043D\x044B! \x041D\x0430\x0432\x0435\x0434\x0438\x0442\x0435 \x043A\x0443\x0440\x0441\x043E\x0440 \x0434\x043B\x044F +5 \x0441\x0435\x043A.",
        *FindThemeByKey(L"system"),
        L"Windows 10/11",
        L""
    }, false);
    ensureTimerArmed();

    bool running = true;
    int exitCode = 0;
    while (running) {
        DWORD waitCount = timerArmed ? 1 : 0;
        DWORD res = MsgWaitForMultipleObjects(waitCount, &hFrameTimer, FALSE, INFINITE, QS_ALLINPUT);

        if (waitCount == 1 && res == WAIT_OBJECT_0) {
            manager.OnAnimTick();
            if (manager.activeCards.empty() && timerArmed) {
                CancelWaitableTimer(hFrameTimer);
                timerArmed = false;
            }
        } else {
            MSG msg{};
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                if (msg.message == WM_QUIT) {
                    exitCode = static_cast<int>(msg.wParam);
                    running = false;
                    break;
                }
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
            if (running) ensureTimerArmed();
        }
    }

    if (hFrameTimer) CloseHandle(hFrameTimer);
    manager.Shutdown();
    if (hMutex) CloseHandle(hMutex);
    return exitCode;
}