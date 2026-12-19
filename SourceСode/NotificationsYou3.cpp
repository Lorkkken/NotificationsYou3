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
// Версия, автор и конфигурация
// =============================================================================
static constexpr const wchar_t* APP_NAME    = L"NotificationsYou3";
static constexpr const wchar_t* APP_VERSION = L"1.2.1";
static constexpr const wchar_t* APP_AUTHOR  = L"Lorkken";

static constexpr double DEFAULT_DURATION_MS = 5000.0;
static constexpr double HOVER_BONUS_MS      = 5000.0;
static constexpr double DEDUP_WINDOW_MS     = 4000.0;
static constexpr float  CARD_WIDTH_DIP      = 396.0f;
static constexpr float  TOP_MARGIN_DIP      = 18.0f;
static constexpr float  STACK_GAP_DIP       = 10.0f;
static constexpr float  CORNER_RADIUS_DIP   = 26.0f;
static constexpr size_t MAX_VISIBLE_CARDS   = 4;
static constexpr UINT   POLL_INTERVAL_MS    = 400;
static constexpr float  kPi                 = 3.14159265f;

static constexpr UINT WM_TRAYICON          = WM_APP + 1;
static constexpr UINT ID_TRAY_TIMER_POLL   = 101;
static constexpr UINT ID_TRAY_TIMER_DEMO   = 103;
static constexpr UINT ID_SETTINGS_ANIM_TMR = 104;

enum MenuCmd : UINT {
    CMD_OPEN_SETTINGS = 1000,
    CMD_TEST_DISCORD,
    CMD_TEST_TELEGRAM,
    CMD_TEST_FIREFOX,
    CMD_TEST_SPOTIFY,
    CMD_TEST_DEMO,
    CMD_TOGGLE_HIDE_BANNERS,
    CMD_WIN_SETTINGS,
    CMD_EXIT,
};

// =============================================================================
// Настройки v1.2.1 (реестр HKCU\Software\NotificationsYou3)
// =============================================================================
enum class DesignStyle : int { MaterialYou3 = 0, Glass = 1 };
enum class GlowMode    : int { Normal = 0, Glow = 1 };
enum class ColorTheme  : int { Dark = 0, Light = 1 };
enum class CardShape   : int { Rounded = 0, Square = 1 };
enum class BorderMode  : int { Full = 0, LeftOnly = 1 };
enum class AnimStyle   : int { Classic = 0, Drop = 1, Funny = 2 };

struct AppSettings {
    DesignStyle style      = DesignStyle::MaterialYou3;
    GlowMode    glow       = GlowMode::Normal;
    ColorTheme  theme      = ColorTheme::Dark;
    CardShape   shape      = CardShape::Rounded;
    BorderMode  borderMode = BorderMode::Full;
    AnimStyle   anim       = AnimStyle::Classic;
    bool        hideStockBanners = false;
};

static const wchar_t* kOwnRegKey = L"Software\\NotificationsYou3";
static const wchar_t* kWinNotifSettingsKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Notifications\\Settings";

static DWORD ReadRegDword(const wchar_t* name, DWORD defVal) {
    DWORD val = defVal, sz = sizeof(val);
    if (RegGetValueW(HKEY_CURRENT_USER, kOwnRegKey, name, RRF_RT_REG_DWORD, nullptr, &val, &sz) == ERROR_SUCCESS) {
        return val;
    }
    return defVal;
}

static void WriteRegDword(const wchar_t* name, DWORD val) {
    HKEY hk = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kOwnRegKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &hk, nullptr) == ERROR_SUCCESS) {
        RegSetValueExW(hk, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&val), sizeof(val));
        RegCloseKey(hk);
    }
}

static AppSettings LoadAppSettings() {
    AppSettings s;
    s.style      = static_cast<DesignStyle>(std::clamp<int>(ReadRegDword(L"DesignStyle", 0), 0, 1));
    s.glow       = static_cast<GlowMode>(std::clamp<int>(ReadRegDword(L"GlowMode", 0), 0, 1));
    s.theme      = static_cast<ColorTheme>(std::clamp<int>(ReadRegDword(L"ColorTheme", 0), 0, 1));
    s.shape      = static_cast<CardShape>(std::clamp<int>(ReadRegDword(L"CardShape", 0), 0, 1));
    s.borderMode = static_cast<BorderMode>(std::clamp<int>(ReadRegDword(L"BorderMode", 0), 0, 1));
    s.anim       = static_cast<AnimStyle>(std::clamp<int>(ReadRegDword(L"AnimStyle", 0), 0, 2));
    s.hideStockBanners = (ReadRegDword(L"HideStockBanners", 0) != 0);
    return s;
}

static void SaveAppSettings(const AppSettings& s) {
    WriteRegDword(L"DesignStyle", static_cast<DWORD>(s.style));
    WriteRegDword(L"GlowMode",    static_cast<DWORD>(s.glow));
    WriteRegDword(L"ColorTheme",  static_cast<DWORD>(s.theme));
    WriteRegDword(L"CardShape",   static_cast<DWORD>(s.shape));
    WriteRegDword(L"BorderMode",  static_cast<DWORD>(s.borderMode));
    WriteRegDword(L"AnimStyle",   static_cast<DWORD>(s.anim));
    WriteRegDword(L"HideStockBanners", s.hideStockBanners ? 1 : 0);
}

// =============================================================================
// Утилиты времени, строк, цветов и скрытия баннеров Windows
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

static float PseudoRand01(uint32_t seed) {
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return static_cast<float>(seed & 0xFFFF) / 65535.0f;
}

static D2D1_COLOR_F ColorFromRgb(uint32_t rgb, float alpha = 1.0f) {
    return D2D1_COLOR_F{
        static_cast<float>((rgb >> 16) & 0xFF) / 255.0f,
        static_cast<float>((rgb >> 8) & 0xFF) / 255.0f,
        static_cast<float>(rgb & 0xFF) / 255.0f,
        alpha
    };
}

static uint32_t MixRgb(uint32_t a, uint32_t b, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    auto mixC = [a, b, t](int shift) -> uint32_t {
        float ca = static_cast<float>((a >> shift) & 0xFF);
        float cb = static_cast<float>((b >> shift) & 0xFF);
        return static_cast<uint32_t>(std::clamp(ca + (cb - ca) * t, 0.0f, 255.0f));
    };
    return (mixC(16) << 16) | (mixC(8) << 8) | mixC(0);
}

static uint32_t DarkenRgb(uint32_t rgb, float factor) {
    uint32_t r = static_cast<uint32_t>(std::clamp(((rgb >> 16) & 0xFF) * factor, 0.0f, 255.0f));
    uint32_t g = static_cast<uint32_t>(std::clamp(((rgb >> 8) & 0xFF) * factor, 0.0f, 255.0f));
    uint32_t b = static_cast<uint32_t>(std::clamp((rgb & 0xFF) * factor, 0.0f, 255.0f));
    return (r << 16) | (g << 8) | b;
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
    float h = std::fmod(hDeg, 360.0f) / 360.0f;
    if (h < 0.0f) h += 1.0f;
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

static float EaseOutBack(float t) {
    const float c1 = 1.35f;
    const float c3 = c1 + 1.0f;
    float u = t - 1.0f;
    return 1.0f + c3 * u * u * u + c1 * u * u;
}

// =============================================================================
// Единый рендер Liquid Glass (по референсу)
// =============================================================================
static void DrawLiquidGlassChrome(
    ID2D1RenderTarget* rt,
    ID2D1SolidColorBrush* solid,
    D2D1_RECT_F rc,
    float radius,
    bool isLight,
    bool hasBackdropTint,
    float innerWallScale = 1.0f,
    float causticScale = 1.0f
) {
    if (!rt || !solid || rc.right <= rc.left || rc.bottom <= rc.top) return;

    const float w = rc.right - rc.left;
    const float h = rc.bottom - rc.top;
    const float r = std::clamp(radius, 0.0f, std::min(w, h) * 0.5f);
    const D2D1_ROUNDED_RECT rr{ rc, r, r };
    const D2D1_BRUSH_PROPERTIES identityBp{ 1.0f, D2D1_MATRIX_3X2_F{ 1,0,0,1,0,0 } };

    // Base tint is intentionally subtle so a captured/blurred backdrop remains visible.
    if (hasBackdropTint) {
        solid->SetColor(isLight
            ? ColorFromRgb(0xF5F8FF, 0.22f)
            : ColorFromRgb(0x09111F, 0.30f));
        rt->FillRoundedRectangle(&rr, solid);
    }

    // Broad, low-contrast vertical reflection. This replaces the old bright bottom caustic,
    // which looked like a clipped white rectangle on short controls and notification cards.
    D2D1_GRADIENT_STOP surfaceStops[4] = {
        { 0.00f, isLight ? D2D1_COLOR_F{ 1.0f, 1.0f, 1.0f, 0.18f } : D2D1_COLOR_F{ 1.0f, 1.0f, 1.0f, 0.12f } },
        { 0.28f, isLight ? D2D1_COLOR_F{ 1.0f, 1.0f, 1.0f, 0.075f } : D2D1_COLOR_F{ 1.0f, 1.0f, 1.0f, 0.025f } },
        { 0.72f, isLight ? D2D1_COLOR_F{ 0.88f, 0.93f, 1.0f, 0.035f } : D2D1_COLOR_F{ 0.35f, 0.48f, 0.66f, 0.025f } },
        { 1.00f, isLight ? D2D1_COLOR_F{ 0.82f, 0.88f, 0.98f, 0.10f } : D2D1_COLOR_F{ 0.02f, 0.05f, 0.10f, 0.16f } }
    };
    ID2D1GradientStopCollection* surfaceGsc = nullptr;
    if (SUCCEEDED(rt->CreateGradientStopCollection(surfaceStops, 4, D2D1_GAMMA_2_2, D2D1_EXTEND_MODE_CLAMP, &surfaceGsc)) && surfaceGsc) {
        D2D1_LINEAR_GRADIENT_BRUSH_PROPERTIES props{
            D2D1_POINT_2F{ rc.left, rc.top }, D2D1_POINT_2F{ rc.left, rc.bottom }
        };
        ID2D1LinearGradientBrush* surfaceBrush = nullptr;
        if (SUCCEEDED(rt->CreateLinearGradientBrush(&props, &identityBp, surfaceGsc, &surfaceBrush)) && surfaceBrush) {
            rt->FillRoundedRectangle(&rr, surfaceBrush);
            surfaceBrush->Release();
        }
        surfaceGsc->Release();
    }

    // Soft upper reflection, clipped by the same rounded silhouette.
    if (causticScale > 0.05f && h > 8.0f) {
        D2D1_GRADIENT_STOP sheenStops[3] = {
            { 0.00f, D2D1_COLOR_F{ 1.0f, 1.0f, 1.0f, (isLight ? 0.13f : 0.10f) * causticScale } },
            { 0.42f, D2D1_COLOR_F{ 1.0f, 1.0f, 1.0f, (isLight ? 0.045f : 0.030f) * causticScale } },
            { 1.00f, D2D1_COLOR_F{ 1.0f, 1.0f, 1.0f, 0.0f } }
        };
        ID2D1GradientStopCollection* sheenGsc = nullptr;
        if (SUCCEEDED(rt->CreateGradientStopCollection(sheenStops, 3, D2D1_GAMMA_2_2, D2D1_EXTEND_MODE_CLAMP, &sheenGsc)) && sheenGsc) {
            D2D1_LINEAR_GRADIENT_BRUSH_PROPERTIES props{
                D2D1_POINT_2F{ rc.left, rc.top }, D2D1_POINT_2F{ rc.left, rc.top + h * 0.58f }
            };
            ID2D1LinearGradientBrush* sheenBrush = nullptr;
            if (SUCCEEDED(rt->CreateLinearGradientBrush(&props, &identityBp, sheenGsc, &sheenBrush)) && sheenBrush) {
                rt->FillRoundedRectangle(&rr, sheenBrush);
                sheenBrush->Release();
            }
            sheenGsc->Release();
        }
    }

    // Fine inner edge, kept much dimmer than the previous chrome so it reads as glass,
    // not as a bright double outline.
    if (innerWallScale > 0.05f && w > 8.0f && h > 8.0f) {
        const float inset = std::min(1.0f + 0.65f * innerWallScale, std::min(w, h) * 0.08f);
        D2D1_ROUNDED_RECT inner{
            D2D1_RECT_F{ rc.left + inset, rc.top + inset, rc.right - inset, rc.bottom - inset },
            std::max(0.0f, r - inset), std::max(0.0f, r - inset)
        };
        solid->SetColor(ColorFromRgb(0xFFFFFF, (isLight ? 0.24f : 0.13f) * innerWallScale));
        rt->DrawRoundedRectangle(&inner, solid, std::max(0.65f, 0.85f * innerWallScale), nullptr);
    }

    // One restrained outer rim with a gentle vertical variation.
    D2D1_GRADIENT_STOP rimStops[3] = {
        { 0.00f, D2D1_COLOR_F{ 1.0f, 1.0f, 1.0f, isLight ? 0.56f : 0.38f } },
        { 0.52f, D2D1_COLOR_F{ 1.0f, 1.0f, 1.0f, isLight ? 0.25f : 0.15f } },
        { 1.00f, D2D1_COLOR_F{ 1.0f, 1.0f, 1.0f, isLight ? 0.48f : 0.30f } }
    };
    ID2D1GradientStopCollection* rimGsc = nullptr;
    if (SUCCEEDED(rt->CreateGradientStopCollection(rimStops, 3, D2D1_GAMMA_2_2, D2D1_EXTEND_MODE_CLAMP, &rimGsc)) && rimGsc) {
        D2D1_LINEAR_GRADIENT_BRUSH_PROPERTIES props{
            D2D1_POINT_2F{ rc.left, rc.top }, D2D1_POINT_2F{ rc.left, rc.bottom }
        };
        ID2D1LinearGradientBrush* rimBrush = nullptr;
        if (SUCCEEDED(rt->CreateLinearGradientBrush(&props, &identityBp, rimGsc, &rimBrush)) && rimBrush) {
            rt->DrawRoundedRectangle(&rr, rimBrush, 1.0f, nullptr);
            rimBrush->Release();
        }
        rimGsc->Release();
    }

    // Small top-edge specular line; its endpoints begin after the corner tangents.
    if (w > r * 2.0f + 8.0f) {
        solid->SetColor(ColorFromRgb(0xFFFFFF, isLight ? 0.28f : 0.18f));
        rt->DrawLine(
            D2D1_POINT_2F{ rc.left + r + 4.0f, rc.top + 1.25f },
            D2D1_POINT_2F{ rc.right - r - 4.0f, rc.top + 1.25f },
            solid, 0.8f, nullptr);
    }
}

// Draws a very soft radial accent for the glass settings backdrop.
static void DrawGlassBackdropGlow(
    ID2D1RenderTarget* rt,
    ID2D1SolidColorBrush* unusedSolid,
    D2D1_POINT_2F center,
    float radiusX,
    float radiusY,
    uint32_t rgb,
    float opacity
) {
    (void)unusedSolid;
    if (!rt || radiusX <= 0.0f || radiusY <= 0.0f || opacity <= 0.0f) return;
    D2D1_GRADIENT_STOP stops[3] = {
        { 0.00f, ColorFromRgb(rgb, opacity) },
        { 0.45f, ColorFromRgb(rgb, opacity * 0.34f) },
        { 1.00f, ColorFromRgb(rgb, 0.0f) }
    };
    ID2D1GradientStopCollection* gsc = nullptr;
    if (FAILED(rt->CreateGradientStopCollection(stops, 3, D2D1_GAMMA_2_2, D2D1_EXTEND_MODE_CLAMP, &gsc)) || !gsc) return;
    D2D1_RADIAL_GRADIENT_BRUSH_PROPERTIES props{
        center, D2D1_POINT_2F{ 0.0f, 0.0f }, radiusX, radiusY
    };
    ID2D1RadialGradientBrush* glow = nullptr;
    if (SUCCEEDED(rt->CreateRadialGradientBrush(props, gsc, &glow)) && glow) {
        D2D1_ELLIPSE ellipse{ center, radiusX, radiusY };
        rt->FillEllipse(&ellipse, glow);
        glow->Release();
    }
    gsc->Release();
}

// Заполняет левую вертикальную полосу, обрезая её по реальной геометрии
// скруглённой карточки. Обычный FillRectangle выступает за скруглённые углы.
static void FillLeftRoundedStripe(
    ID2D1Factory* factory,
    ID2D1RenderTarget* rt,
    ID2D1Brush* brush,
    D2D1_RECT_F rc,
    float radius,
    float stripeWidth
) {
    if (!factory || !rt || !brush || stripeWidth <= 0.0f || rc.right <= rc.left || rc.bottom <= rc.top) return;

    const D2D1_ROUNDED_RECT rounded{ rc, std::max(0.0f, radius), std::max(0.0f, radius) };
    const D2D1_RECT_F stripeRc{ rc.left, rc.top, std::min(rc.right, rc.left + stripeWidth), rc.bottom };

    ID2D1RoundedRectangleGeometry* roundedGeo = nullptr;
    ID2D1RectangleGeometry* stripeGeo = nullptr;
    ID2D1PathGeometry* clippedGeo = nullptr;
    ID2D1GeometrySink* sink = nullptr;

    if (SUCCEEDED(factory->CreateRoundedRectangleGeometry(&rounded, &roundedGeo)) && roundedGeo &&
        SUCCEEDED(factory->CreateRectangleGeometry(&stripeRc, &stripeGeo)) && stripeGeo &&
        SUCCEEDED(factory->CreatePathGeometry(&clippedGeo)) && clippedGeo &&
        SUCCEEDED(clippedGeo->Open(&sink)) && sink) {
        HRESULT combineHr = roundedGeo->CombineWithGeometry(
            stripeGeo, D2D1_COMBINE_MODE_INTERSECT, nullptr, 0.25f, sink);
        HRESULT closeHr = sink->Close();
        if (SUCCEEDED(combineHr) && SUCCEEDED(closeHr)) {
            rt->FillGeometry(clippedGeo, brush);
        }
    }

    if (sink) sink->Release();
    if (clippedGeo) clippedGeo->Release();
    if (stripeGeo) stripeGeo->Release();
    if (roundedGeo) roundedGeo->Release();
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
    WriteRegDword(L"HideStockBanners", hide ? 1 : 0);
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
// Палитра приложений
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
    if (s.size() > 4 && ToLower(s.substr(s.size() - 4)) == L".exe") s.resize(s.size() - 4);
    size_t dot = s.find_last_of(L'.');
    if (dot != std::wstring::npos && dot + 1 < s.size()) s = s.substr(dot + 1);
    if (s.size() > 22) s.resize(22);
    return s.empty() ? L"Windows" : s;
}

static AppTheme ResolveAppTheme(const std::wstring& primaryId, const std::wstring& hintName) {
    std::wstring pidLow = ToLower(primaryId);
    for (const auto& ka : kKnownAumids) {
        if (pidLow.find(ka.first) != std::wstring::npos) return *FindThemeByKey(ka.second);
    }
    std::wstring combined = pidLow + L" " + ToLower(hintName);
    for (const auto& kv : kAppThemes) {
        if (combined.find(kv.first) != std::wstring::npos) return kv.second;
    }

    std::wstring display = hintName.empty() ? BeautifyPrimaryId(primaryId) : hintName;
    uint32_t hash = 2166136261u;
    for (wchar_t ch : ToLower(display)) {
        hash ^= static_cast<uint32_t>(ch);
        hash *= 16777619u;
    }
    float hue = static_cast<float>(hash % 360);
    return AppTheme{ display, HslToRgb(hue, 0.82f, 0.62f), HslToRgb(hue, 0.90f, 0.76f) };
}

// =============================================================================
// Захват и 3-проходный BoxBlur фона (для Liquid Glass)
// =============================================================================
struct BackdropStripCache {
    std::vector<uint8_t> blurredBgra;
    int smallW = 0, smallH = 0;
    int stripLeftPx = 0, stripTopPx = 0, stripWidthPx = 0, stripHeightPx = 0;

    void Refresh(int leftPx, int topPx, int widthPx, int heightPx) {
        if (widthPx <= 0 || heightPx <= 0) return;

        HDC screenDC = GetDC(nullptr);
        HDC memDC = CreateCompatibleDC(screenDC);
        BITMAPINFO bmi{};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = widthPx;
        bmi.bmiHeader.biHeight = -heightPx;
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;

        uint8_t* rawBits = nullptr;
        HBITMAP hBmp = CreateDIBSection(screenDC, &bmi, DIB_RGB_COLORS, reinterpret_cast<void**>(&rawBits), nullptr, 0);
        if (!hBmp || !rawBits) {
            DeleteDC(memDC);
            ReleaseDC(nullptr, screenDC);
            return;
        }

        HGDIOBJ oldObj = SelectObject(memDC, hBmp);
        BitBlt(memDC, 0, 0, widthPx, heightPx, screenDC, leftPx, topPx, SRCCOPY);
        SelectObject(memDC, oldObj);

        int sw = std::max(1, widthPx / 2);
        int sh = std::max(1, heightPx / 2);
        std::vector<uint8_t> bufA(static_cast<size_t>(sw) * sh * 4);
        std::vector<uint8_t> bufB(static_cast<size_t>(sw) * sh * 4);

        for (int y = 0; y < sh; ++y) {
            int sy = std::min(heightPx - 1, y * 2);
            const uint8_t* row0 = rawBits + static_cast<size_t>(sy) * widthPx * 4;
            const uint8_t* row1 = rawBits + static_cast<size_t>(std::min(heightPx - 1, sy + 1)) * widthPx * 4;
            uint8_t* dst = bufA.data() + static_cast<size_t>(y) * sw * 4;
            for (int x = 0; x < sw; ++x) {
                int sx0 = std::min(widthPx - 1, x * 2) * 4;
                int sx1 = std::min(widthPx - 1, x * 2 + 1) * 4;
                for (int c = 0; c < 3; ++c) {
                    int sum = row0[sx0 + c] + row0[sx1 + c] + row1[sx0 + c] + row1[sx1 + c];
                    dst[x * 4 + c] = static_cast<uint8_t>(sum >> 2);
                }
                dst[x * 4 + 3] = 255;
            }
        }

        DeleteObject(hBmp);
        DeleteDC(memDC);
        ReleaseDC(nullptr, screenDC);

        const int radius = 10;
        for (int pass = 0; pass < 3; ++pass) {
            BoxBlurH(bufA.data(), bufB.data(), sw, sh, radius);
            BoxBlurV(bufB.data(), bufA.data(), sw, sh, radius);
        }

        blurredBgra = std::move(bufA);
        smallW = sw; smallH = sh;
        stripLeftPx = leftPx; stripTopPx = topPx;
        stripWidthPx = widthPx; stripHeightPx = heightPx;
    }

private:
    static void BoxBlurH(const uint8_t* src, uint8_t* dst, int w, int h, int r) {
        int win = r * 2 + 1;
        for (int y = 0; y < h; ++y) {
            const uint8_t* sRow = src + static_cast<size_t>(y) * w * 4;
            uint8_t* dRow = dst + static_cast<size_t>(y) * w * 4;
            int sumB = 0, sumG = 0, sumR = 0;
            for (int i = -r; i <= r; ++i) {
                int ix = std::clamp(i, 0, w - 1) * 4;
                sumB += sRow[ix + 0]; sumG += sRow[ix + 1]; sumR += sRow[ix + 2];
            }
            for (int x = 0; x < w; ++x) {
                dRow[x * 4 + 0] = static_cast<uint8_t>(sumB / win);
                dRow[x * 4 + 1] = static_cast<uint8_t>(sumG / win);
                dRow[x * 4 + 2] = static_cast<uint8_t>(sumR / win);
                dRow[x * 4 + 3] = 255;
                int xAdd = std::clamp(x + r + 1, 0, w - 1) * 4;
                int xSub = std::clamp(x - r, 0, w - 1) * 4;
                sumB += sRow[xAdd + 0] - sRow[xSub + 0];
                sumG += sRow[xAdd + 1] - sRow[xSub + 1];
                sumR += sRow[xAdd + 2] - sRow[xSub + 2];
            }
        }
    }

    static void BoxBlurV(const uint8_t* src, uint8_t* dst, int w, int h, int r) {
        int win = r * 2 + 1;
        int stride = w * 4;
        for (int x = 0; x < w; ++x) {
            int sumB = 0, sumG = 0, sumR = 0;
            for (int i = -r; i <= r; ++i) {
                int iy = std::clamp(i, 0, h - 1);
                const uint8_t* p = src + static_cast<size_t>(iy) * stride + x * 4;
                sumB += p[0]; sumG += p[1]; sumR += p[2];
            }
            for (int y = 0; y < h; ++y) {
                uint8_t* dp = dst + static_cast<size_t>(y) * stride + x * 4;
                dp[0] = static_cast<uint8_t>(sumB / win);
                dp[1] = static_cast<uint8_t>(sumG / win);
                dp[2] = static_cast<uint8_t>(sumR / win);
                dp[3] = 255;
                int yAdd = std::clamp(y + r + 1, 0, h - 1);
                int ySub = std::clamp(y - r, 0, h - 1);
                const uint8_t* pAdd = src + static_cast<size_t>(yAdd) * stride + x * 4;
                const uint8_t* pSub = src + static_cast<size_t>(ySub) * stride + x * 4;
                sumB += pAdd[0] - pSub[0];
                sumG += pAdd[1] - pSub[1];
                sumR += pAdd[2] - pSub[2];
            }
        }
    }
};

// =============================================================================
// Чтение уведомлений Windows (wpndatabase.db)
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
        if (gt > pos && xmlUtf8[gt - 1] == '/') { pos = gt + 1; continue; }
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
    FnOpenV2 open_v2 = nullptr; FnClose close = nullptr; FnPrepare prepare_v2 = nullptr;
    FnStep step = nullptr; FnFinalize finalize = nullptr; FnColInt64 column_int64 = nullptr;
    FnColText column_text = nullptr; FnColBlob column_blob = nullptr; FnColBytes column_bytes = nullptr;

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
    ~WinSqliteApi() { if (dll) FreeLibrary(dll); }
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
            query, sizeof(query),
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
                if (blob && blobBytes > 0) payload.assign(reinterpret_cast<const char*>(blob), static_cast<size_t>(blobBytes));

                const unsigned char* pidPtr = sql_.column_text(st, 3);
                std::wstring primaryId = pidPtr ? Utf8ToWide(reinterpret_cast<const char*>(pidPtr)) : L"";
                int64_t handlerId = sql_.column_int64(st, 4);

                NotificationItem item{};
                if (BuildItem(payload, primaryId, handlerId, item)) result.push_back(std::move(item));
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
            std::wstring s = dbPath_ + suf, d = dst + suf;
            if (GetFileAttributesW(s.c_str()) != INVALID_FILE_ATTRIBUTES) CopyFileW(s.c_str(), d.c_str(), FALSE);
            else DeleteFileW(d.c_str());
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
            if (k.find(L"displayname") != std::wstring::npos && !v.empty() && v.rfind(L"@{", 0) != 0) handlerNames_[hid] = v;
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
        if (texts.size() == 1) { out.title = out.appLabel; out.body = texts[0]; }
        else {
            out.title = texts[0];
            out.body = texts[1];
            for (size_t i = 2; i < texts.size(); ++i) out.body += L"\n" + texts[i];
        }
        return true;
    }

    WinSqliteApi sql_;
    std::wstring dbPath_, tempDir_;
    FileStamp lastStamp_{};
    int64_t lastId_ = 0, startArrivalTime_ = 0;
    bool initialized_ = false;
    std::unordered_set<int64_t> seenIds_;
    std::unordered_map<int64_t, std::wstring> handlerNames_;
};

// =============================================================================
// Карточка уведомления (Этап 4: Классическая, Капля, Смешная с осколками)
// =============================================================================
class NotificationManager;

struct ShatterShard {
    D2D1_RECT_F srcDip{};
    float x = 0.0f, y = 0.0f;
    float halfW = 0.0f, halfH = 0.0f;
    float vx = 0.0f, vy = 0.0f;
    float angle = 0.0f, angVel = 0.0f;
};

class NotificationCard {
public:
    NotificationItem item;
    AppSettings settings;
    HWND hwnd = nullptr;

    float cardHeightDip = 90.0f;
    float padDip = 4.0f;
    int winPxW = 0, winPxH = 0;
    UINT dpi = 96;
    float scale = 1.0f;

    RECT monRc_{};
    int targetCardLeftPx = 0, targetCardTopPx = 0;
    float animStartX = 0.0f, animCurrentX = 0.0f, animTargetX = 0.0f;
    float animStartY = 0.0f, animCurrentY = 0.0f, animTargetY = 0.0f;
    double posAnimStartMs = 0.0, posAnimDurMs = 340.0;
    bool isEntranceAnim = true;

    double createdMs = 0.0, closeStartMs = 0.0;
    double totalMs = DEFAULT_DURATION_MS, remainingMs = DEFAULT_DURATION_MS;
    bool hoverBonusGiven = false, isHovered = false, isCloseBtnHovered = false;
    bool isClosing = false, readyToRemove = false;

    NotificationCard(NotificationItem it, const AppSettings& cfg, NotificationManager* mgr)
        : item(std::move(it)), settings(cfg), manager_(mgr) {}

    ~NotificationCard() {
        CleanupResources();
        if (hwnd) { SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0); DestroyWindow(hwnd); hwnd = nullptr; }
    }

    bool Init(
        HINSTANCE hInst,
        ID2D1Factory* d2dFactory,
        IDWriteFactory* dwriteFactory,
        const BackdropStripCache& backdrop,
        const RECT& monRc,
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
    uint8_t* dibBits_ = nullptr;
    ID2D1DCRenderTarget* rt_ = nullptr;
    ID2D1StrokeStyle* roundCapStyle_ = nullptr;

    ID2D1Bitmap* bgBmp_ = nullptr;
    int bgSmallW_ = 0, bgSmallH_ = 0;
    int bgStripLeftPx_ = 0, bgStripTopPx_ = 0, bgStripWidthPx_ = 0, bgStripHeightPx_ = 0;

    ID2D1SolidColorBrush* solidBrush_ = nullptr;
    ID2D1LinearGradientBrush* borderBrush_ = nullptr;

    IDWriteTextFormat* fmtApp_ = nullptr;
    IDWriteTextFormat* fmtStatus_ = nullptr;
    IDWriteTextFormat* fmtTitle_ = nullptr;
    IDWriteTextFormat* fmtBody_ = nullptr;
    IDWriteTextLayout* layoutApp_ = nullptr;
    IDWriteTextLayout* layoutTitle_ = nullptr;
    IDWriteTextLayout* layoutBody_ = nullptr;

    // Режим распада на осколки для AnimStyle::Funny
    bool isShattering_ = false;
    ID2D1Bitmap* snapBmp_ = nullptr;
    int shatterWinLeftPx_ = 0, shatterWinTopPx_ = 0, shatterWinW_ = 0, shatterWinH_ = 0;
    std::vector<ShatterShard> shards_;

    float chipWidthDip_ = 80.0f;
    int lastRenderedSecTenths_ = -1;
    float lastRenderedY_ = -99999.0f;
    bool lastRenderedHover_ = false, lastRenderedCloseHover_ = false, lastRenderedBonus_ = false, hasRenderedOnce_ = false;

    void CleanupResources();
    void CreateRenderTargetAndCache(const BackdropStripCache& backdrop);
    void EnterShatterMode();
    void RenderShatterFrame(double elapsedCloseMs, double dtMs);
    void RenderContent(float opacity, float animProgress);
    void PresentOnly(float opacity);

    D2D1_RECT_F CloseBtnRectDip() const {
        return D2D1_RECT_F{ padDip + CARD_WIDTH_DIP - 38.0f, padDip + 12.0f, padDip + CARD_WIDTH_DIP - 14.0f, padDip + 36.0f };
    }
};

// =============================================================================
// Современное окно настроек на Direct2D
// =============================================================================
class SettingsWindow {
public:
    HWND hwnd = nullptr;
    AppSettings draft{};

    bool Open(HINSTANCE hInst, ID2D1Factory* d2d, IDWriteFactory* dw, const AppSettings& current, NotificationManager* mgr, const RECT& monRc, UINT dpi);
    void Close();
    void SyncFromExternal(const AppSettings& s);

    static LRESULT CALLBACK WndProc(HWND h, UINT msg, WPARAM wParam, LPARAM lParam);

private:
    static constexpr float kWinW = 480.0f;
    static constexpr float kWinH = 576.0f;

    NotificationManager* mgr_ = nullptr;
    ID2D1Factory* d2d_ = nullptr;
    IDWriteFactory* dw_ = nullptr;
    ID2D1HwndRenderTarget* rt_ = nullptr;
    ID2D1SolidColorBrush* brush_ = nullptr;

    IDWriteTextFormat* fmtHeader_ = nullptr;
    IDWriteTextFormat* fmtSub_ = nullptr;
    IDWriteTextFormat* fmtSec_ = nullptr;
    IDWriteTextFormat* fmtRow_ = nullptr;
    IDWriteTextFormat* fmtHint_ = nullptr;
    IDWriteTextFormat* fmtBtn_ = nullptr;
    IDWriteTextFormat* fmtBadge_ = nullptr;

    UINT dpi_ = 96;
    float scale_ = 1.0f;
    int pxW_ = 480, pxH_ = 576;

    float swPos_[6] = { 0, 0, 0, 0, 0, 0 };
    float swTarget_[6] = { 0, 0, 0, 0, 0, 0 };
    double lastAnimMs_ = 0.0;
    bool animRunning_ = false;

    int hoverRow_ = -1, hoverSeg_ = -1, hoverBtn_ = -1;
    bool mouseTracked_ = false;

    void CreateTargetAndFonts();
    void ReleaseTargetAndFonts();
    void SyncTargetsFromDraft(bool snap);
    void StartAnimTimer();
    void TickAnim();
    void Render();
    void DrawMaterialSwitch(D2D1_RECT_F trackRc, float t, bool isDark);
    void DrawLiquidGlassSwitch(D2D1_RECT_F trackRc, float t, bool isDark);
    void HandleHitMove(float xDip, float yDip);
    void HandleClick(float xDip, float yDip);

    D2D1_RECT_F RowHitRect(int idx) const {
        if (idx == 0) return D2D1_RECT_F{ 20.0f, 126.0f, 460.0f, 160.0f };
        if (idx == 1) return D2D1_RECT_F{ 20.0f, 162.0f, 460.0f, 196.0f };
        if (idx == 2) return D2D1_RECT_F{ 20.0f, 198.0f, 460.0f, 232.0f };
        if (idx == 3) return D2D1_RECT_F{ 20.0f, 286.0f, 460.0f, 320.0f };
        if (idx == 4) return D2D1_RECT_F{ 20.0f, 322.0f, 460.0f, 356.0f };
        return D2D1_RECT_F{ 20.0f, 358.0f, 460.0f, 392.0f };
    }
    D2D1_RECT_F SegRect(int seg) const {
        float x0 = 36.0f + seg * 137.0f;
        return D2D1_RECT_F{ x0, 448.0f, x0 + 132.0f, 482.0f };
    }
    D2D1_RECT_F BtnRect(int btn) const {
        if (btn == 0) return D2D1_RECT_F{ 20.0f, 516.0f, 134.0f, 554.0f };
        if (btn == 1) return D2D1_RECT_F{ 246.0f, 516.0f, 358.0f, 554.0f };
        return D2D1_RECT_F{ 366.0f, 516.0f, 460.0f, 554.0f };
    }
    static bool PtIn(D2D1_RECT_F r, float x, float y) {
        return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom;
    }
};

// =============================================================================
// Менеджер стека и трея
// =============================================================================
class NotificationManager {
public:
    HINSTANCE hInst = nullptr;
    HWND msgHwnd = nullptr;
    NOTIFYICONDATAW nid{};
    HICON trayIcon = nullptr;

    ID2D1Factory* d2dFactory = nullptr;
    IDWriteFactory* dwriteFactory = nullptr;

    AppSettings settings;
    BackdropStripCache backdrop;
    SettingsWindow settingsWin;
    WindowsNotificationWatcher watcher;
    std::vector<NotificationCard*> activeCards;
    std::deque<NotificationItem> queue;
    std::vector<NotificationItem> demoPending;

    std::unordered_map<uint64_t, double> recentSignatures;
    std::unordered_set<std::wstring> silencedInSession;
    double lastTickMs = 0.0;

    bool Init(HINSTANCE inst);
    void Shutdown();
    void Push(NotificationItem item, bool checkDedup = true);
    void OnAnimTick();
    void ApplySettings(const AppSettings& newSet, bool syncRegistryHide);

private:
    static UINT GetPrimaryMonitorInfo(RECT& outRc);
    int ComputeSlotTopPx(size_t index, const RECT& monRc, float scale) const;
    void Relayout();
    void SetupTrayIcon();
    void ShowTrayMenu();
    void OpenSettings();
    static LRESULT CALLBACK ManagerWndProc(HWND h, UINT msg, WPARAM wParam, LPARAM lParam);
};

// =============================================================================
// Реализация SettingsWindow
// =============================================================================
bool SettingsWindow::Open(HINSTANCE hInst, ID2D1Factory* d2d, IDWriteFactory* dw, const AppSettings& current, NotificationManager* mgr, const RECT& monRc, UINT dpi) {
    if (hwnd && IsWindow(hwnd)) {
        ShowWindow(hwnd, SW_RESTORE);
        SetForegroundWindow(hwnd);
        return true;
    }
    d2d_ = d2d; dw_ = dw; mgr_ = mgr; draft = current;
    dpi_ = dpi ? dpi : 96; scale_ = static_cast<float>(dpi_) / 96.0f;
    hoverRow_ = hoverSeg_ = hoverBtn_ = -1; mouseTracked_ = false;
    SyncTargetsFromDraft(true);

    pxW_ = static_cast<int>(std::round(kWinW * scale_));
    pxH_ = static_cast<int>(std::round(kWinH * scale_));

    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT adj{ 0, 0, pxW_, pxH_ };
    AdjustWindowRectEx(&adj, style, FALSE, 0);
    int winW = adj.right - adj.left, winH = adj.bottom - adj.top;
    int sx = monRc.left + (monRc.right - monRc.left - winW) / 2;
    int sy = monRc.top + (monRc.bottom - monRc.top - winH) / 2;

    hwnd = CreateWindowExW(0, L"NotificationsYou3SettingsD2DClass", L"\x041D\x0430\x0441\x0442\x0440\x043E\x0439\x043A\x0438 \x2014 NotificationsYou3", style, sx, sy, winW, winH, nullptr, nullptr, hInst, this);
    if (!hwnd) return false;

    CreateTargetAndFonts();
    ShowWindow(hwnd, SW_SHOWNORMAL);
    UpdateWindow(hwnd);
    SetForegroundWindow(hwnd);
    return true;
}

void SettingsWindow::Close() { if (hwnd && IsWindow(hwnd)) DestroyWindow(hwnd); }

void SettingsWindow::SyncFromExternal(const AppSettings& s) {
    draft = s;
    SyncTargetsFromDraft(false);
    StartAnimTimer();
    if (hwnd) InvalidateRect(hwnd, nullptr, FALSE);
}

void SettingsWindow::SyncTargetsFromDraft(bool snap) {
    swTarget_[0] = (draft.style      == DesignStyle::Glass)    ? 1.0f : 0.0f;
    swTarget_[1] = (draft.glow       == GlowMode::Glow)        ? 1.0f : 0.0f;
    swTarget_[2] = (draft.theme      == ColorTheme::Light)     ? 1.0f : 0.0f;
    swTarget_[3] = (draft.shape      == CardShape::Square)     ? 1.0f : 0.0f;
    swTarget_[4] = (draft.borderMode == BorderMode::LeftOnly)  ? 1.0f : 0.0f;
    swTarget_[5] = draft.hideStockBanners                      ? 1.0f : 0.0f;
    if (snap) for (int i = 0; i < 6; ++i) swPos_[i] = swTarget_[i];
}

void SettingsWindow::CreateTargetAndFonts() {
    if (!rt_ && d2d_ && hwnd) {
        RECT rc{};
        GetClientRect(hwnd, &rc);
        D2D1_RENDER_TARGET_PROPERTIES rtp{ D2D1_RENDER_TARGET_TYPE_DEFAULT, D2D1_PIXEL_FORMAT{ DXGI_FORMAT_UNKNOWN, D2D1_ALPHA_MODE_UNKNOWN }, static_cast<float>(dpi_), static_cast<float>(dpi_), D2D1_RENDER_TARGET_USAGE_NONE, D2D1_FEATURE_LEVEL_DEFAULT };
        D2D1_HWND_RENDER_TARGET_PROPERTIES hrtp{ hwnd, D2D1_SIZE_U{ static_cast<UINT32>(std::max<LONG>(1, rc.right - rc.left)), static_cast<UINT32>(std::max<LONG>(1, rc.bottom - rc.top)) }, D2D1_PRESENT_OPTIONS_NONE };
        if (SUCCEEDED(d2d_->CreateHwndRenderTarget(&rtp, &hrtp, &rt_)) && rt_) {
            rt_->CreateSolidColorBrush(D2D1_COLOR_F{ 0, 0, 0, 1 }, &brush_);
        }
    }

    if (!fmtHeader_ && dw_) {
        dw_->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_BOLD,      DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 18.0f, L"", &fmtHeader_);
        dw_->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL,    DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 12.2f, L"", &fmtSub_);
        dw_->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 13.0f, L"", &fmtSec_);
        dw_->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_MEDIUM,    DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 13.2f, L"", &fmtRow_);
        dw_->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL,    DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 11.0f, L"", &fmtHint_);
        dw_->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 12.6f, L"", &fmtBtn_);
        dw_->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 11.0f, L"", &fmtBadge_);
        if (fmtRow_) fmtRow_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        if (fmtBtn_) { fmtBtn_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER); fmtBtn_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER); }
        if (fmtBadge_) { fmtBadge_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER); fmtBadge_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER); }
    }
}

void SettingsWindow::ReleaseTargetAndFonts() {
    auto rel = [](auto*& p) { if (p) { p->Release(); p = nullptr; } };
    rel(brush_); rel(rt_);
    rel(fmtHeader_); rel(fmtSub_); rel(fmtSec_); rel(fmtRow_); rel(fmtHint_); rel(fmtBtn_); rel(fmtBadge_);
}

void SettingsWindow::StartAnimTimer() {
    if (!animRunning_ && hwnd) {
        animRunning_ = true;
        lastAnimMs_ = NowMs();
        SetTimer(hwnd, ID_SETTINGS_ANIM_TMR, 16, nullptr);
    }
}

void SettingsWindow::TickAnim() {
    double now = NowMs();
    float dt = static_cast<float>(std::clamp((now - lastAnimMs_) / 140.0, 0.01, 1.0));
    lastAnimMs_ = now;

    bool anyMoving = false;
    for (int i = 0; i < 6; ++i) {
        float diff = swTarget_[i] - swPos_[i];
        if (std::abs(diff) < 0.015f) swPos_[i] = swTarget_[i];
        else { swPos_[i] += diff * std::min(1.0f, dt * 2.4f); anyMoving = true; }
    }
    if (!anyMoving && animRunning_) {
        animRunning_ = false;
        KillTimer(hwnd, ID_SETTINGS_ANIM_TMR);
    }
    InvalidateRect(hwnd, nullptr, FALSE);
}

void SettingsWindow::DrawMaterialSwitch(D2D1_RECT_F trackRc, float t, bool isDark) {
    const float trRad = (trackRc.bottom - trackRc.top) * 0.5f;
    const D2D1_ROUNDED_RECT trackRR{ trackRc, trRad, trRad };

    uint32_t offTrack = isDark ? 0x3D4350 : 0xCFD4DC;
    uint32_t onTrack  = isDark ? 0x265699 : 0x8AB4F8;
    auto lerpCh = [t](uint32_t a, uint32_t b, int shift) -> float {
        float fa = static_cast<float>((a >> shift) & 0xFF) / 255.0f;
        float fb = static_cast<float>((b >> shift) & 0xFF) / 255.0f;
        return fa + (fb - fa) * t;
    };
    brush_->SetColor(D2D1_COLOR_F{ lerpCh(offTrack, onTrack, 16), lerpCh(offTrack, onTrack, 8), lerpCh(offTrack, onTrack, 0), 1.0f });
    rt_->FillRoundedRectangle(&trackRR, brush_);

    const float thumbR = 10.5f;
    const float cx = (trackRc.left + 8.5f) + ((trackRc.right - 8.5f) - (trackRc.left + 8.5f)) * t;
    const float cy = (trackRc.top + trackRc.bottom) * 0.5f;

    for (int s = 3; s >= 1; --s) {
        D2D1_ELLIPSE sh{ D2D1_POINT_2F{ cx, cy + 0.9f }, thumbR + s * 0.7f, thumbR + s * 0.7f };
        brush_->SetColor(D2D1_COLOR_F{ 0.0f, 0.0f, 0.0f, isDark ? (0.16f - s * 0.03f) : (0.11f - s * 0.025f) });
        rt_->FillEllipse(&sh, brush_);
    }

    uint32_t offThumb = 0xFFFFFF;
    uint32_t onThumb  = isDark ? 0x3B82F6 : 0x1A73E8;
    brush_->SetColor(D2D1_COLOR_F{ lerpCh(offThumb, onThumb, 16), lerpCh(offThumb, onThumb, 8), lerpCh(offThumb, onThumb, 0), 1.0f });
    D2D1_ELLIPSE thumb{ D2D1_POINT_2F{ cx, cy }, thumbR, thumbR };
    rt_->FillEllipse(&thumb, brush_);

    if (t < 0.15f && !isDark) {
        brush_->SetColor(ColorFromRgb(0xD5DAE2, 0.7f * (1.0f - t * 6.0f)));
        rt_->DrawEllipse(&thumb, brush_, 0.8f, nullptr);
    }
}

void SettingsWindow::DrawLiquidGlassSwitch(D2D1_RECT_F trackRc, float t, bool isDark) {
    D2D1_RECT_F capRc{ trackRc.left - 8.0f, trackRc.top - 2.0f, trackRc.right + 2.0f, trackRc.bottom + 2.0f };
    float rad = (capRc.bottom - capRc.top) * 0.5f;
    D2D1_ROUNDED_RECT capRR{ capRc, rad, rad };

    if (t > 0.02f) {
        brush_->SetColor(ColorFromRgb(0x3B82F6, 0.34f * t));
        rt_->FillRoundedRectangle(&capRR, brush_);
    }
    DrawLiquidGlassChrome(rt_, brush_, capRc, rad, !isDark, true, 0.45f, 0.35f);

    const float knobW = 24.0f;
    const float knobH = (capRc.bottom - capRc.top) - 3.0f;
    const float kx = (capRc.left + 1.5f) + ((capRc.right - knobW - 1.5f) - (capRc.left + 1.5f)) * t;
    D2D1_RECT_F knobRc{ kx, capRc.top + 1.5f, kx + knobW, capRc.top + 1.5f + knobH };
    if (t > 0.1f) {
        D2D1_ROUNDED_RECT krr{ knobRc, knobH * 0.5f, knobH * 0.5f };
        brush_->SetColor(ColorFromRgb(0x60A5FA, 0.25f * t));
        rt_->FillRoundedRectangle(&krr, brush_);
    }
    DrawLiquidGlassChrome(rt_, brush_, knobRc, knobH * 0.5f, !isDark, true, 0.50f, 0.40f);
}

void SettingsWindow::Render() {
    CreateTargetAndFonts();
    if (!rt_ || !brush_) return;

    const bool isDark     = (draft.theme == ColorTheme::Dark);
    const bool isGlass    = (draft.style == DesignStyle::Glass);
    // Liquid Glass has its own reflections; do not draw the M3 glow behind it.
    const bool isGlow     = (draft.glow == GlowMode::Glow) && !isGlass;
    const bool isSquare   = (draft.shape == CardShape::Square);
    const bool isLeftOnly = (draft.borderMode == BorderMode::LeftOnly);

    const float cardRadius = isSquare ? 0.0f : 18.0f;
    const float ctrlRadius = isSquare ? 2.0f : 12.0f;

    const uint32_t accentRgb = 0x3B82F6;
    const uint32_t bgRgb     = isGlass ? (isDark ? 0x1E293B : 0xB8C6DC) : (isDark ? 0x0B0C10 : 0xF3F5FA);
    const uint32_t cardRgb   = isDark ? 0x15171F : 0xFFFFFF;
    const uint32_t textMain  = isDark ? 0xF8FAFC : 0x0F172A;
    const uint32_t textMuted = isDark ? 0xCBD5E1 : 0x475569;
    const uint32_t hoverRgb  = isDark ? 0xFFFFFF : 0x0F172A;

    rt_->BeginDraw();

    if (isGlass) {
        D2D1_GRADIENT_STOP bgStops[2]{
            { 0.0f, ColorFromRgb(isDark ? 0x2F3B52 : 0xC8D5E8, 1.0f) },
            { 1.0f, ColorFromRgb(isDark ? 0x171F30 : 0x94A6C4, 1.0f) }
        };
        ID2D1GradientStopCollection* gsc = nullptr;
        if (SUCCEEDED(rt_->CreateGradientStopCollection(bgStops, 2, D2D1_GAMMA_2_2, D2D1_EXTEND_MODE_CLAMP, &gsc)) && gsc) {
            D2D1_LINEAR_GRADIENT_BRUSH_PROPERTIES lgbp{ D2D1_POINT_2F{ 0, 0 }, D2D1_POINT_2F{ kWinW, kWinH } };
            D2D1_BRUSH_PROPERTIES bp{ 1.0f, D2D1_MATRIX_3X2_F{ 1,0,0,1,0,0 } };
            ID2D1LinearGradientBrush* bgGrad = nullptr;
            if (SUCCEEDED(rt_->CreateLinearGradientBrush(&lgbp, &bp, gsc, &bgGrad)) && bgGrad) {
                D2D1_RECT_F full{ 0, 0, kWinW, kWinH };
                rt_->FillRectangle(&full, bgGrad);
                bgGrad->Release();
            }
            gsc->Release();
        }
        DrawGlassBackdropGlow(rt_, brush_, D2D1_POINT_2F{ 82.0f, 176.0f }, 184.0f, 168.0f,
            0x60A5FA, isDark ? 0.18f : 0.22f);
        DrawGlassBackdropGlow(rt_, brush_, D2D1_POINT_2F{ 414.0f, 428.0f }, 196.0f, 180.0f,
            0x818CF8, isDark ? 0.16f : 0.18f);
        DrawGlassBackdropGlow(rt_, brush_, D2D1_POINT_2F{ 348.0f, 128.0f }, 122.0f, 104.0f,
            0x22D3EE, isDark ? 0.055f : 0.08f);
    } else {
        rt_->Clear(ColorFromRgb(bgRgb, 1.0f));
    }

    {
        D2D1_RECT_F hdrRc{ 0.0f, 0.0f, kWinW, 74.0f };
        if (isGlass) {
            D2D1_GRADIENT_STOP headerStops[3] = {
                { 0.0f, ColorFromRgb(isDark ? 0x26364F : 0xDCE8F7, isDark ? 0.78f : 0.86f) },
                { 0.58f, ColorFromRgb(isDark ? 0x1A2940 : 0xC5D5E9, isDark ? 0.62f : 0.72f) },
                { 1.0f, ColorFromRgb(isDark ? 0x111B2D : 0xAFC3DC, isDark ? 0.70f : 0.78f) }
            };
            ID2D1GradientStopCollection* headerGsc = nullptr;
            if (SUCCEEDED(rt_->CreateGradientStopCollection(headerStops, 3, D2D1_GAMMA_2_2, D2D1_EXTEND_MODE_CLAMP, &headerGsc)) && headerGsc) {
                D2D1_LINEAR_GRADIENT_BRUSH_PROPERTIES headerProps{
                    D2D1_POINT_2F{ 0.0f, 0.0f }, D2D1_POINT_2F{ 0.0f, 74.0f }
                };
                ID2D1LinearGradientBrush* headerBrush = nullptr;
                if (SUCCEEDED(rt_->CreateLinearGradientBrush(headerProps, headerGsc, &headerBrush)) && headerBrush) {
                    rt_->FillRectangle(&hdrRc, headerBrush);
                    headerBrush->Release();
                }
                headerGsc->Release();
            }
            brush_->SetColor(ColorFromRgb(0x7DD3FC, 0.34f));
            rt_->DrawLine(D2D1_POINT_2F{ 0.0f, 73.0f }, D2D1_POINT_2F{ kWinW, 73.0f }, brush_, 1.0f, nullptr);
        } else {
            brush_->SetColor(ColorFromRgb(isDark ? 0x111521 : 0x182034, 1.0f));
            rt_->FillRectangle(&hdrRc, brush_);
            D2D1_RECT_F lineRc{ 0.0f, 72.0f, kWinW, 74.0f };
            brush_->SetColor(ColorFromRgb(0x38BDF8, 1.0f));
            rt_->FillRectangle(&lineRc, brush_);
        }

        brush_->SetColor(ColorFromRgb(0xF8FAFC, 1.0f));
        if (fmtHeader_) {
            D2D1_RECT_F tr{ 22.0f, 14.0f, 310.0f, 40.0f };
            rt_->DrawText(APP_NAME, static_cast<UINT32>(wcslen(APP_NAME)), fmtHeader_, &tr, brush_, D2D1_DRAW_TEXT_OPTIONS_CLIP);
        }
        brush_->SetColor(ColorFromRgb(0x94B4E6, 1.0f));
        if (fmtSub_) {
            const wchar_t* sub = L"\x041D\x0430\x0441\x0442\x0440\x043E\x0439\x043A\x0438 \x2022 v1.2.1 \x2022 \x0410\x0432\x0442\x043E\x0440: Lorkken";
            D2D1_RECT_F sr{ 22.0f, 42.0f, 330.0f, 64.0f };
            rt_->DrawText(sub, static_cast<UINT32>(wcslen(sub)), fmtSub_, &sr, brush_, D2D1_DRAW_TEXT_OPTIONS_CLIP);
        }

        D2D1_RECT_F badgeRc{ 342.0f, 22.0f, 460.0f, 48.0f };
        float br = isSquare ? 2.0f : 13.0f;
        if (isGlass) {
            DrawLiquidGlassChrome(rt_, brush_, badgeRc, br, !isDark, true, 0.45f, 0.4f);
        } else {
            D2D1_ROUNDED_RECT badgeRR{ badgeRc, br, br };
            brush_->SetColor(ColorFromRgb(0x38BDF8, 0.18f));
            rt_->FillRoundedRectangle(&badgeRR, brush_);
        }
        brush_->SetColor(ColorFromRgb(0x7DD3FC, 1.0f));
        const wchar_t* badgeTxt = isGlass
            ? (isDark ? L"Glass \x2022 \x0422\x0451\x043C\x043D\x0430\x044F" : L"Glass \x2022 \x0421\x0432\x0435\x0442\x043B\x0430\x044F")
            : (isDark ? L"M3 \x2022 \x0422\x0451\x043C\x043D\x0430\x044F"    : L"M3 \x2022 \x0421\x0432\x0435\x0442\x043B\x0430\x044F");
        if (fmtBadge_) rt_->DrawText(badgeTxt, static_cast<UINT32>(wcslen(badgeTxt)), fmtBadge_, &badgeRc, brush_, D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }

    auto drawSectionCard = [&](D2D1_RECT_F rc, const wchar_t* title, uint32_t stripeRgb) {
        D2D1_ROUNDED_RECT rr{ rc, cardRadius, cardRadius };
        if (isGlow && !isLeftOnly) {
            for (int step = 4; step >= 1; --step) {
                float e = step * 2.0f;
                D2D1_ROUNDED_RECT gr{
                    D2D1_RECT_F{ rc.left - e, rc.top - e, rc.right + e, rc.bottom + e },
                    cardRadius + e * 0.4f,
                    cardRadius + e * 0.4f
                };
                brush_->SetColor(ColorFromRgb(stripeRgb, 0.055f - step * 0.011f));
                rt_->FillRoundedRectangle(&gr, brush_);
            }
        }

        if (isGlass) {
            DrawLiquidGlassChrome(rt_, brush_, rc, cardRadius, !isDark, true, 1.0f, 1.0f);
        } else {
            brush_->SetColor(ColorFromRgb(cardRgb, 1.0f));
            rt_->FillRoundedRectangle(&rr, brush_);
            // В режиме LeftOnly не рисуем второй контур по всему периметру.
            if (!isLeftOnly) {
                if (isGlow) {
                    brush_->SetColor(ColorFromRgb(stripeRgb, 0.55f));
                    rt_->DrawRoundedRectangle(&rr, brush_, 1.4f, nullptr);
                } else {
                    brush_->SetColor(ColorFromRgb(isDark ? 0x262A36 : 0xE2E8F0, 1.0f));
                    rt_->DrawRoundedRectangle(&rr, brush_, 1.0f, nullptr);
                }
            }
        }

        if (isLeftOnly) {
            brush_->SetColor(ColorFromRgb(stripeRgb, 1.0f));
            FillLeftRoundedStripe(d2d_, rt_, brush_, rc, cardRadius, 4.0f);
        }

        brush_->SetColor(ColorFromRgb(isGlass ? (isDark ? 0x7DD3FC : 0x1D4ED8) : accentRgb, 1.0f));
        if (fmtSec_) {
            D2D1_RECT_F tr{ rc.left + 16.0f, rc.top + 10.0f, rc.right - 16.0f, rc.top + 32.0f };
            rt_->DrawText(title, static_cast<UINT32>(wcslen(title)), fmtSec_, &tr, brush_, D2D1_DRAW_TEXT_OPTIONS_CLIP);
        }
    };

    drawSectionCard(D2D1_RECT_F{ 20.0f, 90.0f, 460.0f, 240.0f },  L"\x041E\x0444\x043E\x0440\x043C\x043B\x0435\x043D\x0438\x0435 \x0438 \x0442\x0435\x043C\x0430", 0x3B82F6);
    drawSectionCard(D2D1_RECT_F{ 20.0f, 252.0f, 460.0f, 398.0f }, L"\x0424\x043E\x0440\x043C\x0430, \x043E\x0431\x0432\x043E\x0434\x043A\x0430 \x0438 \x0441\x0438\x0441\x0442\x0435\x043C\x0430", 0x29B6F6);
    drawSectionCard(D2D1_RECT_F{ 20.0f, 410.0f, 460.0f, 498.0f }, L"\x0410\x043D\x0438\x043C\x0430\x0446\x0438\x044F \x0443\x0432\x0435\x0434\x043E\x043C\x043B\x0435\x043D\x0438\x0439", 0x8B5CF6);

    struct RowDesc { const wchar_t* label; const wchar_t* sub; };
    const RowDesc rows[6] = {
        { L"Glass-\x0431\x043B\x044E\x0440 \x044D\x0444\x0444\x0435\x043A\x0442",       L"Material You 3 / Glass" },
        { L"\x042D\x0444\x0444\x0435\x043A\x0442 \x0441\x0432\x0435\x0447\x0435\x043D\x0438\x044F", L"\x041E\x0431\x044B\x0447\x043D\x044B\x0439 / \x0421\x0432\x0435\x0447\x0435\x043D\x0438\x0435" },
        { L"\x0421\x0432\x0435\x0442\x043B\x0430\x044F \x0442\x0435\x043C\x0430",       L"\x0422\x0451\x043C\x043D\x0430\x044F / \x0421\x0432\x0435\x0442\x043B\x0430\x044F" },
        { L"\x041A\x0432\x0430\x0434\x0440\x0430\x0442\x043D\x044B\x0439 \x0441\x0442\x0438\x043B\x044C", L"\x0421\x043A\x0440\x0443\x0433\x043B\x0451\x043D\x043D\x044B\x0435 / \x041A\x0432\x0430\x0434\x0440\x0430\x0442" },
        { L"\x041F\x043E\x043B\x043E\x0441\x043A\x0430 \x0442\x043E\x043B\x044C\x043A\x043E \x0441\x043B\x0435\x0432\x0430", L"\x041F\x043E \x043F\x0435\x0440\x0438\x043C\x0435\x0442\x0440\x0443 / \x0421\x043B\x0435\x0432\x0430" },
        { L"\x0421\x043A\x0440\x044B\x0432\x0430\x0442\x044C \x0441\x0442\x0430\x043D\x0434\x0430\x0440\x0442\x043D\x044B\x0435 \x0431\x0430\x043D\x043D\x0435\x0440\x044B", L"Windows 10/11" }
    };

    for (int i = 0; i < 6; ++i) {
        D2D1_RECT_F rc = RowHitRect(i);
        if (hoverRow_ == i) {
            D2D1_ROUNDED_RECT hrr{ D2D1_RECT_F{ rc.left + 8.0f, rc.top, rc.right - 8.0f, rc.bottom }, isSquare ? 2.0f : 10.0f, isSquare ? 2.0f : 10.0f };
            brush_->SetColor(ColorFromRgb(hoverRgb, isDark ? 0.06f : 0.05f));
            rt_->FillRoundedRectangle(&hrr, brush_);
        }
        brush_->SetColor(ColorFromRgb(textMain, 1.0f));
        if (fmtRow_) {
            D2D1_RECT_F lr{ rc.left + 16.0f, rc.top, 276.0f, rc.bottom };
            rt_->DrawText(rows[i].label, static_cast<UINT32>(wcslen(rows[i].label)), fmtRow_, &lr, brush_, D2D1_DRAW_TEXT_OPTIONS_CLIP);
        }
        brush_->SetColor(ColorFromRgb(textMuted, 1.0f));
        if (fmtHint_) {
            D2D1_RECT_F hr{ 272.0f, rc.top + 9.0f, 392.0f, rc.bottom };
            rt_->DrawText(rows[i].sub, static_cast<UINT32>(wcslen(rows[i].sub)), fmtHint_, &hr, brush_, D2D1_DRAW_TEXT_OPTIONS_CLIP);
        }
        float midY = (rc.top + rc.bottom) * 0.5f;
        D2D1_RECT_F trackRc{ 404.0f, midY - 7.0f, 440.0f, midY + 7.0f };
        if (isGlass) DrawLiquidGlassSwitch(trackRc, swPos_[i], isDark);
        else         DrawMaterialSwitch(trackRc, swPos_[i], isDark);
    }

    const wchar_t* segTitles[3] = { L"\x041A\x043B\x0430\x0441\x0441\x0438\x0447\x0435\x0441\x043A\x0430\x044F", L"\x041A\x0430\x043F\x043B\x044F", L"\x0421\x043C\x0435\x0448\x043D\x0430\x044F" };
    int curAnim = static_cast<int>(draft.anim);
    for (int s = 0; s < 3; ++s) {
        D2D1_RECT_F sr = SegRect(s);
        D2D1_ROUNDED_RECT srr{ sr, ctrlRadius, ctrlRadius };
        bool active = (curAnim == s);
        if (isGlass) {
            if (active) { brush_->SetColor(ColorFromRgb(0x3B82F6, 0.38f)); rt_->FillRoundedRectangle(&srr, brush_); }
            else if (hoverSeg_ == s) { brush_->SetColor(ColorFromRgb(0xFFFFFF, 0.08f)); rt_->FillRoundedRectangle(&srr, brush_); }
            DrawLiquidGlassChrome(rt_, brush_, sr, ctrlRadius, !isDark, true, 0.55f, active ? 0.70f : 0.45f);
            brush_->SetColor(ColorFromRgb(active ? 0xFFFFFF : textMain, 1.0f));
        } else {
            if (active) {
                brush_->SetColor(ColorFromRgb(isDark ? 0x2563EB : 0x1A73E8, 1.0f));
                rt_->FillRoundedRectangle(&srr, brush_);
                brush_->SetColor(ColorFromRgb(0xFFFFFF, 1.0f));
            } else {
                brush_->SetColor(ColorFromRgb(isDark ? 0x1E222E : 0xEDF1F7, hoverSeg_ == s ? 1.0f : 0.85f));
                rt_->FillRoundedRectangle(&srr, brush_);
                brush_->SetColor(ColorFromRgb(isDark ? 0x334155 : 0xCBD5E1, 0.7f));
                rt_->DrawRoundedRectangle(&srr, brush_, 1.0f, nullptr);
                brush_->SetColor(ColorFromRgb(textMain, 0.9f));
            }
        }
        if (fmtBtn_) rt_->DrawText(segTitles[s], static_cast<UINT32>(wcslen(segTitles[s])), fmtBtn_, &sr, brush_, D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }

    const wchar_t* btnTitles[3] = { L"\x0422\x0435\x0441\x0442", L"\x0421\x043E\x0445\x0440\x0430\x043D\x0438\x0442\x044C", L"\x0417\x0430\x043A\x0440\x044B\x0442\x044C" };
    for (int b = 0; b < 3; ++b) {
        D2D1_RECT_F br = BtnRect(b);
        D2D1_ROUNDED_RECT brr{ br, ctrlRadius, ctrlRadius };
        if (isGlass) {
            if (b == 1) { brush_->SetColor(ColorFromRgb(0x3B82F6, hoverBtn_ == b ? 0.52f : 0.40f)); rt_->FillRoundedRectangle(&brr, brush_); }
            else if (hoverBtn_ == b) { brush_->SetColor(ColorFromRgb(0xFFFFFF, 0.10f)); rt_->FillRoundedRectangle(&brr, brush_); }
            DrawLiquidGlassChrome(rt_, brush_, br, ctrlRadius, !isDark, true, 0.65f, 0.65f);
            brush_->SetColor(ColorFromRgb((b == 1 || isDark) ? 0xFFFFFF : 0x0F172A, 1.0f));
        } else {
            if (b == 1) {
                brush_->SetColor(ColorFromRgb(hoverBtn_ == b ? (isDark ? 0x3B82F6 : 0x1765CC) : (isDark ? 0x2563EB : 0x1A73E8), 1.0f));
                rt_->FillRoundedRectangle(&brr, brush_);
                brush_->SetColor(ColorFromRgb(0xFFFFFF, 1.0f));
            } else {
                brush_->SetColor(ColorFromRgb(isDark ? 0x1E222E : 0xFFFFFF, hoverBtn_ == b ? 1.0f : 0.9f));
                rt_->FillRoundedRectangle(&brr, brush_);
                brush_->SetColor(ColorFromRgb(isDark ? 0x334155 : 0xCBD5E1, 0.9f));
                rt_->DrawRoundedRectangle(&brr, brush_, 1.0f, nullptr);
                brush_->SetColor(ColorFromRgb(textMain, 1.0f));
            }
        }
        if (fmtBtn_) rt_->DrawText(btnTitles[b], static_cast<UINT32>(wcslen(btnTitles[b])), fmtBtn_, &br, brush_, D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }

    if (rt_->EndDraw() == D2DERR_RECREATE_TARGET) {
        auto rel = [](auto*& p) { if (p) { p->Release(); p = nullptr; } };
        rel(brush_); rel(rt_);
    }
}

void SettingsWindow::HandleHitMove(float xDip, float yDip) {
    int nr = -1, ns = -1, nb = -1;
    for (int i = 0; i < 6; ++i) if (PtIn(RowHitRect(i), xDip, yDip)) { nr = i; break; }
    for (int s = 0; s < 3; ++s) if (PtIn(SegRect(s), xDip, yDip))    { ns = s; break; }
    for (int b = 0; b < 3; ++b) if (PtIn(BtnRect(b), xDip, yDip))    { nb = b; break; }
    if (nr != hoverRow_ || ns != hoverSeg_ || nb != hoverBtn_) {
        hoverRow_ = nr; hoverSeg_ = ns; hoverBtn_ = nb;
        InvalidateRect(hwnd, nullptr, FALSE);
    }
}

void SettingsWindow::HandleClick(float xDip, float yDip) {
    for (int i = 0; i < 6; ++i) {
        if (PtIn(RowHitRect(i), xDip, yDip)) {
            if (i == 0) draft.style = (draft.style == DesignStyle::Glass) ? DesignStyle::MaterialYou3 : DesignStyle::Glass;
            else if (i == 1) draft.glow = (draft.glow == GlowMode::Glow) ? GlowMode::Normal : GlowMode::Glow;
            else if (i == 2) draft.theme = (draft.theme == ColorTheme::Light) ? ColorTheme::Dark : ColorTheme::Light;
            else if (i == 3) draft.shape = (draft.shape == CardShape::Square) ? CardShape::Rounded : CardShape::Square;
            else if (i == 4) draft.borderMode = (draft.borderMode == BorderMode::LeftOnly) ? BorderMode::Full : BorderMode::LeftOnly;
            else if (i == 5) draft.hideStockBanners = !draft.hideStockBanners;
            SyncTargetsFromDraft(false);
            StartAnimTimer();
            InvalidateRect(hwnd, nullptr, FALSE);
            return;
        }
    }
    for (int s = 0; s < 3; ++s) {
        if (PtIn(SegRect(s), xDip, yDip)) { draft.anim = static_cast<AnimStyle>(s); InvalidateRect(hwnd, nullptr, FALSE); return; }
    }
    if (PtIn(BtnRect(0), xDip, yDip)) {
        if (mgr_) {
            mgr_->ApplySettings(draft, true);
            mgr_->Push(NotificationItem{
                L"NotificationsYou3 v1.2.1",
                L"\x041F\x0440\x043E\x0432\x0435\x0440\x043A\x0430 \x0432\x044B\x0431\x0440\x0430\x043D\x043D\x044B\x0445 \x043D\x0430\x0441\x0442\x0440\x043E\x0435\x043A \x0438 \x0430\x043D\x0438\x043C\x0430\x0446\x0438\x0438 (\x0430\x0432\x0442\x043E\x0440: Lorkken).",
                *FindThemeByKey(L"discord"),
                L"Discord",
                L""
            }, false);
        }
        return;
    }
    if (PtIn(BtnRect(1), xDip, yDip)) { if (mgr_) mgr_->ApplySettings(draft, true); Close(); return; }
    if (PtIn(BtnRect(2), xDip, yDip)) { Close(); return; }
}

LRESULT CALLBACK SettingsWindow::WndProc(HWND h, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* self = reinterpret_cast<SettingsWindow*>(GetWindowLongPtrW(h, GWLP_USERDATA));
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = reinterpret_cast<SettingsWindow*>(cs->lpCreateParams);
        SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        return TRUE;
    }
    if (!self) return DefWindowProcW(h, msg, wParam, lParam);

    switch (msg) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: { PAINTSTRUCT ps{}; BeginPaint(h, &ps); self->Render(); EndPaint(h, &ps); return 0; }
    case WM_TIMER: if (wParam == ID_SETTINGS_ANIM_TMR) self->TickAnim(); return 0;
    case WM_MOUSEMOVE: {
        if (!self->mouseTracked_) { self->mouseTracked_ = true; TRACKMOUSEEVENT tme{ sizeof(tme), TME_LEAVE, h, 0 }; TrackMouseEvent(&tme); }
        float x = static_cast<float>(static_cast<short>(LOWORD(lParam))) / self->scale_;
        float y = static_cast<float>(static_cast<short>(HIWORD(lParam))) / self->scale_;
        self->HandleHitMove(x, y);
        return 0;
    }
    case WM_MOUSELEAVE:
        self->mouseTracked_ = false; self->hoverRow_ = self->hoverSeg_ = self->hoverBtn_ = -1;
        InvalidateRect(h, nullptr, FALSE);
        return 0;
    case WM_LBUTTONUP: {
        float x = static_cast<float>(static_cast<short>(LOWORD(lParam))) / self->scale_;
        float y = static_cast<float>(static_cast<short>(HIWORD(lParam))) / self->scale_;
        self->HandleClick(x, y);
        return 0;
    }
    case WM_CLOSE: DestroyWindow(h); return 0;
    case WM_DESTROY:
        if (self->animRunning_) { self->animRunning_ = false; KillTimer(h, ID_SETTINGS_ANIM_TMR); }
        self->ReleaseTargetAndFonts();
        self->hwnd = nullptr;
        return 0;
    }
    return DefWindowProcW(h, msg, wParam, lParam);
}

// =============================================================================
// Реализация NotificationManager
// =============================================================================
bool NotificationManager::Init(HINSTANCE inst) {
    hInst = inst;
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory), nullptr, reinterpret_cast<void**>(&d2dFactory));
    DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(&dwriteFactory));

    settings = LoadAppSettings();
    watcher.Init();

    WNDCLASSEXW wc{}; wc.cbSize = sizeof(wc); wc.lpfnWndProc = ManagerWndProc; wc.hInstance = hInst;
    wc.lpszClassName = L"NotificationsYou3ManagerClass"; RegisterClassExW(&wc);

    WNDCLASSEXW cwc{}; cwc.cbSize = sizeof(cwc); cwc.lpfnWndProc = NotificationCard::WndProc; cwc.hInstance = hInst;
    cwc.hCursor = LoadCursorW(nullptr, IDC_ARROW); cwc.lpszClassName = L"NotificationsYou3CardClass"; RegisterClassExW(&cwc);

    WNDCLASSEXW swc{}; swc.cbSize = sizeof(swc); swc.lpfnWndProc = SettingsWindow::WndProc; swc.hInstance = hInst;
    swc.hCursor = LoadCursorW(nullptr, IDC_ARROW); swc.lpszClassName = L"NotificationsYou3SettingsD2DClass"; RegisterClassExW(&swc);

    msgHwnd = CreateWindowExW(0, wc.lpszClassName, L"NotificationsYou3Manager", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, hInst, this);
    SetupTrayIcon();

    lastTickMs = NowMs();
    SetTimer(msgHwnd, ID_TRAY_TIMER_POLL, POLL_INTERVAL_MS, nullptr);
    return true;
}

void NotificationManager::Shutdown() {
    KillTimer(msgHwnd, ID_TRAY_TIMER_POLL);
    KillTimer(msgHwnd, ID_TRAY_TIMER_DEMO);
    settingsWin.Close();

    for (auto* c : activeCards) delete c;
    activeCards.clear();

    Shell_NotifyIconW(NIM_DELETE, &nid);
    if (trayIcon) DestroyIcon(trayIcon);
    if (dwriteFactory) dwriteFactory->Release();
    if (d2dFactory) d2dFactory->Release();
    CoUninitialize();
}

void NotificationManager::ApplySettings(const AppSettings& newSet, bool syncRegistryHide) {
    if (syncRegistryHide && newSet.hideStockBanners != settings.hideStockBanners) {
        silencedInSession.clear();
        SetHideStockBannersAll(newSet.hideStockBanners);
    }
    settings = newSet;
    SaveAppSettings(settings);
}

void NotificationManager::OpenSettings() {
    RECT monRc{};
    UINT dpi = GetPrimaryMonitorInfo(monRc);
    settingsWin.Open(hInst, d2dFactory, dwriteFactory, settings, this, monRc, dpi);
}

void NotificationManager::Push(NotificationItem item, bool checkDedup) {
    double now = NowMs();

    if (settings.hideStockBanners && !item.primaryId.empty()) {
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
        if (found != recentSignatures.end() && (now - found->second) < DEDUP_WINDOW_MS) return;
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

    if (settings.style == DesignStyle::Glass && activeCards.empty()) {
        int padPx = static_cast<int>(std::ceil(32.0f * scale));
        int maxBottomPx = static_cast<int>(std::ceil(640.0f * scale));
        backdrop.Refresh(leftPx - padPx, monRc.top, cardWpx + padPx * 2, maxBottomPx);
    }

    int topPx = ComputeSlotTopPx(activeCards.size(), monRc, scale);
    auto* card = new NotificationCard(std::move(item), settings, this);
    if (!card->Init(hInst, d2dFactory, dwriteFactory, backdrop, monRc, leftPx, topPx, dpi)) {
        delete card;
        return;
    }
    activeCards.push_back(card);
}

void NotificationManager::OnAnimTick() {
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

UINT NotificationManager::GetPrimaryMonitorInfo(RECT& outRc) {
    HMONITOR mon = MonitorFromPoint(POINT{ 0, 0 }, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{}; mi.cbSize = sizeof(mi);
    GetMonitorInfoW(mon, &mi);
    outRc = mi.rcMonitor;

    UINT dpi = 96;
    if (HMODULE user32 = GetModuleHandleW(L"user32.dll")) {
        using FnGetDpiForSystem = UINT (WINAPI*)();
        if (auto fn = reinterpret_cast<FnGetDpiForSystem>(GetProcAddress(user32, "GetDpiForSystem"))) dpi = fn();
    }
    return dpi ? dpi : 96;
}

int NotificationManager::ComputeSlotTopPx(size_t index, const RECT& monRc, float scale) const {
    float yDip = TOP_MARGIN_DIP;
    for (size_t i = 0; i < index && i < activeCards.size(); ++i) {
        yDip += activeCards[i]->cardHeightDip + STACK_GAP_DIP;
    }
    return monRc.top + static_cast<int>(std::round(yDip * scale));
}

void NotificationManager::Relayout() {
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

void NotificationManager::SetupTrayIcon() {
    const int sz = 32;
    HDC scDC = GetDC(nullptr);
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = sz; bmi.bmiHeader.biHeight = -sz;
    bmi.bmiHeader.biPlanes = 1; bmi.bmiHeader.biBitCount = 32; bmi.bmiHeader.biCompression = BI_RGB;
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
    ii.fIcon = TRUE; ii.hbmColor = colorBmp; ii.hbmMask = maskBmp;
    trayIcon = CreateIconIndirect(&ii);
    DeleteObject(colorBmp);
    DeleteObject(maskBmp);

    nid.cbSize = sizeof(nid);
    nid.hWnd = msgHwnd;
    nid.uID = 1;
    nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    nid.uCallbackMessage = WM_TRAYICON;
    nid.hIcon = trayIcon;
    wcsncpy_s(nid.szTip, L"NotificationsYou3 v1.2.1 (by Lorkken)", _TRUNCATE);
    Shell_NotifyIconW(NIM_ADD, &nid);
}

void NotificationManager::ShowTrayMenu() {
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, CMD_OPEN_SETTINGS, L"\x041D\x0430\x0441\x0442\x0440\x043E\x0439\x043A\x0438...");
    SetMenuDefaultItem(menu, CMD_OPEN_SETTINGS, FALSE);
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, CMD_TEST_DISCORD,  L"\x0422\x0435\x0441\x0442: Discord (\x0441\x0438\x043D\x044F\x044F \x0440\x0430\x043C\x043A\x0430)");
    AppendMenuW(menu, MF_STRING, CMD_TEST_TELEGRAM, L"\x0422\x0435\x0441\x0442: Telegram (\x0433\x043E\x043B\x0443\x0431\x0430\x044F \x0440\x0430\x043C\x043A\x0430)");
    AppendMenuW(menu, MF_STRING, CMD_TEST_FIREFOX,  L"\x0422\x0435\x0441\x0442: Firefox (\x043E\x0440\x0430\x043D\x0436\x0435\x0432\x0430\x044F \x0440\x0430\x043C\x043A\x0430)");
    AppendMenuW(menu, MF_STRING, CMD_TEST_SPOTIFY,  L"\x0422\x0435\x0441\x0442: Spotify (\x0437\x0435\x043B\x0451\x043D\x0430\x044F \x0440\x0430\x043C\x043A\x0430)");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, CMD_TEST_DEMO,     L"\x0414\x0435\x043C\x043E-\x0441\x0435\x0440\x0438\x044F (\x0432\x0441\x0435 \x0441\x0440\x0430\x0437\x0443)");
    AppendMenuW(menu, MF_STRING | (settings.hideStockBanners ? MF_CHECKED : MF_UNCHECKED), CMD_TOGGLE_HIDE_BANNERS, L"\x0421\x043A\x0440\x044B\x0432\x0430\x0442\x044C \x0441\x0442\x0430\x043D\x0434\x0430\x0440\x0442\x043D\x044B\x0435 \x0431\x0430\x043D\x043D\x0435\x0440\x044B Windows");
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

LRESULT CALLBACK NotificationManager::ManagerWndProc(HWND h, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* self = reinterpret_cast<NotificationManager*>(GetWindowLongPtrW(h, GWLP_USERDATA));
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = reinterpret_cast<NotificationManager*>(cs->lpCreateParams);
        SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        return TRUE;
    }
    if (!self) return DefWindowProcW(h, msg, wParam, lParam);

    switch (msg) {
    case WM_CLOSE: PostQuitMessage(0); return 0;
    case WM_TIMER:
        if (wParam == ID_TRAY_TIMER_POLL) {
            for (auto& item : self->watcher.PollNew()) self->Push(std::move(item), true);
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
        if (LOWORD(lParam) == WM_RBUTTONUP) self->ShowTrayMenu();
        else if (LOWORD(lParam) == WM_LBUTTONUP || LOWORD(lParam) == WM_LBUTTONDBLCLK) self->OpenSettings();
        return 0;

    case WM_COMMAND:
        switch (LOWORD(wParam)) {
        case CMD_OPEN_SETTINGS: self->OpenSettings(); break;
        case CMD_TEST_DISCORD:
            self->Push(NotificationItem{ L"Alex \x2022 #general", L"\x0417\x0430\x043B\x0435\x0442\x0430\x0439 \x0432 \x0433\x043E\x043B\x043E\x0441\x043E\x0432\x043E\x0439 \x043A\x0430\x043D\x0430\x043B, \x043C\x044B \x0443\x0436\x0435 \x043D\x0430\x0447\x0430\x043B\x0438 \x043A\x0430\x0442\x043A\x0443!", *FindThemeByKey(L"discord"), L"Discord", L"" }, false);
            break;
        case CMD_TEST_TELEGRAM:
            self->Push(NotificationItem{ L"\x041C\x0430\x0440\x0438\x044F", L"\x0421\x043A\x0438\x043D\x0443\x043B\x0430 \x0430\x0440\x0445\x0438\x0432 \x0441 \x043C\x0430\x043A\x0435\x0442\x0430\x043C\x0438, \x043F\x043E\x0441\x043C\x043E\x0442\x0440\x0438 \x043A\x0430\x043A \x0431\x0443\x0434\x0435\x0442 \x0432\x0440\x0435\x043C\x044F \xD83D\xDE42", *FindThemeByKey(L"telegram"), L"Telegram", L"" }, false);
            break;
        case CMD_TEST_FIREFOX:
            self->Push(NotificationItem{ L"\x0417\x0430\x0433\x0440\x0443\x0437\x043A\x0430 \x0437\x0430\x0432\x0435\x0440\x0448\x0435\x043D\x0430", L"\x0424\x0430\x0439\x043B notificationsyou3-v1.2.1.zip \x0443\x0441\x043F\x0435\x0448\x043D\x043E \x0441\x043A\x0430\x0447\x0430\x043D.", *FindThemeByKey(L"firefox"), L"Firefox", L"" }, false);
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
            self->settings.hideStockBanners = !self->settings.hideStockBanners;
            self->silencedInSession.clear();
            SetHideStockBannersAll(self->settings.hideStockBanners);
            if (self->settingsWin.hwnd && IsWindow(self->settingsWin.hwnd)) self->settingsWin.SyncFromExternal(self->settings);
            break;
        case CMD_WIN_SETTINGS: ShellExecuteW(nullptr, L"open", L"ms-settings:notifications", nullptr, nullptr, SW_SHOWNORMAL); break;
        case CMD_EXIT: PostQuitMessage(0); break;
        }
        return 0;
    }
    return DefWindowProcW(h, msg, wParam, lParam);
}

// =============================================================================
// Реализация NotificationCard (Классическая, Капля, Смешная с осколками)
// =============================================================================
bool NotificationCard::Init(
    HINSTANCE hInst,
    ID2D1Factory* d2dFactory,
    IDWriteFactory* dwriteFactory,
    const BackdropStripCache& backdrop,
    const RECT& monRc,
    int targetLeftPx,
    int targetTopPx,
    UINT screenDpi
) {
    d2dFactory_ = d2dFactory; dwriteFactory_ = dwriteFactory;
    monRc_ = monRc;
    dpi = screenDpi; scale = static_cast<float>(dpi) / 96.0f;
    padDip = (settings.glow == GlowMode::Glow && settings.style != DesignStyle::Glass) ? 14.0f : 4.0f;

    dwriteFactory_->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 11.0f, L"", &fmtApp_);
    dwriteFactory_->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_MEDIUM,    DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 10.8f, L"", &fmtStatus_);
    dwriteFactory_->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_BOLD,      DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 13.8f, L"", &fmtTitle_);
    dwriteFactory_->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_REGULAR,   DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 12.4f, L"", &fmtBody_);

    if (fmtApp_) { fmtApp_->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP); fmtApp_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER); fmtApp_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER); }
    if (fmtStatus_) fmtStatus_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    if (fmtTitle_) {
        fmtTitle_->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        IDWriteInlineObject* ellipsis = nullptr;
        if (SUCCEEDED(dwriteFactory_->CreateEllipsisTrimmingSign(fmtTitle_, &ellipsis)) && ellipsis) {
            DWRITE_TRIMMING trim{ DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0 };
            fmtTitle_->SetTrimming(&trim, ellipsis);
            ellipsis->Release();
        }
    }
    if (fmtBody_) fmtBody_->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);

    D2D1_STROKE_STYLE_PROPERTIES ssp{}; ssp.startCap = D2D1_CAP_STYLE_ROUND; ssp.endCap = D2D1_CAP_STYLE_ROUND;
    d2dFactory_->CreateStrokeStyle(&ssp, nullptr, 0, &roundCapStyle_);

    const float textMaxW = CARD_WIDTH_DIP - 44.0f;
    const std::wstring& appName = item.appLabel.empty() ? item.theme.displayName : item.appLabel;
    if (fmtApp_) {
        dwriteFactory_->CreateTextLayout(appName.c_str(), static_cast<UINT32>(appName.size()), fmtApp_, 180.0f, 20.0f, &layoutApp_);
        if (layoutApp_) {
            DWRITE_TEXT_METRICS tm{};
            if (SUCCEEDED(layoutApp_->GetMetrics(&tm))) {
                chipWidthDip_ = std::min(180.0f, tm.widthIncludingTrailingWhitespace) + 20.0f;
                layoutApp_->SetMaxWidth(chipWidthDip_);
            }
        }
    }
    if (fmtTitle_) dwriteFactory_->CreateTextLayout(item.title.c_str(), static_cast<UINT32>(item.title.size()), fmtTitle_, textMaxW, 22.0f, &layoutTitle_);
    float bodyLinesH = 18.0f;
    if (fmtBody_ && SUCCEEDED(dwriteFactory_->CreateTextLayout(item.body.c_str(), static_cast<UINT32>(item.body.size()), fmtBody_, textMaxW, 120.0f, &layoutBody_)) && layoutBody_) {
        DWRITE_TEXT_METRICS tm{};
        if (SUCCEEDED(layoutBody_->GetMetrics(&tm))) bodyLinesH = std::clamp(tm.height, 18.0f, 58.0f);
    }

    cardHeightDip = std::max(82.0f, 70.0f + bodyLinesH);
    winPxW = static_cast<int>(std::ceil((CARD_WIDTH_DIP + padDip * 2.0f) * scale));
    winPxH = static_cast<int>(std::ceil((cardHeightDip + padDip * 2.0f) * scale));

    targetCardLeftPx = targetLeftPx;
    targetCardTopPx  = targetTopPx;
    animTargetX = static_cast<float>(targetLeftPx);
    animTargetY = static_cast<float>(targetTopPx);

    createdMs = NowMs();
    posAnimStartMs = createdMs;
    isEntranceAnim = true;

    if (settings.anim == AnimStyle::Drop) {
        animStartX = animTargetX;
        animCurrentX = animTargetX;
        animStartY = static_cast<float>(monRc_.top) - cardHeightDip * 0.4f * scale;
        animCurrentY = animStartY;
        posAnimDurMs = 560.0;
    } else if (settings.anim == AnimStyle::Funny) {
        animStartX = static_cast<float>(monRc_.left);
        animCurrentX = animStartX;
        animStartY = static_cast<float>(monRc_.bottom - monRc_.top) * 0.55f;
        animCurrentY = animStartY;
        posAnimDurMs = 1150.0;
    } else {
        animStartX = animTargetX;
        animCurrentX = animTargetX;
        animStartY = static_cast<float>(targetTopPx) - 96.0f * scale;
        animCurrentY = animStartY;
        posAnimDurMs = 340.0;
    }

    int winX = static_cast<int>(std::round(animCurrentX)) - static_cast<int>(std::round(padDip * scale));
    int winY = static_cast<int>(std::round(animCurrentY)) - static_cast<int>(std::round(padDip * scale));

    hwnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"NotificationsYou3CardClass", L"", WS_POPUP, winX, winY, winPxW, winPxH, nullptr, nullptr, hInst, this);
    if (!hwnd) return false;

    CreateRenderTargetAndCache(backdrop);
    RenderContent(settings.anim == AnimStyle::Classic ? 0.0f : 1.0f, 0.0f);
    ShowWindow(hwnd, SW_SHOWNOACTIVATE);
    return true;
}

void NotificationCard::CreateRenderTargetAndCache(const BackdropStripCache& backdrop) {
    HDC screenDC = GetDC(nullptr);
    memDC_ = CreateCompatibleDC(screenDC);
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = winPxW; bmi.bmiHeader.biHeight = -winPxH;
    bmi.bmiHeader.biPlanes = 1; bmi.bmiHeader.biBitCount = 32; bmi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    dibBmp_ = CreateDIBSection(screenDC, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    dibBits_ = reinterpret_cast<uint8_t*>(bits);
    oldObj_ = SelectObject(memDC_, dibBmp_);
    ReleaseDC(nullptr, screenDC);

    D2D1_RENDER_TARGET_PROPERTIES props{ D2D1_RENDER_TARGET_TYPE_DEFAULT, D2D1_PIXEL_FORMAT{ DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED }, static_cast<float>(dpi), static_cast<float>(dpi), D2D1_RENDER_TARGET_USAGE_NONE, D2D1_FEATURE_LEVEL_DEFAULT };
    if (FAILED(d2dFactory_->CreateDCRenderTarget(&props, &rt_)) || !rt_) return;
    rt_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    RECT rc{ 0, 0, winPxW, winPxH };
    rt_->BindDC(memDC_, &rc);
    rt_->CreateSolidColorBrush(D2D1_COLOR_F{ 0, 0, 0, 1 }, &solidBrush_);

    const D2D1_RECT_F cardRc{ padDip, padDip, padDip + CARD_WIDTH_DIP, padDip + cardHeightDip };
    const D2D1_BRUSH_PROPERTIES identityBp{ 1.0f, D2D1_MATRIX_3X2_F{ 1,0,0,1,0,0 } };
    const bool isSquare   = (settings.shape == CardShape::Square);
    const bool isLeftOnly = (settings.borderMode == BorderMode::LeftOnly);
    const float radius    = isSquare ? 0.0f : CORNER_RADIUS_DIP;

    {
        D2D1_GRADIENT_STOP stops[2]{
            { 0.0f, ColorFromRgb(item.theme.borderLightRgb, 1.0f) },
            { 1.0f, ColorFromRgb(item.theme.borderRgb, 1.0f) }
        };
        ID2D1GradientStopCollection* gsc = nullptr;
        if (SUCCEEDED(rt_->CreateGradientStopCollection(stops, 2, D2D1_GAMMA_2_2, D2D1_EXTEND_MODE_CLAMP, &gsc)) && gsc) {
            D2D1_POINT_2F p0{ cardRc.left, cardRc.top };
            D2D1_POINT_2F p1 = isLeftOnly ? D2D1_POINT_2F{ cardRc.left, cardRc.bottom } : D2D1_POINT_2F{ cardRc.right, cardRc.bottom };
            D2D1_LINEAR_GRADIENT_BRUSH_PROPERTIES lgbp{ p0, p1 };
            rt_->CreateLinearGradientBrush(&lgbp, &identityBp, gsc, &borderBrush_);
            gsc->Release();
        }
    }

    if (settings.style == DesignStyle::Glass && !backdrop.blurredBgra.empty()) {
        bgSmallW_ = backdrop.smallW; bgSmallH_ = backdrop.smallH;
        bgStripLeftPx_ = backdrop.stripLeftPx; bgStripTopPx_ = backdrop.stripTopPx;
        bgStripWidthPx_ = backdrop.stripWidthPx; bgStripHeightPx_ = backdrop.stripHeightPx;
        D2D1_BITMAP_PROPERTIES bp{ D2D1_PIXEL_FORMAT{ DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED }, 96.0f, 96.0f };
        rt_->CreateBitmap(D2D1_SIZE_U{ static_cast<UINT32>(bgSmallW_), static_cast<UINT32>(bgSmallH_) }, backdrop.blurredBgra.data(), static_cast<UINT32>(bgSmallW_ * 4), &bp, &bgBmp_);
    }
}

void NotificationCard::CleanupResources() {
    auto safeRel = [](auto*& p) { if (p) { p->Release(); p = nullptr; } };
    safeRel(snapBmp_); safeRel(bgBmp_); safeRel(solidBrush_); safeRel(borderBrush_);
    safeRel(roundCapStyle_);
    safeRel(layoutApp_); safeRel(layoutTitle_); safeRel(layoutBody_);
    safeRel(fmtApp_); safeRel(fmtStatus_); safeRel(fmtTitle_); safeRel(fmtBody_);
    safeRel(rt_);
    if (memDC_) {
        if (oldObj_) SelectObject(memDC_, oldObj_);
        if (dibBmp_) DeleteObject(dibBmp_);
        DeleteDC(memDC_); memDC_ = nullptr; dibBmp_ = nullptr; oldObj_ = nullptr; dibBits_ = nullptr;
    }
}

void NotificationCard::SetSlotTarget(int newLeftPx, int newTopPx) {
    if (isClosing) return;
    targetCardLeftPx = newLeftPx;
    targetCardTopPx = newTopPx;
    animTargetX = static_cast<float>(newLeftPx);
    if (std::abs(static_cast<float>(newTopPx) - animTargetY) < 0.5f) return;

    animTargetY = static_cast<float>(newTopPx);
    if (!isEntranceAnim) {
        animStartY = animCurrentY;
        posAnimStartMs = NowMs();
        posAnimDurMs = 240.0;
    }
}

void NotificationCard::EnterShatterMode() {
    if (!dibBits_ || !rt_ || winPxW <= 0 || winPxH <= 0) {
        readyToRemove = true;
        return;
    }

    // Копируем текущее изображение карточки перед расширением окна на высоту экрана
    std::vector<uint8_t> snapPixels(static_cast<size_t>(winPxW) * winPxH * 4);
    std::memcpy(snapPixels.data(), dibBits_, snapPixels.size());

    const int curLeftPx = static_cast<int>(std::round(animCurrentX));
    const int curTopPx  = static_cast<int>(std::round(animCurrentY));
    const int cardWpx   = static_cast<int>(std::round(CARD_WIDTH_DIP * scale));
    const int padPx     = static_cast<int>(std::round(240.0f * scale));

    shatterWinLeftPx_ = std::max<int>(monRc_.left, curLeftPx - padPx);
    int rightPx       = std::min<int>(monRc_.right, curLeftPx + cardWpx + padPx);
    shatterWinTopPx_  = std::max<int>(monRc_.top, curTopPx - static_cast<int>(std::round(90.0f * scale)));
    int bottomPx      = monRc_.bottom;

    shatterWinW_ = std::max(1, rightPx - shatterWinLeftPx_);
    shatterWinH_ = std::max(1, bottomPx - shatterWinTopPx_);

    const int oldW = winPxW;
    const int oldH = winPxH;

    // Освобождаем старый DIB/RT и создаём большой под область падения осколков
    if (rt_) { rt_->Release(); rt_ = nullptr; }
    if (solidBrush_) { solidBrush_->Release(); solidBrush_ = nullptr; }
    if (memDC_) {
        if (oldObj_) SelectObject(memDC_, oldObj_);
        if (dibBmp_) DeleteObject(dibBmp_);
        DeleteDC(memDC_); memDC_ = nullptr; dibBmp_ = nullptr; oldObj_ = nullptr; dibBits_ = nullptr;
    }

    HDC screenDC = GetDC(nullptr);
    memDC_ = CreateCompatibleDC(screenDC);
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = shatterWinW_; bmi.bmiHeader.biHeight = -shatterWinH_;
    bmi.bmiHeader.biPlanes = 1; bmi.bmiHeader.biBitCount = 32; bmi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    dibBmp_ = CreateDIBSection(screenDC, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    dibBits_ = reinterpret_cast<uint8_t*>(bits);
    oldObj_ = SelectObject(memDC_, dibBmp_);
    ReleaseDC(nullptr, screenDC);

    D2D1_RENDER_TARGET_PROPERTIES props{ D2D1_RENDER_TARGET_TYPE_DEFAULT, D2D1_PIXEL_FORMAT{ DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED }, static_cast<float>(dpi), static_cast<float>(dpi), D2D1_RENDER_TARGET_USAGE_NONE, D2D1_FEATURE_LEVEL_DEFAULT };
    if (FAILED(d2dFactory_->CreateDCRenderTarget(&props, &rt_)) || !rt_) {
        readyToRemove = true;
        return;
    }
    RECT rc{ 0, 0, shatterWinW_, shatterWinH_ };
    rt_->BindDC(memDC_, &rc);

    D2D1_BITMAP_PROPERTIES bp{ D2D1_PIXEL_FORMAT{ DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED }, static_cast<float>(dpi), static_cast<float>(dpi) };
    if (FAILED(rt_->CreateBitmap(D2D1_SIZE_U{ static_cast<UINT32>(oldW), static_cast<UINT32>(oldH) }, snapPixels.data(), static_cast<UINT32>(oldW * 4), &bp, &snapBmp_)) || !snapBmp_) {
        readyToRemove = true;
        return;
    }

    // Разбиваем карточку на сетку 7x4 (28 реальных осколков самой карточки!)
    const int cols = 7, rows = 4;
    const float cellW = CARD_WIDTH_DIP / cols;
    const float cellH = cardHeightDip / rows;
    const float offX = static_cast<float>(curLeftPx - shatterWinLeftPx_) / scale;
    const float offY = static_cast<float>(curTopPx - shatterWinTopPx_) / scale;
    const uint32_t seedBase = static_cast<uint32_t>(NowMs());

    shards_.clear();
    shards_.reserve(cols * rows);
    for (int r = 0; r < rows; ++r) {
        for (int c = 0; c < cols; ++c) {
            uint32_t sd = seedBase ^ static_cast<uint32_t>((r * 31 + c) * 2654435761u);
            float rx = PseudoRand01(sd) - 0.5f;
            float ry = PseudoRand01(sd + 17u) - 0.5f;
            float ra = PseudoRand01(sd + 53u) - 0.5f;

            float sx0 = padDip + c * cellW;
            float sy0 = padDip + r * cellH;
            float sx1 = sx0 + cellW;
            float sy1 = sy0 + cellH;

            ShatterShard sh;
            sh.srcDip = D2D1_RECT_F{ sx0, sy0, sx1, sy1 };
            sh.halfW = cellW * 0.5f;
            sh.halfH = cellH * 0.5f;
            sh.x = offX + c * cellW + sh.halfW;
            sh.y = offY + r * cellH + sh.halfH;
            sh.vx = (static_cast<float>(c) - 3.0f) * 65.0f + rx * 140.0f;
            sh.vy = -120.0f - (rows - r) * 35.0f + ry * 110.0f;
            sh.angle = 0.0f;
            sh.angVel = ra * 11.0f;
            shards_.push_back(sh);
        }
    }

    isShattering_ = true;
}

void NotificationCard::RenderShatterFrame(double elapsedCloseMs, double dtMs) {
    if (!rt_ || !snapBmp_ || !hwnd) {
        readyToRemove = true;
        return;
    }

    const float dtSec = static_cast<float>(dtMs) / 1000.0f;
    const float gravity = 1450.0f;
    const float t = static_cast<float>(std::clamp(elapsedCloseMs / 1150.0, 0.0, 1.0));
    const float alpha = (t > 0.72f) ? std::max(0.0f, 1.0f - (t - 0.72f) / 0.28f) : 1.0f;

    if (t >= 1.0f) {
        readyToRemove = true;
        return;
    }

    for (auto& sh : shards_) {
        sh.vy += gravity * dtSec;
        sh.x  += sh.vx * dtSec;
        sh.y  += sh.vy * dtSec;
        sh.angle += sh.angVel * dtSec;
    }

    rt_->BeginDraw();
    rt_->Clear(D2D1_COLOR_F{ 0.0f, 0.0f, 0.0f, 0.0f });

    const D2D1_MATRIX_3X2_F identityMat{ 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f };
    for (const auto& sh : shards_) {
        float c = std::cos(sh.angle);
        float s = std::sin(sh.angle);
        D2D1_MATRIX_3X2_F mat{ c, s, -s, c, sh.x, sh.y };
        rt_->SetTransform(&mat);
        D2D1_RECT_F dst{ -sh.halfW, -sh.halfH, sh.halfW, sh.halfH };
        rt_->DrawBitmap(snapBmp_, &dst, alpha, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, &sh.srcDip);
    }
    rt_->SetTransform(&identityMat);
    rt_->EndDraw();

    POINT ptDst{ shatterWinLeftPx_, shatterWinTopPx_ };
    SIZE szWin{ shatterWinW_, shatterWinH_ };
    POINT ptSrc{ 0, 0 };
    BLENDFUNCTION bf{ AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
    UpdateLayeredWindow(hwnd, nullptr, &ptDst, &szWin, memDC_, &ptSrc, 0, &bf, ULW_ALPHA);
}

void NotificationCard::StartDismiss() {
    if (isClosing) return;
    isClosing = true;
    closeStartMs = NowMs();

    if (settings.anim == AnimStyle::Funny) {
        EnterShatterMode();
        return;
    }

    animStartY = animCurrentY;
    posAnimStartMs = closeStartMs;
    if (settings.anim == AnimStyle::Drop) {
        animTargetY = static_cast<float>(monRc_.top) - cardHeightDip * 0.4f * scale;
        posAnimDurMs = 340.0;
    } else {
        animTargetY = animCurrentY - 48.0f * scale;
        posAnimDurMs = 220.0;
    }
}

void NotificationCard::UpdateFrame(double nowMs, double dtMs) {
    if (isClosing && isShattering_) {
        RenderShatterFrame(nowMs - closeStartMs, dtMs);
        return;
    }

    float posT = static_cast<float>(std::clamp((nowMs - posAnimStartMs) / posAnimDurMs, 0.0, 1.0));
    if (isEntranceAnim && posT >= 1.0f) {
        isEntranceAnim = false;
    }

    // В анимации Funny обратный отсчёт начинается после приземления карточки на своё место
    if (!isClosing && !(settings.anim == AnimStyle::Funny && isEntranceAnim)) {
        remainingMs -= dtMs;
        if (remainingMs <= 0.0) { remainingMs = 0.0; StartDismiss(); return; }
    }

    if (isClosing) {
        if (settings.anim == AnimStyle::Drop) {
            // При закрытии Drop сначала сжимается в каплю (0..0.55), затем улетает наверх (0.50..1.0)
            float upT = std::clamp((posT - 0.45f) / 0.55f, 0.0f, 1.0f);
            animCurrentY = animStartY + (animTargetY - animStartY) * EaseInCubic(upT);
            if (posT >= 1.0f) { readyToRemove = true; return; }
            RenderContent(1.0f - EaseInCubic(std::clamp((posT - 0.72f) / 0.28f, 0.0f, 1.0f)), 1.0f - posT);
            return;
        }
        float closeT = static_cast<float>(std::clamp((nowMs - closeStartMs) / 210.0, 0.0, 1.0));
        animCurrentY = animStartY + (animTargetY - animStartY) * EaseInCubic(posT);
        float opacity = 1.0f - EaseInCubic(closeT);
        if (closeT >= 1.0f) { readyToRemove = true; return; }
        PresentOnly(opacity);
        return;
    }

    // Вход и удержание
    float animProgress = 1.0f;
    if (isEntranceAnim) {
        animProgress = posT;
        if (settings.anim == AnimStyle::Drop) {
            // Фаза 1 (0..0.38): капля падает с верхнего края; Фаза 2 (0.38..1.0): раскрывается на месте
            float dropU = std::clamp(posT / 0.38f, 0.0f, 1.0f);
            animCurrentX = animTargetX;
            animCurrentY = animStartY + (animTargetY - animStartY) * EaseOutCubic(dropU);
        } else if (settings.anim == AnimStyle::Funny) {
            // Полёт по всему экрану по синусоидам с плавным выходом в точку назначения
            float damp = std::pow(1.0f - posT, 1.25f);
            float scrW = static_cast<float>(monRc_.right - monRc_.left);
            float scrH = static_cast<float>(monRc_.bottom - monRc_.top);
            animCurrentX = animTargetX - std::cos(posT * 3.2f * kPi) * (scrW * 0.36f) * damp;
            animCurrentY = animTargetY + std::abs(std::sin(posT * 2.5f * kPi)) * (scrH * 0.56f) * damp;
            animCurrentX = std::clamp(animCurrentX, static_cast<float>(monRc_.left), static_cast<float>(monRc_.right) - CARD_WIDTH_DIP * scale);
            animCurrentY = std::clamp(animCurrentY, static_cast<float>(monRc_.top), static_cast<float>(monRc_.bottom) - cardHeightDip * scale);
        } else {
            animCurrentX = animTargetX;
            animCurrentY = animStartY + (animTargetY - animStartY) * EaseOutQuint(posT);
        }
    } else {
        animCurrentX = animTargetX;
        animCurrentY = animStartY + (animTargetY - animStartY) * EaseOutCubic(posT);
    }

    float opacity = 1.0f;
    if (settings.anim == AnimStyle::Classic) {
        float enterT = static_cast<float>(std::clamp((nowMs - createdMs) / 200.0, 0.0, 1.0));
        opacity = EaseOutCubic(enterT);
    }

    int secTenths = static_cast<int>(std::ceil(std::max(0.0, remainingMs) / 100.0));
    bool glassMoved  = (settings.style == DesignStyle::Glass && std::abs(animCurrentY - lastRenderedY_) >= 0.5f);
    bool dropActive  = (settings.anim == AnimStyle::Drop && isEntranceAnim);
    bool funnyFlying = (settings.anim == AnimStyle::Funny && isEntranceAnim);

    bool needRedraw = !hasRenderedOnce_
        || glassMoved
        || dropActive
        || funnyFlying
        || (secTenths != lastRenderedSecTenths_)
        || (isHovered != lastRenderedHover_)
        || (isCloseBtnHovered != lastRenderedCloseHover_)
        || (hoverBonusGiven != lastRenderedBonus_);

    if (needRedraw) {
        lastRenderedSecTenths_ = secTenths;
        lastRenderedY_ = animCurrentY;
        lastRenderedHover_ = isHovered;
        lastRenderedCloseHover_ = isCloseBtnHovered;
        lastRenderedBonus_ = hoverBonusGiven;
        hasRenderedOnce_ = true;
        RenderContent(opacity, animProgress);
    } else {
        PresentOnly(opacity);
    }
}

void NotificationCard::RenderContent(float opacity, float animProgress) {
    if (!rt_ || !hwnd || !solidBrush_) return;
    rt_->BeginDraw();
    rt_->Clear(D2D1_COLOR_F{ 0.0f, 0.0f, 0.0f, 0.0f });

    const bool isGlass    = (settings.style == DesignStyle::Glass);
    // Glass использует собственные блики и не должен получать M3-свечение.
    const bool isGlow     = (settings.glow == GlowMode::Glow) && !isGlass;
    const bool isLight    = (settings.theme == ColorTheme::Light);
    const bool isSquare   = (settings.shape == CardShape::Square);
    const bool isLeftOnly = (settings.borderMode == BorderMode::LeftOnly);

    // Определение активного цвета (в анимации Funny — переливание цветов во время полёта!)
    uint32_t activeBorderRgb      = item.theme.borderRgb;
    uint32_t activeBorderLightRgb = item.theme.borderLightRgb;
    if (settings.anim == AnimStyle::Funny && animProgress < 0.99f) {
        float hue = std::fmod(animProgress * 920.0f, 360.0f);
        uint32_t rainbow      = HslToRgb(hue, 0.92f, 0.58f);
        uint32_t rainbowLight = HslToRgb(hue, 0.95f, 0.76f);
        float blendToReal = std::clamp((animProgress - 0.78f) / 0.22f, 0.0f, 1.0f);
        activeBorderRgb      = MixRgb(rainbow, item.theme.borderRgb, blendToReal);
        activeBorderLightRgb = MixRgb(rainbowLight, item.theme.borderLightRgb, blendToReal);
    }

    const float targetRadius = isSquare ? 0.0f : CORNER_RADIUS_DIP;
    const D2D1_RECT_F fullCardRc{ padDip, padDip, padDip + CARD_WIDTH_DIP, padDip + cardHeightDip };

    // Для анимации «Капля» вычисляем морфирующийся прямоугольник
    D2D1_RECT_F cardRc = fullCardRc;
    float radius = targetRadius;
    float dropFillAlpha = 0.0f;
    float contentAlpha  = 1.0f;
    bool  isDropPhase   = (settings.anim == AnimStyle::Drop && animProgress < 0.999f);

    if (isDropPhase) {
        if (animProgress < 0.38f) {
            float u = std::clamp(animProgress / 0.38f, 0.0f, 1.0f);
            float w = 20.0f + 4.0f * std::sin(u * kPi);
            float h = 22.0f + 8.0f * (1.0f - u);
            float cx = padDip + CARD_WIDTH_DIP * 0.5f;
            float cy = padDip + cardHeightDip * 0.5f;
            cardRc = D2D1_RECT_F{ cx - w * 0.5f, cy - h * 0.5f, cx + w * 0.5f, cy + h * 0.5f };
            radius = std::min(w, h) * 0.5f;
            dropFillAlpha = 1.0f;
            contentAlpha  = 0.0f;
        } else {
            float v  = std::clamp((animProgress - 0.38f) / 0.62f, 0.0f, 1.0f);
            float ev = EaseOutBack(v);
            float w  = std::clamp(22.0f + (CARD_WIDTH_DIP - 22.0f) * ev, 22.0f, CARD_WIDTH_DIP);
            float h  = std::clamp(22.0f + (cardHeightDip - 22.0f) * EaseOutQuint(v), 22.0f, cardHeightDip);
            float cx = padDip + CARD_WIDTH_DIP * 0.5f;
            float cy = padDip + cardHeightDip * 0.5f;
            cardRc = D2D1_RECT_F{ cx - w * 0.5f, cy - h * 0.5f, cx + w * 0.5f, cy + h * 0.5f };
            radius = (h * 0.5f) * (1.0f - v) + targetRadius * v;
            dropFillAlpha = 1.0f - std::clamp((v - 0.05f) / 0.48f, 0.0f, 1.0f);
            contentAlpha  = std::clamp((v - 0.38f) / 0.52f, 0.0f, 1.0f);
        }
    }

    const D2D1_ROUNDED_RECT cardRR{ cardRc, radius, radius };

    // 1. Внешнее свечение. Для режима LeftOnly используем мягкие линии с
    // закруглёнными окончаниями вместо прямоугольной маски: она давала заметный обрыв.
    if (isGlow && (!isDropPhase || animProgress > 0.2f)) {
        if (isLeftOnly) {
            // Геометрия свечения повторяет текущую форму карточки. Во время Drop
            // радиус меняется каждый кадр, поэтому нельзя ориентироваться только
            // на финальную настройку shape.
            const float cardH = cardRc.bottom - cardRc.top;
            const float capInset = std::min(std::max(0.0f, radius), cardH * 0.5f);
            const D2D1_POINT_2F p0{ cardRc.left + 0.5f, cardRc.top + capInset };
            const D2D1_POINT_2F p1{ cardRc.left + 0.5f, cardRc.bottom - capInset };
            ID2D1StrokeStyle* capStyle = (radius > 0.5f) ? roundCapStyle_ : nullptr;
            for (int step = 7; step >= 1; --step) {
                const float width = 2.0f + step * 2.0f;
                const float a = std::exp(-static_cast<float>(step) * 0.40f) * (isLight ? 0.095f : 0.13f);
                solidBrush_->SetColor(ColorFromRgb(activeBorderRgb, a));
                rt_->DrawLine(p0, p1, solidBrush_, width, capStyle);
            }
        } else {
            for (int step = 7; step >= 1; --step) {
                const float exp = step * 1.6f;
                const float a = std::exp(-static_cast<float>(step) * 0.46f) * (isLight ? 0.085f : 0.115f);
                D2D1_ROUNDED_RECT gr{
                    D2D1_RECT_F{ cardRc.left - exp, cardRc.top - exp, cardRc.right + exp, cardRc.bottom + exp },
                    (isSquare && !isDropPhase) ? 0.0f : (radius + exp * 0.45f),
                    (isSquare && !isDropPhase) ? 0.0f : (radius + exp * 0.45f)
                };
                solidBrush_->SetColor(ColorFromRgb(activeBorderRgb, a));
                rt_->FillRoundedRectangle(&gr, solidBrush_);
            }
        }
    }

    // 2. Фон карточки: Liquid Glass или Material You 3
    if (dropFillAlpha < 0.99f) {
        if (isGlass && bgBmp_ && bgSmallW_ > 0 && bgSmallH_ > 0 && !(settings.anim == AnimStyle::Funny && animProgress < 0.99f)) {
            float sx = (static_cast<float>(bgStripWidthPx_) / scale) / static_cast<float>(bgSmallW_);
            float sy = (static_cast<float>(bgStripHeightPx_) / scale) / static_cast<float>(bgSmallH_);
            float tx = padDip - (static_cast<float>(static_cast<int>(animCurrentX) - bgStripLeftPx_) / scale);
            float ty = padDip - ((animCurrentY - static_cast<float>(bgStripTopPx_)) / scale);

            D2D1_BITMAP_BRUSH_PROPERTIES bbp{ D2D1_EXTEND_MODE_CLAMP, D2D1_EXTEND_MODE_CLAMP, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR };
            D2D1_BRUSH_PROPERTIES bp{ 1.0f, D2D1_MATRIX_3X2_F{ sx, 0.0f, 0.0f, sy, tx, ty } };
            ID2D1BitmapBrush* bgBrush = nullptr;
            if (SUCCEEDED(rt_->CreateBitmapBrush(bgBmp_, &bbp, &bp, &bgBrush)) && bgBrush) {
                rt_->FillRoundedRectangle(&cardRR, bgBrush);
                bgBrush->Release();
            }
            DrawLiquidGlassChrome(rt_, solidBrush_, cardRc, radius, isLight, true, 1.0f, 1.0f);
        } else if (isGlass) {
            DrawLiquidGlassChrome(rt_, solidBrush_, cardRc, radius, isLight, true, 1.0f, 1.0f);
        } else {
            uint32_t bg = isLight ? (isHovered ? 0xF5F7FC : 0xFFFFFF) : (isHovered ? 0x111216 : 0x0A0A0C);
            solidBrush_->SetColor(ColorFromRgb(bg, 1.0f));
            rt_->FillRoundedRectangle(&cardRR, solidBrush_);
        }
    }

    // Цветная заливка капли на начальной стадии Drop
    if (dropFillAlpha > 0.01f) {
        solidBrush_->SetColor(ColorFromRgb(activeBorderRgb, dropFillAlpha));
        rt_->FillRoundedRectangle(&cardRR, solidBrush_);
        if (isGlass) {
            DrawLiquidGlassChrome(rt_, solidBrush_, cardRc, radius, false, false, 0.55f, 0.55f);
        }
    }

    // 3. Внутренний ореол при Свечении. Создаём градиент относительно текущей
    // геометрии, поэтому во время «Капли» он не остаётся привязанным к старым координатам.
    if (isGlow && !isDropPhase && isLeftOnly) {
        D2D1_GRADIENT_STOP leftStops[3] = {
            { 0.00f, ColorFromRgb(activeBorderRgb, 0.24f) },
            { 0.38f, ColorFromRgb(activeBorderRgb, 0.095f) },
            { 1.00f, ColorFromRgb(activeBorderRgb, 0.0f) }
        };
        ID2D1GradientStopCollection* leftGsc = nullptr;
        if (SUCCEEDED(rt_->CreateGradientStopCollection(leftStops, 3, D2D1_GAMMA_2_2, D2D1_EXTEND_MODE_CLAMP, &leftGsc)) && leftGsc) {
            const D2D1_BRUSH_PROPERTIES identityBp{ 1.0f, D2D1_MATRIX_3X2_F{ 1,0,0,1,0,0 } };
            D2D1_LINEAR_GRADIENT_BRUSH_PROPERTIES leftProps{
                D2D1_POINT_2F{ cardRc.left + 5.0f, cardRc.top },
                D2D1_POINT_2F{ cardRc.left + 72.0f, cardRc.top }
            };
            ID2D1LinearGradientBrush* leftBrush = nullptr;
            if (SUCCEEDED(rt_->CreateLinearGradientBrush(&leftProps, &identityBp, leftGsc, &leftBrush)) && leftBrush) {
                rt_->FillRoundedRectangle(&cardRR, leftBrush);
                leftBrush->Release();
            }
            leftGsc->Release();
        }
    } else if (isGlow && !isDropPhase && !isLeftOnly) {
        for (int i = 1; i <= 3; ++i) {
            const float ins = 1.5f + i * 2.0f;
            D2D1_ROUNDED_RECT ir{
                D2D1_RECT_F{ cardRc.left + ins, cardRc.top + ins, cardRc.right - ins, cardRc.bottom - ins },
                isSquare ? 0.0f : std::max(2.0f, radius - ins),
                isSquare ? 0.0f : std::max(2.0f, radius - ins)
            };
            solidBrush_->SetColor(ColorFromRgb(activeBorderRgb, 0.14f - i * 0.038f));
            rt_->DrawRoundedRectangle(&ir, solidBrush_, 2.2f, nullptr);
        }
    }

    // 4. Обводка: LeftOnly остаётся левой полосой даже во время всей анимации Drop.
    // Для морфирующейся формы геометрия полосы каждый кадр строится по cardRc/radius.
    if (isLeftOnly) {
        // В LeftOnly не рисуем общий rounded-rect контур: даже тонкая обводка
        // превращала режим в полный периметр во время анимации «Капля».
        // Полоса пересчитывается по cardRc/radius на каждом кадре анимации.
        if (settings.anim == AnimStyle::Funny && animProgress < 0.99f) {
            solidBrush_->SetColor(ColorFromRgb(activeBorderRgb, 1.0f));
            FillLeftRoundedStripe(d2dFactory_, rt_, solidBrush_, cardRc, radius, 5.5f);
        } else if (borderBrush_) {
            FillLeftRoundedStripe(d2dFactory_, rt_, borderBrush_, cardRc, radius, 5.5f);
        } else {
            solidBrush_->SetColor(ColorFromRgb(activeBorderRgb, 1.0f));
            FillLeftRoundedStripe(d2dFactory_, rt_, solidBrush_, cardRc, radius, 5.5f);
        }
    } else if (!isDropPhase || animProgress >= 0.0f) {
        const float bw = isGlass ? 1.45f : (isGlow ? 2.3f : 2.1f);
        if ((settings.anim == AnimStyle::Funny || settings.anim == AnimStyle::Drop) && animProgress < 0.999f) {
            solidBrush_->SetColor(ColorFromRgb(activeBorderRgb, 1.0f));
            rt_->DrawRoundedRectangle(&cardRR, solidBrush_, bw, nullptr);
        } else if (borderBrush_) {
            rt_->DrawRoundedRectangle(&cardRR, borderBrush_, bw, nullptr);
        }
    }

    // 5. Контент внутри карточки (плавно проявляется в Drop и обрезается по морфингу)
    if (contentAlpha > 0.01f) {
        if (isDropPhase) rt_->PushAxisAlignedClip(&cardRc, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);

        const float contentX = fullCardRc.left + (isLeftOnly ? 22.0f : 20.0f);
        const float contentRight = fullCardRc.right - 44.0f;
        const D2D1_RECT_F chipRc{ contentX, fullCardRc.top + 13.0f, contentX + chipWidthDip_, fullCardRc.top + 33.0f };
        const float chipRad = isSquare ? 3.0f : 10.0f;
        const D2D1_ROUNDED_RECT chipRR{ chipRc, chipRad, chipRad };

        if (isGlass) {
            solidBrush_->SetColor(ColorFromRgb(activeBorderRgb, (isLight ? 0.16f : 0.22f) * contentAlpha));
            rt_->FillRoundedRectangle(&chipRR, solidBrush_);
            if (contentAlpha > 0.5f) DrawLiquidGlassChrome(rt_, solidBrush_, chipRc, chipRad, isLight, false, 0.45f, 0.38f);
        } else {
            solidBrush_->SetColor(ColorFromRgb(activeBorderRgb, (isLight ? 0.14f : 0.24f) * contentAlpha));
            rt_->FillRoundedRectangle(&chipRR, solidBrush_);
        }

        if (layoutApp_) {
            uint32_t chipTextRgb = isLight ? DarkenRgb(activeBorderRgb, 0.68f) : (isGlass ? 0xFFFFFF : activeBorderLightRgb);
            solidBrush_->SetColor(ColorFromRgb(chipTextRgb, contentAlpha));
            rt_->DrawTextLayout(D2D1_POINT_2F{ chipRc.left, chipRc.top }, layoutApp_, solidBrush_, D2D1_DRAW_TEXT_OPTIONS_CLIP);
        }

        wchar_t statusBuf[48]{};
        double secLeft = std::max(0.0, remainingMs / 1000.0);
        if (hoverBonusGiven) {
            std::swprintf(statusBuf, _countof(statusBuf), L"+5\x0441 \x2022 %.1f\x0441", secLeft);
            solidBrush_->SetColor(ColorFromRgb(isLight ? 0x0284C7 : 0x7DD3FC, contentAlpha));
        } else {
            std::swprintf(statusBuf, _countof(statusBuf), L"%.1f\x0441", secLeft);
            solidBrush_->SetColor(ColorFromRgb(isLight ? 0x334155 : 0xE2E8F0, (isLight ? 0.85f : 0.72f) * contentAlpha));
        }
        if (fmtStatus_) {
            D2D1_RECT_F stRc{ chipRc.right + 10.0f, chipRc.top, contentRight, chipRc.bottom };
            rt_->DrawText(statusBuf, static_cast<UINT32>(wcslen(statusBuf)), fmtStatus_, &stRc, solidBrush_, D2D1_DRAW_TEXT_OPTIONS_CLIP);
        }

        const D2D1_RECT_F closeRc = CloseBtnRectDip();
        const float cx = (closeRc.left + closeRc.right) * 0.5f, cy = (closeRc.top + closeRc.bottom) * 0.5f;
        if (isGlass) {
            if (isHovered || isCloseBtnHovered) {
                solidBrush_->SetColor(ColorFromRgb(isLight ? 0x0F172A : 0xFFFFFF, (isCloseBtnHovered ? 0.16f : 0.08f) * contentAlpha));
                D2D1_ROUNDED_RECT crr{ closeRc, isSquare ? 3.0f : 12.0f, isSquare ? 3.0f : 12.0f };
                rt_->FillRoundedRectangle(&crr, solidBrush_);
            }
            if (contentAlpha > 0.5f) DrawLiquidGlassChrome(rt_, solidBrush_, closeRc, isSquare ? 3.0f : 12.0f, isLight, false, 0.35f, 0.25f);
            solidBrush_->SetColor(ColorFromRgb(isLight ? 0x0F172A : 0xFFFFFF, ((isHovered || isCloseBtnHovered) ? 0.96f : 0.75f) * contentAlpha));
        } else {
            if (isHovered || isCloseBtnHovered) {
                solidBrush_->SetColor(ColorFromRgb(isLight ? 0x0F172A : 0xFFFFFF, (isCloseBtnHovered ? (isLight ? 0.14f : 0.22f) : (isLight ? 0.07f : 0.11f)) * contentAlpha));
                if (isSquare) {
                    D2D1_ROUNDED_RECT crr{ closeRc, 3.0f, 3.0f };
                    rt_->FillRoundedRectangle(&crr, solidBrush_);
                } else {
                    D2D1_ELLIPSE ce{ D2D1_POINT_2F{ cx, cy }, 12.0f, 12.0f };
                    rt_->FillEllipse(&ce, solidBrush_);
                }
                solidBrush_->SetColor(ColorFromRgb(isLight ? 0x0F172A : 0xFFFFFF, 0.94f * contentAlpha));
            } else {
                solidBrush_->SetColor(ColorFromRgb(isLight ? 0x334155 : 0xFFFFFF, (isLight ? 0.62f : 0.48f) * contentAlpha));
            }
        }
        const float crossD = 4.0f;
        rt_->DrawLine(D2D1_POINT_2F{ cx - crossD, cy - crossD }, D2D1_POINT_2F{ cx + crossD, cy + crossD }, solidBrush_, 1.8f, roundCapStyle_);
        rt_->DrawLine(D2D1_POINT_2F{ cx + crossD, cy - crossD }, D2D1_POINT_2F{ cx - crossD, cy + crossD }, solidBrush_, 1.8f, roundCapStyle_);

        const float titleY = chipRc.bottom + 5.0f;
        if (layoutTitle_) {
            solidBrush_->SetColor(ColorFromRgb(isLight ? 0x0F172A : 0xFFFFFF, 0.98f * contentAlpha));
            rt_->DrawTextLayout(D2D1_POINT_2F{ contentX, titleY }, layoutTitle_, solidBrush_, static_cast<D2D1_DRAW_TEXT_OPTIONS>(D2D1_DRAW_TEXT_OPTIONS_CLIP | 0x4));
        }
        if (layoutBody_) {
            solidBrush_->SetColor(ColorFromRgb(isLight ? 0x1E293B : 0xE2E8F0, 0.92f * contentAlpha));
            rt_->DrawTextLayout(D2D1_POINT_2F{ contentX, titleY + 21.0f }, layoutBody_, solidBrush_, static_cast<D2D1_DRAW_TEXT_OPTIONS>(D2D1_DRAW_TEXT_OPTIONS_CLIP | 0x4));
        }

        if (isDropPhase) rt_->PopAxisAlignedClip();
    }

    if (rt_->EndDraw() == D2DERR_RECREATE_TARGET && rt_) { rt_->Release(); rt_ = nullptr; }

    int winX = static_cast<int>(std::round(animCurrentX)) - static_cast<int>(std::round(padDip * scale));
    int winY = static_cast<int>(std::round(animCurrentY)) - static_cast<int>(std::round(padDip * scale));
    POINT ptDst{ winX, winY }; SIZE szWin{ winPxW, winPxH }; POINT ptSrc{ 0, 0 };
    BLENDFUNCTION bf{ AC_SRC_OVER, 0, static_cast<BYTE>(std::clamp(opacity, 0.0f, 1.0f) * 255.0f), AC_SRC_ALPHA };
    UpdateLayeredWindow(hwnd, nullptr, &ptDst, &szWin, memDC_, &ptSrc, 0, &bf, ULW_ALPHA);
}

void NotificationCard::PresentOnly(float opacity) {
    if (!hwnd) return;
    int winX = static_cast<int>(std::round(animCurrentX)) - static_cast<int>(std::round(padDip * scale));
    int winY = static_cast<int>(std::round(animCurrentY)) - static_cast<int>(std::round(padDip * scale));
    POINT ptDst{ winX, winY };
    BLENDFUNCTION bf{ AC_SRC_OVER, 0, static_cast<BYTE>(std::clamp(opacity, 0.0f, 1.0f) * 255.0f), AC_SRC_ALPHA };
    UpdateLayeredWindow(hwnd, nullptr, &ptDst, nullptr, nullptr, nullptr, 0, &bf, ULW_ALPHA);
}

// =============================================================================
// Переход в приложение при клике на уведомление
// =============================================================================
struct INotifAppActivationManager : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE ActivateApplication(
        LPCWSTR appUserModelId,
        LPCWSTR arguments,
        DWORD options,
        DWORD* processId
    ) = 0;
};

static const GUID kClsidAppActivationManager = {
    0x45ba127d, 0x10a8, 0x46ea, { 0x8a, 0xb7, 0x56, 0xea, 0x90, 0x78, 0x94, 0x3c }
};
static const GUID kIidAppActivationManager = {
    0x2e941141, 0x7f97, 0x4756, { 0xba, 0x1d, 0x9d, 0xec, 0xde, 0x89, 0x4a, 0x3d }
};

static std::wstring GetProcessExePath(DWORD pid) {
    if (!pid) return L"";
    HANDLE hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!hProc) return L"";
    wchar_t pathBuf[MAX_PATH]{};
    DWORD sz = MAX_PATH;
    std::wstring res;
    if (QueryFullProcessImageNameW(hProc, 0, pathBuf, &sz) && sz > 0) {
        res.assign(pathBuf, sz);
    }
    CloseHandle(hProc);
    return res;
}

static std::wstring ExeBaseLowerFromPath(const std::wstring& full) {
    if (full.empty()) return L"";
    size_t slash = full.find_last_of(L"\\/");
    std::wstring name = (slash != std::wstring::npos) ? full.substr(slash + 1) : full;
    if (name.size() > 4 && ToLower(name.substr(name.size() - 4)) == L".exe") {
        name.resize(name.size() - 4);
    }
    return ToLower(name);
}

static std::wstring GetProcessExeBaseLower(DWORD pid) {
    return ExeBaseLowerFromPath(GetProcessExePath(pid));
}

static bool IsGenericAppToken(const std::wstring& tok) {
    static const wchar_t* kSkip[] = {
        L"com", L"org", L"net", L"app", L"apps", L"exe", L"win", L"windows",
        L"microsoft", L"squirrel", L"desktop", L"client", L"package",
        L"system", L"product", L"notification", L"notifications"
    };
    for (const wchar_t* s : kSkip) {
        if (tok == s) return true;
    }
    return false;
}

static void AddUniqueCandidate(std::vector<std::wstring>& out, const std::wstring& raw) {
    std::wstring low = ToLower(raw);
    if (low.empty()) return;
    if (std::find(out.begin(), out.end(), low) == out.end()) out.push_back(std::move(low));
}

static std::vector<std::wstring> BuildAppMatchCandidates(const NotificationItem& item, std::wstring& outPrimaryBase) {
    std::vector<std::wstring> cands;
    outPrimaryBase.clear();

    std::wstring pidLow = ToLower(item.primaryId);
    if (!pidLow.empty()) {
        size_t bang = pidLow.find(L'!');
        std::wstring base = (bang != std::wstring::npos) ? pidLow.substr(0, bang) : pidLow;
        size_t slash = base.find_last_of(L"\\/");
        if (slash != std::wstring::npos) base = base.substr(slash + 1);
        if (base.size() > 4 && base.substr(base.size() - 4) == L".exe") base.resize(base.size() - 4);
        if (base.size() >= 3 && !IsGenericAppToken(base)) {
            outPrimaryBase = base;
            AddUniqueCandidate(cands, base);
        }

        for (const auto& ka : kKnownAumids) {
            if (pidLow.find(ka.first) != std::wstring::npos) {
                AddUniqueCandidate(cands, ka.second);
            }
        }
    }

    std::wstring combined = pidLow + L" " + ToLower(item.appLabel) + L" " + ToLower(item.theme.displayName);
    for (const auto& kv : kAppThemes) {
        if (wcscmp(kv.first, L"system") == 0) continue;
        if (combined.find(kv.first) != std::wstring::npos) {
            if (wcscmp(kv.first, L"vscode") == 0) AddUniqueCandidate(cands, L"code");
            else AddUniqueCandidate(cands, kv.first);
        }
    }

    if (!pidLow.empty()) {
        size_t bang = pidLow.find(L'!');
        std::wstring beforeBang = (bang != std::wstring::npos) ? pidLow.substr(0, bang) : pidLow;
        std::wstring tok;
        for (size_t i = 0; i <= beforeBang.size(); ++i) {
            wchar_t ch = (i < beforeBang.size()) ? beforeBang[i] : L'.';
            if (std::iswalnum(ch)) {
                tok.push_back(ch);
            } else {
                if (tok.size() >= 4 && !IsGenericAppToken(tok)) AddUniqueCandidate(cands, tok);
                tok.clear();
            }
        }
    }

    return cands;
}

struct ChildPidLookup {
    DWORD parentPid = 0;
    std::wstring foundExeBase;
};

static BOOL CALLBACK FindHostedChildExeProc(HWND child, LPARAM lParam) {
    auto* ctx = reinterpret_cast<ChildPidLookup*>(lParam);
    DWORD childPid = 0;
    GetWindowThreadProcessId(child, &childPid);
    if (childPid && childPid != ctx->parentPid) {
        std::wstring base = GetProcessExeBaseLower(childPid);
        if (!base.empty() && base != L"applicationframehost") {
            ctx->foundExeBase = std::move(base);
            return FALSE;
        }
    }
    return TRUE;
}

struct WindowSearchCtx {
    DWORD selfPid = 0;
    std::wstring primaryBase;
    std::vector<std::wstring> cands;
    std::wstring appLabelLow;
    std::wstring themeNameLow;
    HWND bestHwnd = nullptr;
    int bestScore = 0;
    HWND bestHiddenHwnd = nullptr;
    int bestHiddenScore = 0;
    std::wstring bestHiddenExePath;
};

static BOOL CALLBACK FindAppWindowProc(HWND hwnd, LPARAM lParam) {
    auto* ctx = reinterpret_cast<WindowSearchCtx*>(lParam);
    const bool visible = (IsWindowVisible(hwnd) != FALSE);

    LONG_PTR exStyle = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    if ((exStyle & WS_EX_TOOLWINDOW) && !(exStyle & WS_EX_APPWINDOW)) return TRUE;
    if (GetWindow(hwnd, GW_OWNER) && !(exStyle & WS_EX_APPWINDOW)) return TRUE;

    int titleLen = GetWindowTextLengthW(hwnd);
    if (titleLen <= 0) return TRUE;

    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (!pid || pid == ctx->selfPid) return TRUE;

    std::wstring exePath = GetProcessExePath(pid);
    std::wstring exeBase = ExeBaseLowerFromPath(exePath);
    if (exeBase == L"applicationframehost") {
        ChildPidLookup lookup{ pid, L"" };
        EnumChildWindows(hwnd, FindHostedChildExeProc, reinterpret_cast<LPARAM>(&lookup));
        if (!lookup.foundExeBase.empty()) exeBase = std::move(lookup.foundExeBase);
    }

    int score = 0;
    for (const auto& c : ctx->cands) {
        if (exeBase == c) {
            score = std::max(score, (c == ctx->primaryBase) ? 95 : 100);
        } else if (c.size() >= 4 && exeBase.find(c) != std::wstring::npos) {
            score = std::max(score, 70);
        }
    }

    if (visible && score < 40) {
        std::wstring title(static_cast<size_t>(titleLen) + 1, L'\0');
        int copied = GetWindowTextW(hwnd, &title[0], titleLen + 1);
        title.resize(copied > 0 ? static_cast<size_t>(copied) : 0);
        std::wstring titleLow = ToLower(title);
        if (ctx->appLabelLow.size() >= 3 && ctx->appLabelLow != L"windows" &&
            ctx->appLabelLow != L"windows 10/11" && titleLow.find(ctx->appLabelLow) != std::wstring::npos) {
            score = std::max(score, 40);
        } else if (ctx->themeNameLow.size() >= 3 && ctx->themeNameLow != L"windows" &&
                   titleLow.find(ctx->themeNameLow) != std::wstring::npos) {
            score = std::max(score, 40);
        }
    }

    if (visible) {
        if (score > 0 && !IsIconic(hwnd)) score += 5;
        if (score > ctx->bestScore) {
            ctx->bestScore = score;
            ctx->bestHwnd = hwnd;
        }
    } else if (score >= 70) {
        if (score > ctx->bestHiddenScore) {
            ctx->bestHiddenScore = score;
            ctx->bestHiddenHwnd = hwnd;
            ctx->bestHiddenExePath = std::move(exePath);
        }
    }
    return TRUE;
}

static void ForceForegroundWindow(HWND target) {
    if (!target || !IsWindow(target)) return;
    if (!IsWindowVisible(target)) ShowWindow(target, SW_SHOW);
    if (IsIconic(target)) ShowWindow(target, SW_RESTORE);

    HWND fg = GetForegroundWindow();
    DWORD fgThread = fg ? GetWindowThreadProcessId(fg, nullptr) : 0;
    DWORD curThread = GetCurrentThreadId();
    DWORD targetThread = GetWindowThreadProcessId(target, nullptr);

    if (fgThread && fgThread != curThread) AttachThreadInput(curThread, fgThread, TRUE);
    if (targetThread && targetThread != curThread && targetThread != fgThread) AttachThreadInput(curThread, targetThread, TRUE);

    AllowSetForegroundWindow(ASFW_ANY);
    BringWindowToTop(target);
    SetForegroundWindow(target);

    if (targetThread && targetThread != curThread && targetThread != fgThread) AttachThreadInput(curThread, targetThread, FALSE);
    if (fgThread && fgThread != curThread) AttachThreadInput(curThread, fgThread, FALSE);
}

static bool ActivateAppByPrimaryId(const std::wstring& primaryId) {
    if (primaryId.empty()) return false;

    if (GetFileAttributesW(primaryId.c_str()) != INVALID_FILE_ATTRIBUTES) {
        HINSTANCE r = ShellExecuteW(nullptr, L"open", primaryId.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        return reinterpret_cast<intptr_t>(r) > 32;
    }

    INotifAppActivationManager* aam = nullptr;
    HRESULT hr = CoCreateInstance(
        kClsidAppActivationManager,
        nullptr,
        CLSCTX_LOCAL_SERVER,
        kIidAppActivationManager,
        reinterpret_cast<void**>(&aam)
    );
    if (SUCCEEDED(hr) && aam) {
        DWORD pid = 0;
        hr = aam->ActivateApplication(primaryId.c_str(), nullptr, 0, &pid);
        aam->Release();
        if (SUCCEEDED(hr)) return true;
    }

    std::wstring appsFolderTarget = L"shell:AppsFolder\\" + primaryId;
    HINSTANCE r = ShellExecuteW(nullptr, L"open", appsFolderTarget.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    return reinterpret_cast<intptr_t>(r) > 32;
}

static void ActivateNotificationApp(const NotificationItem& item) {
    if (item.primaryId.empty() &&
        (item.title == L"NotificationsYou3 v1.2.1" || item.appLabel == L"Windows 10/11")) {
        return;
    }

    WindowSearchCtx ctx{};
    ctx.selfPid = GetCurrentProcessId();
    ctx.cands = BuildAppMatchCandidates(item, ctx.primaryBase);
    ctx.appLabelLow = ToLower(item.appLabel);
    ctx.themeNameLow = ToLower(item.theme.displayName);

    EnumWindows(FindAppWindowProc, reinterpret_cast<LPARAM>(&ctx));
    if (ctx.bestHwnd) {
        ForceForegroundWindow(ctx.bestHwnd);
        return;
    }

    if (!item.primaryId.empty() && ActivateAppByPrimaryId(item.primaryId)) {
        return;
    }

    if (!ctx.bestHiddenExePath.empty()) {
        HINSTANCE r = ShellExecuteW(nullptr, L"open", ctx.bestHiddenExePath.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        if (reinterpret_cast<intptr_t>(r) > 32) return;
    }

    if (ctx.bestHiddenHwnd) {
        ForceForegroundWindow(ctx.bestHiddenHwnd);
    }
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
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_MOUSEMOVE: {
        if (card->isShattering_) return 0;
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
        card->isHovered = false; card->isCloseBtnHovered = false;
        return 0;
    case WM_LBUTTONUP: {
        if (!card->isClosing && !card->isShattering_) {
            float mx = static_cast<float>(static_cast<short>(LOWORD(lParam))) / card->scale;
            float my = static_cast<float>(static_cast<short>(HIWORD(lParam))) / card->scale;
            D2D1_RECT_F cr = card->CloseBtnRectDip();
            bool onClose = (mx >= cr.left && mx <= cr.right && my >= cr.top && my <= cr.bottom);
            if (!onClose) {
                ActivateNotificationApp(card->item);
            }
        }
        card->StartDismiss();
        return 0;
    }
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
    return std::clamp(static_cast<LONG>(std::round(1000.0 / static_cast<double>(hz))), 6L, 16L);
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
    if (!hFrameTimer) hFrameTimer = CreateWaitableTimerW(nullptr, FALSE, nullptr);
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
        L"NotificationsYou3 v1.2.1",
        L"\x0412\x0441\x0435 \x0444\x0443\x043D\x043A\x0446\x0438\x0438 v1.2.1 \x0433\x043E\x0442\x043E\x0432\x044B! \x0410\x0432\x0442\x043E\x0440: Lorkken.",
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
