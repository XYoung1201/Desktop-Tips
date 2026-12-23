// DesktopTip.cpp : 定义应用程序的入口点。
//

#include "framework.h"
#include "DesktopTip.h"
#include <iostream>
#include <vector>
#include <string>
#include <sstream>
#include <fstream>
#include <windows.h>
#include <shellapi.h>
#include <ctime>
#include <functional>
#include <commdlg.h>
#include <windowsx.h>
#include <regex>
#include <unordered_map>
#include <random>
#include <cwctype>
#include <algorithm>
#include <cmath>
#include <cstdint>

#include <shlobj.h>
#include <filesystem>
#include <objidl.h>
#define GDIPVER 0x0110   // 启用 GDI+ 1.1（Blur 等效果所需，须在 gdiplus.h 之前）
#include <gdiplus.h>
#include <gdipluseffects.h>
#include <initializer_list>
#include <commctrl.h>
#include <dwmapi.h>
#include <atomic>
#include <mutex>
#include <thread>
#include <memory>
#include <winsock2.h>
#include <winhttp.h>
#include <bcrypt.h>
#include <wincrypt.h>
#include "SyncEngine.h"
#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "crypt32.lib")
#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "dwmapi.lib")
// 启用 v6 通用控件（让滑动条获得现代主题外观）
#pragma comment(linker,"\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

using namespace std;
namespace fs = std::filesystem;
using namespace std::chrono;

#define WM_TASKBAR (WM_USER + 1)
#define ID_TRAY_EXIT 2
#define ID_TRAY_REFRESH 1
#define ID_TRAY_EDIT 3
#define ID_FONTSIZE_INCREASE 4
#define ID_FONTSIZE_DECREASE 5
#define ID_SPACING_INCREASE 6
#define ID_SPACING_DECREASE 7
#define ID_TEXT_COLOR 8
#define ID_TODO_CHANGE 9
#define ID_BG_COLOR 10
#define ID_OPACITY_INCREASE 11
#define ID_OPACITY_DECREASE 12
#define ID_SETTINGS 13
#define ID_MODE_DESKTOP 14
#define ID_MODE_TOPMOST 15
#define ID_MODE_SMART 16
#define ID_SURFACE_LEAD_FIRST 40   // 40..44：提前 30 秒 / 1 / 5 / 10 分钟浮现 / 关闭
#define ID_SURFACE_EVERY_FIRST 45  // 45..48：每 30/45/60 分钟轻浮现一次 / 关闭
#define ID_SURFACE_LEAD_CUSTOM 49  // 临近截止时浮现：自定义时长…
#define ID_SURFACE_EVERY_CUSTOM 50 // 定时轻浮现：自定义时长…
#define ID_FONT_SELECT 22
#define ID_HOVER_HIDE 25
// 悬停隐藏延时预设（201..206）
#define ID_HOVER_DELAY_FIRST 201
// 勾选完成后的处理（231..233）：保留并划掉 / 播放完成特效后隐藏（_HIDE）/ 播放完成特效后删除
#define ID_COMPLETE_ACTION_FIRST 231
#define ID_REMINDER_CANCEL 21
#define ID_NEW_COUNTDOWN 30
#define ID_SHOW_HIDDEN 31
#define ID_SINK_DONE 32
// 提醒事项同步（301..305）
#define ID_SYNC_NOW 301
#define ID_SYNC_GOOGLE 302
#define ID_SYNC_LOGIN 303
#define ID_SYNC_LOGOUT 304
#define ID_SYNC_SETTINGS 305
#define ID_BOARD_TOGGLE 306
#define ID_BOARD_OPEN 307
#define ID_SYNC_ONEWAY 308
#define ID_TASK_DELETE 120        // 删除任务（会同步删除提醒事项 / Google Tasks 中的对应条目）

#define ID_TASK_CD_FIRST 101      // 101..108 = 快速倒计时（换算成截止时间）
#define ID_TASK_DUE_PAUSE 109     // 暂停 / 继续该项的周期提醒（_PAUSE；截止时间照常）
#define ID_TASK_DUE_SET 110       // 设置截止时间 / 剩余时长…
#define ID_TASK_STOPWATCH 111
#define ID_TASK_PAUSE 112
#define ID_TASK_RESTART 113
#define ID_TASK_REMOVE 114        // 移除正计时
#define ID_TASK_DUE_CLEAR 115     // 清除截止时间
#define ID_ITEM_HIDE 116          // 隐藏 / 取消隐藏（任务、倒计时、分组）
#define ID_GROUP_FOLD 117         // 折叠 / 展开分组
#define ID_CD_DELETE 118          // 删除独立倒计时
#define ID_ITEM_SHOW 119          // 折叠 / 隐藏分组时仍显示该任务（_SHOW）
#define ID_TASK_DUE_DISPLAY 121   // 该项显示「剩余时间」/「截止日期」（_DATE）
#define ID_TASK_EVERY_FIRST 122   // 122..127 = 周期提醒间隔（_EVERY=）
#define ID_TASK_EVERY_OFF 128     // 关闭周期提醒
#define ID_TASK_START_SET 129     // 设置 / 修改开始时间（^）…
#define ID_TASK_START_CLEAR 130   // 清除开始时间（连同周期提醒）
#define ID_ITEM_LAST 130

#define TIMER_REFRESH 1
#define TIMER_REMINDER_CHECK 2
#define TIMER_ANIM 3
#define TIMER_HOVER_HIDE 4
#define TIMER_SYNC 5              // 定时同步提醒事项
#define TIMER_SYNC_SOON 6         // 改动后稍等片刻再同步（合并多次改动）
#define TIMER_BOARD 7             // 定时与网页看板同步
#define TIMER_BOARD_SOON 8        // 改动后稍等片刻再同步到网页看板

#define WM_REMINDER_STOP (WM_APP + 1)
#define WM_SYNC_DONE (WM_APP + 2)
#define WM_GOOGLE_LOGIN_DONE (WM_APP + 3)
#define WM_BOARD_DONE (WM_APP + 4)

#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif

int lineHeight = 30; // 假设每行高度固定
int fontHeight = 10; // 行间距（额外的空白高度）

std::string TODO_PATH = "";
HWND hWnd;

static HFONT g_hFont = NULL;  // Global font handle
static COLORREF g_textColor = RGB(244,245,248);
static int g_bgAlpha = 128;                 // 卡片背景不透明度 0-255
static COLORREF g_bgColor = RGB(20, 25, 35); // 卡片背景色
static std::wstring g_fontFamily = L"Microsoft YaHei UI";

// 显示模式：
//   0 = 附着桌面（默认）—— 贴在壁纸层(WorkerW)上，Win+D /“显示桌面”不会使其最小化，永远附着。
//   1 = 始终置顶 —— 浮在所有窗口最上层，Win+D 也不影响，始终保持在最上层。
static int g_displayMode = 2;   // 0 = 附着桌面，1 = 始终置顶，2 = 智能浮现（新安装默认）

// 手动拖动状态：子窗口(WS_CHILD)模式下无法用 HTCAPTION 拖动，需自行处理
static bool  g_dragging   = false;
static POINT g_dragOffset = { 0, 0 };
static POINT g_lastContextMenuPt = { 0, 0 };
static bool g_hasLastContextMenuPt = false;

struct TodoHitRect {
    RECT rc;
    int sourceIndex;
    std::wstring key;       // 条目键：任务为去掉前缀与尾部标记的正文；倒计时/分组带内部前缀
    bool completed;
    int kind = 0;           // 计时胶囊：0 = 正计时，1 = 截止时间
};

static std::vector<TodoHitRect> g_todoHitRects;   // 复选框
static std::vector<TodoHitRect> g_rowHitRects;    // 整行（右键为该任务设置计时）
static std::vector<TodoHitRect> g_pillHitRects;   // 计时胶囊（正计时：暂停/继续；截止时间：切换显示方式）
static std::vector<TodoHitRect> g_groupHitRects;  // 分组标题（单击折叠/展开）

struct BannerButton { RECT rc; int action; };
enum { BANNER_DONE = 1, BANNER_SNOOZE = 2, BANNER_DISMISS = 3, BANNER_RESTART = 4, BANNER_EDIT_DUE = 5, BANNER_STOP_EVERY = 6 };
static std::vector<BannerButton> g_bannerButtons;

static bool g_countdownRepeatEnabled = false;   // 新建独立倒计时时「重复」的默认值（配置键 CountdownRepeat）
static bool g_otherFolded = false;              // 「其他」分组是否折叠，配置键 OtherFolded
static const wchar_t KEY_OTHER_GROUP[] = { 0x01, L'O', 0 }; // 「其他」标题的键（不对应文件中的行）
static bool g_timerFolded = false;              // 「计时」分组是否折叠，配置键 TimerFolded
static const wchar_t KEY_TIMER_GROUP[] = { 0x01, L'T', 0 }; // 「计时」标题的键
static bool g_showHidden = false;               // 临时显示带 _HIDE 的条目（淡显），配置键 ShowHidden
static int  g_dueInputMode = 1;                 // 倒计时对话框默认页：0 = 截止时间，1 = 剩余时长，配置键 DueInputMode
static bool g_sinkCompleted = false;            // 勾选完成后是否把已完成项沉到段末，配置键 SinkCompleted（默认不移动）
// 提醒事项同步（Google Tasks；苹果提醒事项只在 macOS 版）
static bool g_syncGoogle = false;               // 配置键 SyncGoogle
static std::wstring g_syncList = L"DesktopTip"; // 配置键 SyncList：不在分组里的待办对应的列表（每个 ## 分组对应同名列表）
static int g_syncEvery = 5;                     // 配置键 SyncEvery：自动同步间隔（分钟）
static std::string g_googleClientId;            // 配置键 GoogleClientId
static std::string g_googleClientSecret;        // 配置键 GoogleClientSecret
static std::mutex g_syncFileMutex;              // 同步线程写 TODO 文件时与界面线程互斥
// 网页看板（服务器上的待办记录与分析页面，与 TODO 文件双向同步）
static bool g_boardSync = false;                // 配置键 BoardSync
static bool g_syncOneWay = true;                // 配置键 SyncOneWay：看板单向同步，以本机 TODO 为准
static std::string g_boardUrl = "https://hogn.top/todo";   // 配置键 BoardURL
static std::string g_boardToken;                // 配置键 BoardToken（写入令牌）
static bool SyncEnabled();
static void AppendSyncMenu(HMENU hMenu);
static bool g_hasDuePill = false;               // 当前卡片上是否有截止时间胶囊（需要每秒刷新）

static bool g_alertActive = false;
static bool g_restoringAlert = false;
static steady_clock::time_point g_alertStarted;
static std::wstring g_alertTitle;
static std::wstring g_alertDetail;
static std::wstring g_alertTaskKey;          // 触发提醒的条目键（任务或独立倒计时）
// 提醒横幅上限时 20 秒的选项（20 秒不操作时的默认做法见 ExpireAlertOffer）：
//   OFFER_CYCLE    周期提醒：「继续提醒 · 20s / 不再提醒」，默认继续（不再提醒 = 加 _PAUSE）；
//   OFFER_RESTART  倒计时到点：有开始时间的「继续提醒 · 20s / 不再提醒」，默认自动再计一轮（循环）；
//                  没有开始时间的「再计 X · 20s / +5 分钟 / 知道了」，默认不再计；
//   OFFER_POSTPONE 固定截止日期到点：「确认 / 更新截止日期…」，默认关掉横幅、显示逾期。
enum { OFFER_NONE = 0, OFFER_RESTART = 1, OFFER_POSTPONE = 2, OFFER_CYCLE = 4 };
static bool g_alertLoop = false;             // OFFER_RESTART：有开始时间的倒计时，20 秒不操作自动再计一轮
static int g_alertOffer = OFFER_NONE;
static long long g_alertRestartSpan = 0;     // 再计一轮 / 推迟的时长（秒）
static long long g_alertRestartDue = 0;      // 到点的那个截止时间（推迟时以它为起点）
static std::unordered_map<std::wstring, long long> g_lastPing;   // 各条目最近一次周期提醒的时刻（避免同一时刻重复提醒）
static const int ALERT_RESTART_SEC = 20;     // 「再计一轮」按钮只保留 20 秒，无人响应就不开始下一轮
static std::vector<std::wstring> g_systemFonts;

// ---- 每项任务的计时器（倒计时 / 正计时）----
// 保存在 C:\ProgramData\DesktopTip\timers，每行：kind\tduration\tstart\taccum\tfired\t任务文本
// kind: down = 倒计时, up = 正计时；start 为本次开始计时的 Unix 秒（0 = 暂停中）；accum 为此前累计秒数。
struct TaskTimer {
    bool countdown = true;
    long long duration = 0;
    long long start = 0;
    long long accum = 0;
    bool fired = false;
    std::wstring key;
};
static std::vector<TaskTimer> g_taskTimers;
static bool g_taskTimersLoaded = false;
static std::wstring g_menuTaskKey;           // 右键菜单所针对的条目
static int g_menuHint = -1;                  // 该条目所在行号（提示）

// ---- 动画 ----
// 完成动画：勾选后复选框弹出填充 → 对勾描绘 → 涟漪与光点 → 删除线划过，结束后才写回文件；
// 写回后已完成项沉底，各行从旧位置平滑滑到新位置（settle）。
static const double COMPLETE_ANIM_SEC = 0.70;
static const double SETTLE_ANIM_SEC = 0.32;
struct CompleteAnim {
    bool active = false;
    int sourceIndex = -1;
    std::wstring key;
    steady_clock::time_point start;
};
static CompleteAnim g_completeAnim;
static std::unordered_map<std::wstring, float> g_lastRowY;     // 上一帧各待办行的 y
static std::unordered_map<std::wstring, float> g_settleFrom;   // 滑动起点
static bool g_settling = false;
static steady_clock::time_point g_settleStart;
static std::wstring g_justCompletedKey;                        // 刚完成的项：滑动期间从强调色淡出
static bool g_animTimerOn = false;
static UINT g_animTimerInterval = 0;

// ---- 到点抖动 ----
static const double SHAKE_SEC = 0.75;
static const int SHAKE_REPEAT_SEC = 6;     // 未处理时每 6 秒再抖一次
static const int SHAKE_MAX_TIMES = 6;
static bool g_shaking = false;
static steady_clock::time_point g_shakeStart;
static POINT g_shakeBase = { 0, 0 };
static int g_shakeTimes = 0;
// 置顶时鼠标悬停隐藏：
//   在「始终置顶」模式下，鼠标移到卡片上时卡片淡出并变为鼠标穿透(WS_EX_TRANSPARENT)，
//   这样既能常驻最上层，又不会挡住下面窗口的关键信息/点击；鼠标移开后自动淡入恢复。
//   按住 Ctrl 时卡片保持显示且可正常操作（拖动、勾选待办、右键菜单）。
//   卡片穿透后收不到 WM_MOUSELEAVE，所以用一个轻量计时器轮询光标位置。
static bool g_hoverHideEnabled = true;   // 设置项（配置键 HoverHide），默认开启
static bool g_hoverHidden = false;       // 当前是否处于“悬停隐藏 + 穿透”状态
static int  g_hoverAlpha = 255;          // 卡片整体不透明度（用于淡入淡出）
static bool g_contextMenuOpen = false;   // 右键菜单弹出期间不隐藏
static const int HOVER_HIDE_POLL_MS = 30;
static const int HOVER_HIDE_FADE_STEP = 64;   // 每次 tick 的 alpha 变化量（约 120ms 完成淡入/淡出）
// 智能浮现（显示模式 2）：
//   平时附着桌面，不打扰；有事时才以“半透明 + 鼠标穿透”的轻浮层浮到最上面：
//     · 某项截止时间进入提前量（SurfaceLeadSec 秒，0 = 关闭）→ 浮现直到处理或到点（到点后走原有的醒目提醒）；
//     · 每隔 SurfaceEverySec 秒（有未完成事项时）轻浮现 8 秒，扫一眼即沉回桌面。
//   浮现时不抢焦点、不挡点击；鼠标移上去会更淡，按住 Ctrl 才变实、可勾选/拖动。
//   前台是全屏程序或演示模式时不浮现（到点提醒除外）。
// 悬停多久后才隐藏（配置键 HoverHideDelay，单位毫秒）；隐藏后鼠标离开卡片即恢复显示
static int g_hoverHideDelayMs = 1000;
static ULONGLONG g_hoverStartTick = 0;        // 本次悬停开始的时间（0 = 未在计时）
static const int kHoverDelayPresetsMs[] = { 0, 500, 1000, 2000, 3000, 5000 };
static int  g_surfaceLeadSec = 600;     // 配置键 SurfaceLeadSec（旧键 SurfaceLead 为分钟），0 = 关闭临近截止浮现
static int  g_surfaceEverySec = 2700;   // 配置键 SurfaceEverySec（旧键 SurfaceEvery 为分钟），0 = 关闭定时轻浮现
static bool g_peekActive = false;       // 当前是否浮在最上层（轻浮层）
static bool g_peekGlance = false;       // true = 定时轻浮现（会自动沉回）
static long long g_peekUntil = 0;
static long long g_lastGlance = 0;
static long long g_nextOpenDue = 0;     // 最近一个未完成且尚未到点的截止时间（0 = 无）
static bool g_hasOpenItems = false;
typedef std::pair<long long, std::wstring> OpenDue;   // 截止时间 + 条目
static std::vector<OpenDue> g_openDues;  // 会触发临近截止浮现的条目
static std::vector<OpenDue> g_sunkDues;  // 已被 Ctrl 双击沉底的条目：同一截止时间不再因临近而浮现，到点照常提醒
static const int PEEK_ALPHA = 178;      // 轻浮层的整体不透明度
static const int PEEK_HOVER_ALPHA = 46; // 鼠标停在轻浮层上时
static const int PEEK_GLANCE_SEC = 8;
static const int kSurfaceLeadOpts[] = { 30, 60, 300, 600, 0 };    // 秒；0 = 关闭
static const int kSurfaceEveryOpts[] = { 1800, 2700, 3600, 0 };   // 秒；0 = 关闭
// 暂停按条目进行：倒计时（独立倒计时 `!`、带 _CD 或重复间隔的任务）可暂停，
//   —— 以上是旧版说明。现在暂停只针对周期提醒（_EVERY）：行尾写一个不带时长的 `_PAUSE`，截止时间照常走、照常提醒；
//   下一次周期提醒的时刻仍按开始时间推算。旧版的 `_PAUSE=25m30s`（暂停中的倒计时）读入时换算成截止时间。
//   旧版的全局「暂停提醒」（配置键 PauseUntil）已移除。
// 勾选完成后的处理（配置键 CompleteAction）：0 = 保留并划掉，1 = 完成特效后隐藏（_OK _HIDE），2 = 完成特效后删除该行
static int g_completeAction = 0;
static const wchar_t* kCompleteActionLabels[] = { L"保留在列表中（划掉）", L"显示完成特效后隐藏（_HIDE）", L"显示完成特效后删除" };

#define MAX_LOADSTRING 100

// 全局变量:
HINSTANCE hInst;                                // 当前实例
WCHAR szTitle[MAX_LOADSTRING];                  // 标题栏文本
WCHAR szWindowClass[MAX_LOADSTRING];            // 主窗口类名

// 此代码模块中包含的函数的前向声明:
ATOM                MyRegisterClass(HINSTANCE hInstance);
BOOL                InitInstance(HINSTANCE, int);
LRESULT CALLBACK    WndProc(HWND, UINT, WPARAM, LPARAM);
INT_PTR CALLBACK    About(HWND, UINT, WPARAM, LPARAM);
void RenderTip(HWND);
void ShowSettingsPanel(HWND);
void confWrite();

void FindWorkerW();
void ApplyDisplayMode(HWND hwnd, int mode);
static void UpdatePeek(HWND hwnd);

HWND g_hWorkerW = NULL;
// 重新设置父窗口(SetParent)期间置 true：此时系统会先隐藏窗口再重挂父子关系，
// WM_WINDOWPOSCHANGING 里若仍剥掉 SWP_HIDEWINDOW 会打断重挂、导致 SetParent 静默失败。
static bool g_reparenting = false;

enum R_DAYS {DLW,DLM,DLY};

static std::wstring MbcToWide(const std::string& bytes, UINT cp, DWORD flags = 0)
{
    if (bytes.empty()) return L"";
    int wlen = MultiByteToWideChar(cp, flags, bytes.data(), (int)bytes.size(), nullptr, 0);
    if (wlen <= 0) return L"";
    std::wstring w(wlen, L'\0');
    MultiByteToWideChar(cp, flags, bytes.data(), (int)bytes.size(), w.data(), wlen);
    return w;
}

static std::string WideToUtf8(const std::wstring& text)
{
    if (text.empty()) return "";
    int len = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), (int)text.size(), nullptr, 0, nullptr, nullptr);
    if (len <= 0) return "";
    std::string out(len, '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.c_str(), (int)text.size(), out.data(), len, nullptr, nullptr);
    return out;
}

static bool LooksLikeUtf8(const std::string& bytes)
{
    if (bytes.empty()) return true; // 纯空/ASCII 都无所谓
    int wlen = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
        bytes.data(), (int)bytes.size(), nullptr, 0);
    return wlen > 0;
}

static std::wstring DecodeAutoToUtf16(const std::string& bytes)
{
    // UTF-8 BOM
    if (bytes.size() >= 3 &&
        (unsigned char)bytes[0] == 0xEF &&
        (unsigned char)bytes[1] == 0xBB &&
        (unsigned char)bytes[2] == 0xBF)
    {
        return MbcToWide(bytes.substr(3), CP_UTF8, MB_ERR_INVALID_CHARS);
    }

    // UTF-16 LE BOM
    if (bytes.size() >= 2 &&
        (unsigned char)bytes[0] == 0xFF &&
        (unsigned char)bytes[1] == 0xFE)
    {
        std::wstring w((bytes.size() - 2) / 2, L'\0');
        memcpy(w.data(), bytes.data() + 2, w.size() * sizeof(wchar_t));
        return w;
    }

    // UTF-16 BE BOM（简单处理：交换字节）
    if (bytes.size() >= 2 &&
        (unsigned char)bytes[0] == 0xFE &&
        (unsigned char)bytes[1] == 0xFF)
    {
        size_t n = (bytes.size() - 2) / 2;
        std::wstring w(n, L'\0');
        for (size_t i = 0; i < n; ++i) {
            unsigned char hi = (unsigned char)bytes[2 + 2 * i];
            unsigned char lo = (unsigned char)bytes[2 + 2 * i + 1];
            w[i] = (wchar_t)((lo << 8) | hi);
        }
        return w;
    }

    // 无 BOM：先试 UTF-8（严格校验），不行就回退到系统 ANSI（GBK/GB2312）
    if (LooksLikeUtf8(bytes))
        return MbcToWide(bytes, CP_UTF8, MB_ERR_INVALID_CHARS);

    return MbcToWide(bytes, CP_ACP, 0);
}


std::string GetTheRemainingDays(R_DAYS dayType) {
    // Get today as a year_month_day
    auto today_sys = floor<days>(system_clock::now());
    year_month_day today{ today_sys };

    // 1) Remaining in week (Sunday=0…Saturday=6 by convention here)
    weekday wd = weekday{ today_sys };            // Monday=1…Sunday=0
    int today_idx = wd.c_encoding();            // Sunday=0
    int week_end_idx = 0;                       // choose Sunday as end
    int days_left_week = (week_end_idx + 7 - today_idx) % 7;

    // 2) Remaining in month
    year_month ym = today.year() / today.month();
    // last day of month:
    year_month_day_last ym_last{ ym / last };
    int last_day = unsigned(ym_last.day());
    int days_left_month = last_day - unsigned(today.day());

    // 3) Remaining in year
    year_month_day end_of_year{ today.year(), month{12}, day{31} };
    auto yod = sys_days{ end_of_year } - today_sys;
    int days_left_year = yod.count();

    switch (dayType)
    {
    case(DLW):
        return to_string(days_left_week);
    case(DLM):
        return to_string(days_left_month);
    case(DLY):
        return to_string(days_left_year);
    }
    return "";
}

// Helper to process one line of text and replace placeholders
std::string ProcessPlaceholders(const std::string& text) {
    // Map of placeholder → generator function
    static const std::unordered_map<std::string, std::function<std::string()>> generators = {
        { "DATE", []() {
            char buf[32];
            std::time_t t = std::time(nullptr);
            std::strftime(buf, sizeof(buf), "%Y-%m-%d", std::localtime(&t));
            return std::string(buf);
        }},
        { "TIME", []() {
            char buf[32];
            std::time_t t = std::time(nullptr);
            std::strftime(buf, sizeof(buf), "%H:%M", std::localtime(&t));
            return std::string(buf);
		}},
		{ "WEEK", []() {
			char buf[32];
			std::time_t t = std::time(nullptr);
			std::strftime(buf, sizeof(buf), "%A", std::localtime(&t));
			return std::string(buf);
		}},
		{ "MONTH", []() {
			char buf[32];
			std::time_t t = std::time(nullptr);
			std::strftime(buf, sizeof(buf), "%B", std::localtime(&t));
			return std::string(buf);
		}},
		{ "YEAR", []() {
			char buf[32];
			std::time_t t = std::time(nullptr);
			std::strftime(buf, sizeof(buf), "%Y", std::localtime(&t));
			return std::string(buf);
		}},
		{ "DAYS_LEFT_WEEK", []() { return GetTheRemainingDays(DLW); }},
		{ "DAYS_LEFT_MONTH", []() { return GetTheRemainingDays(DLM); }},
		{ "DAYS_LEFT_YEAR", []() { return GetTheRemainingDays(DLY); }},
        // Add more placeholders here...
    };

    std::string result = text;
    std::smatch match;
    // e.g. matches {{PLACEHOLDER}}
    static const std::regex re(R"(\{\{([A-Z_]+)\}\})");
    // Iterate over all matches
    while (std::regex_search(result, match, re)) {
        std::string key = match[1].str();
        auto it = generators.find(key);
        std::string replacement = (it != generators.end()
            ? it->second()
            : match[0].str()  // leave unchanged if unknown
            );
        result.replace(match.position(0), match.length(0), replacement);
    }
    return result;
}

static std::wstring ProcessPlaceholdersW(const std::wstring& text)
{
    return DecodeAutoToUtf16(ProcessPlaceholders(WideToUtf8(text)));
}

static void TrimLineRight(std::wstring& text)
{
    while (!text.empty()) {
        wchar_t ch = text.back();
        if (ch != L' ' && ch != L'\t' && ch != L'\r') break;
        text.pop_back();
    }
}

static std::vector<std::wstring> SplitLinesW(const std::wstring& text)
{
    std::wstring normalized;
    normalized.reserve(text.size());
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] == L'\r') {
            normalized.push_back(L'\n');
            if (i + 1 < text.size() && text[i + 1] == L'\n') i++;
        } else {
            normalized.push_back(text[i]);
        }
    }

    std::vector<std::wstring> lines;
    size_t start = 0;
    while (start <= normalized.size()) {
        size_t pos = normalized.find(L'\n', start);
        if (pos == std::wstring::npos) pos = normalized.size();
        lines.push_back(normalized.substr(start, pos - start));
        start = pos + 1;
        if (pos == normalized.size()) break;
    }
    return lines;
}

static bool ReadTodoFileLinesW(std::vector<std::wstring>& lines)
{
    lines.clear();
    std::ifstream file(TODO_PATH, std::ios::binary);
    if (!file.is_open()) return false;

    std::string bytes((std::istreambuf_iterator<char>(file)),
        std::istreambuf_iterator<char>());
    lines = SplitLinesW(DecodeAutoToUtf16(bytes));
    return true;
}

static bool WriteTodoFileLinesW(const std::vector<std::wstring>& lines)
{
    {
        std::lock_guard<std::mutex> lk(g_syncFileMutex);
        std::ofstream file(TODO_PATH, std::ios::binary | std::ios::trunc);
        if (!file.is_open()) return false;

        for (size_t i = 0; i < lines.size(); ++i) {
            std::string bytes = WideToUtf8(lines[i]);
            file.write(bytes.data(), (std::streamsize)bytes.size());
            if (i + 1 < lines.size()) file.write("\n", 1);
        }
    }
    if (hWnd && SyncEnabled()) SetTimer(hWnd, TIMER_SYNC_SOON, 3000, nullptr);   // 稍后把改动同步到提醒事项
    if (hWnd && g_boardSync) SetTimer(hWnd, TIMER_BOARD_SOON, 2000, nullptr);    // 稍后同步到网页看板
    return true;
}

// ============================================================================
//  TODO 行模型
//  行首：# 大标题 / > 次要说明 / ## 分组（### 子分组，#### 再下一级…）/ ! 独立倒计时 /
//        - 或 * 或直接文字 = 待办；单独一行 ## 结束所有分组，单独一行 ### 结束二级及更深的分组。
//  行尾标记（顺序任意）：_OK 已完成、_HIDE 隐藏、_FOLD 折叠分组、_SHOW 分组折叠/隐藏时仍显示该条、
//                        @YYYY-MM-DD HH:MM:SS 截止时间、^YYYY-MM-DD HH:MM:SS 开始时间、
//                        _EVERY=30m 周期提醒（s/m/h/d；旧写法 /30m 仍可读）：必须有开始时间，从开始时间起每隔该间隔提醒一次，
//                          有截止时间的提醒到截止为止，没有截止时间的一直提醒，直到完成或关闭、
//                        _CD 按剩余时长设定的倒计时、_PAUSE 暂停周期提醒（不影响截止时间）、
//                        _DATE 计时胶囊显示日期（默认显示剩余时间）。
//  旧文件：没有开始时间的 _EVERY 读入时补上开始时间（有截止时间的按「截止 − k × 间隔」对齐，原来的提醒时刻不变）；
//          `_PAUSE=25m30s` 读入时换算成「现在 + 剩余时长」的截止时间。
// ============================================================================
static std::wstring TrimCopy(const std::wstring& text);

enum LineKind { LK_BLANK, LK_HEADING, LK_META, LK_GROUP, LK_GROUP_END, LK_TODO, LK_COUNTDOWN };
struct LineInfo {
    LineKind kind = LK_BLANK;
    std::wstring lead;      // 缩进 + 行首符号（原样保留）
    std::wstring text;      // 正文（去掉行首符号与行尾标记）
    bool ok = false, hide = false, fold = false, show = false;
    int level = 0;          // 分组层级：## = 1，### = 2 …
    bool hasDue = false;
    long long due = 0;      // 截止时间（Unix 秒，本地时间解释）
    bool hasStart = false;
    long long start = 0;    // ^开始时间（Unix 秒）：周期提醒从这里起算
    long long repeat = 0;   // _EVERY 周期提醒的间隔（秒）；0 = 没有
    bool cd = false;        // _CD：按「剩余时长」设定的倒计时；没有它的任务截止时间视为固定日期
    bool paused = false;    // _PAUSE：周期提醒已暂停（截止时间不受影响），或倒计时已暂停
    long long pauseLeft = 0; // _PAUSE=25m30s：手动暂停时记下的剩余时长，继续时从这里接着倒计时；0 = 不带时长
    bool legacy = false;    // 读入了旧写法，需要写回成新写法
    bool showDate = false;  // _DATE：胶囊显示截止日期而不是剩余时间
};

static const wchar_t KEY_CD_PREFIX[] = { 0x01, L'C', 0 };   // 独立倒计时的键前缀
static const wchar_t KEY_GROUP_PREFIX[] = { 0x01, L'G', 0 }; // 分组的键前缀

static bool IsCountdownKey(const std::wstring& k) { return k.size() >= 2 && k[0] == 0x01 && k[1] == L'C'; }
static bool IsGroupKey(const std::wstring& k) { return k.size() >= 2 && k[0] == 0x01 && k[1] == L'G'; }

static int DaysInMonth(int y, int m)
{
    static const int d[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    if (m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0)) return 29;
    return (m >= 1 && m <= 12) ? d[m - 1] : 30;
}

static long long LocalEpoch(int y, int mo, int d, int h, int mi, int s)
{
    std::tm tmv{};
    tmv.tm_year = y - 1900; tmv.tm_mon = mo - 1; tmv.tm_mday = d;
    tmv.tm_hour = h; tmv.tm_min = mi; tmv.tm_sec = s; tmv.tm_isdst = -1;
    return (long long)std::mktime(&tmv);
}

static std::tm LocalTm(long long epoch)
{
    std::time_t t = (std::time_t)epoch;
    std::tm tmv{};
    localtime_s(&tmv, &t);
    return tmv;
}

// 「YYYY-MM-DD」「YYYY-MM-DD HH:MM」「YYYY-MM-DD HH:MM:SS」；日期分隔符可用 - / .，日期与时间之间可用空格或 T。
// 只写日期时视为当天 23:59:59（截止时间）；dayStart = true 时视为当天 00:00:00（开始时间）。
static bool ParseDueText(const std::wstring& in, long long& out, bool dayStart = false)
{
    std::wstring s = TrimCopy(in);
    size_t i = 0;
    auto num = [&](size_t minD, size_t maxD, int& v) -> bool {
        size_t st = i; v = 0;
        while (i < s.size() && i - st < maxD && s[i] >= L'0' && s[i] <= L'9') { v = v * 10 + (s[i] - L'0'); i++; }
        return i - st >= minD;
    };
    auto dateSep = [&]() -> bool {
        if (i < s.size() && (s[i] == L'-' || s[i] == L'/' || s[i] == L'.')) { i++; return true; }
        return false;
    };
    auto timeSep = [&]() -> bool {
        if (i < s.size() && (s[i] == L':' || s[i] == 0xFF1A)) { i++; return true; }
        return false;
    };
    int y, mo, d, h = 23, mi = 59, sec = 59;
    if (dayStart) { h = 0; mi = 0; sec = 0; }
    if (!num(4, 4, y) || !dateSep() || !num(1, 2, mo) || !dateSep() || !num(1, 2, d)) return false;
    if (i < s.size()) {
        if (s[i] != L' ' && s[i] != L'T' && s[i] != L'\t') return false;
        while (i < s.size() && (s[i] == L' ' || s[i] == L'T' || s[i] == L'\t')) i++;
        if (!num(1, 2, h) || !timeSep() || !num(2, 2, mi)) return false;
        sec = 0;
        if (i < s.size()) {
            if (!timeSep() || !num(2, 2, sec)) return false;
        }
        if (i != s.size()) return false;
    }
    if (y < 1971 || y > 2999 || mo < 1 || mo > 12 || d < 1 || d > DaysInMonth(y, mo) || h > 23 || mi > 59 || sec > 59) return false;
    long long e = LocalEpoch(y, mo, d, h, mi, sec);
    if (e <= 0) return false;
    out = e;
    return true;
}

static std::wstring FormatDueText(long long due)
{
    std::tm t = LocalTm(due);
    wchar_t buf[40];
    swprintf(buf, 40, L"%04d-%02d-%02d %02d:%02d:%02d", t.tm_year + 1900, t.tm_mon + 1, t.tm_mday, t.tm_hour, t.tm_min, t.tm_sec);
    return buf;
}

static std::wstring FormatRepeatText(long long rep)
{
    wchar_t buf[32];
    if (rep % 86400 == 0) swprintf(buf, 32, L"%lldd", rep / 86400);
    else if (rep % 3600 == 0) swprintf(buf, 32, L"%lldh", rep / 3600);
    else if (rep % 60 == 0) swprintf(buf, 32, L"%lldm", rep / 60);
    else swprintf(buf, 32, L"%llds", rep);
    return buf;
}

static bool StripSuffixToken(std::wstring& s, const wchar_t* tok)
{
    TrimLineRight(s);
    size_t n = wcslen(tok);
    if (s.size() < n || s.compare(s.size() - n, n, tok) != 0) return false;
    s.erase(s.size() - n);
    TrimLineRight(s);
    return true;
}

// 行尾「@日期 [时间]」；@ 前须为空白或位于正文开头（避免把邮箱等误认成截止时间）
static bool StripDueSuffix(std::wstring& s, long long& due)
{
    TrimLineRight(s);
    size_t at = s.rfind(L'@');
    if (at == std::wstring::npos) return false;
    if (at > 0 && s[at - 1] != L' ' && s[at - 1] != L'\t') return false;
    long long d = 0;
    if (!ParseDueText(s.substr(at + 1), d)) return false;
    due = d;
    s.erase(at);
    TrimLineRight(s);
    return true;
}

// 行尾「^日期 [时间]」：开始时间（规则同截止时间）
static bool StripStartSuffix(std::wstring& s, long long& start)
{
    TrimLineRight(s);
    size_t at = s.rfind(L'^');
    if (at == std::wstring::npos) return false;
    if (at > 0 && s[at - 1] != L' ' && s[at - 1] != L'\t') return false;
    long long d = 0;
    if (!ParseDueText(s.substr(at + 1), d, true)) return false;
    start = d;
    s.erase(at);
    TrimLineRight(s);
    return true;
}

// 行尾「/30m」之类的重复间隔
static bool StripRepeatSuffix(std::wstring& s, long long& rep)
{
    TrimLineRight(s);
    size_t sp = s.find_last_of(L" \t");
    std::wstring tok = (sp == std::wstring::npos) ? s : s.substr(sp + 1);
    if (tok.size() < 3 || tok[0] != L'/') return false;
    wchar_t u = tok.back();
    long long mul = (u == L's') ? 1 : (u == L'm') ? 60 : (u == L'h') ? 3600 : (u == L'd') ? 86400 : 0;
    if (!mul) return false;
    long long n = 0;
    for (size_t k = 1; k + 1 < tok.size(); ++k) {
        if (tok[k] < L'0' || tok[k] > L'9') return false;
        n = n * 10 + (tok[k] - L'0');
        if (n > 1000000) return false;
    }
    if (n <= 0) return false;
    rep = n * mul;
    s.erase(sp == std::wstring::npos ? 0 : sp);
    TrimLineRight(s);
    return true;
}

// 时长写法「1d2h3m4s」（各段可省略）；纯数字按秒
static std::wstring FormatSpanText(long long s)
{
    if (s < 1) s = 1;
    std::wstring out;
    long long d = s / 86400, h = (s % 86400) / 3600, m = (s % 3600) / 60, x = s % 60;
    if (d) out += std::to_wstring(d) + L"d";
    if (h) out += std::to_wstring(h) + L"h";
    if (m) out += std::to_wstring(m) + L"m";
    if (x) out += std::to_wstring(x) + L"s";
    return out;
}

static bool ParseSpanText(const std::wstring& t, long long& out)
{
    if (t.empty()) return false;
    long long total = 0, n = 0;
    bool digits = false;
    for (wchar_t c : t) {
        if (c >= L'0' && c <= L'9') { n = n * 10 + (c - L'0'); digits = true; if (n > 100000000) return false; continue; }
        long long mul = (c == L'd') ? 86400 : (c == L'h') ? 3600 : (c == L'm') ? 60 : (c == L's') ? 1 : 0;
        if (!mul || !digits) return false;
        total += n * mul; n = 0; digits = false;
    }
    total += n;   // 结尾没有单位的数字按秒
    if (total <= 0) return false;
    out = total;
    return true;
}

static bool ParseSpanText(const std::wstring& t, long long& out);

// 行尾「_EVERY=1h」：周期提醒的间隔（旧写法「@截止时间 /1h」仍可读，写回时统一改成 _EVERY=）
static bool StripEverySuffix(std::wstring& s, long long& rep)
{
    TrimLineRight(s);
    size_t sp = s.find_last_of(L" \t");
    std::wstring tok = (sp == std::wstring::npos) ? s : s.substr(sp + 1);
    if (tok.compare(0, 7, L"_EVERY=") != 0) return false;
    long long v = 0;
    if (!ParseSpanText(tok.substr(7), v)) return false;
    rep = v;
    s.erase(sp == std::wstring::npos ? 0 : sp);
    TrimLineRight(s);
    return true;
}

// 行尾「_PAUSE=25m30s」
static bool StripPauseSuffix(std::wstring& s, long long& left)
{
    TrimLineRight(s);
    size_t sp = s.find_last_of(L" \t");
    std::wstring tok = (sp == std::wstring::npos) ? s : s.substr(sp + 1);
    if (tok.compare(0, 7, L"_PAUSE=") != 0) return false;
    long long v = 0;
    if (!ParseSpanText(tok.substr(7), v)) return false;
    left = v;
    s.erase(sp == std::wstring::npos ? 0 : sp);
    TrimLineRight(s);
    return true;
}

static void StripItemFlags(std::wstring& body, LineInfo& L, bool allowOk, bool allowDue, bool allowFold)
{
    bool changed = true;
    while (changed) {
        changed = false;
        if (allowOk && StripSuffixToken(body, L"_OK")) { L.ok = true; changed = true; continue; }
        if (StripSuffixToken(body, L"_HIDE")) { L.hide = true; changed = true; continue; }
        if (allowOk && StripSuffixToken(body, L"_SHOW")) { L.show = true; changed = true; continue; }
        if (allowFold && StripSuffixToken(body, L"_FOLD")) { L.fold = true; changed = true; continue; }
        if (!allowDue) continue;
        if (StripSuffixToken(body, L"_CD")) { L.cd = true; changed = true; continue; }
        if (StripSuffixToken(body, L"_DATE")) { L.showDate = true; changed = true; continue; }
        if (!L.paused && StripSuffixToken(body, L"_PAUSE")) { L.paused = true; changed = true; continue; }
        if (L.repeat == 0) {
            long long rep = 0;
            if (StripEverySuffix(body, rep)) { L.repeat = rep; changed = true; continue; }
        }
        if (!L.paused && StripPauseSuffix(body, L.pauseLeft)) { L.paused = true; changed = true; continue; }   // 带剩余时长的暂停
        if (!L.hasStart) {
            long long st = 0;
            if (StripStartSuffix(body, st)) { L.hasStart = true; L.start = st; changed = true; continue; }
        }
        if (L.paused && L.repeat == 0) {   // 旧写法：暂停中的重复间隔「/30m _PAUSE=…」
            long long rep = 0;
            if (StripRepeatSuffix(body, rep)) { L.repeat = rep; changed = true; continue; }
        }
        if (!L.hasDue) {
            std::wstring tmp = body;
            long long rep = 0, due = 0;
            bool hasRep = StripRepeatSuffix(tmp, rep);
            if (StripDueSuffix(tmp, due)) {
                L.hasDue = true; L.due = due; if (hasRep && L.repeat == 0) L.repeat = rep;
                body = tmp;
                changed = true;
                continue;
            }
        }
    }
}

static long long NowEpoch();

// 周期提醒最近一个已到的提醒时刻（≤ now；还没到开始时间返回 0）
static long long EveryLastPoint(const LineInfo& L, long long now)
{
    if (L.repeat <= 0 || !L.hasStart || now < L.start) return 0;
    return L.start + (now - L.start) / L.repeat * L.repeat;
}

// 周期提醒下一次的提醒时刻（> now；没有周期提醒返回 0）
static long long EveryNextPoint(const LineInfo& L, long long now)
{
    if (L.repeat <= 0 || !L.hasStart) return 0;
    if (now < L.start) return L.start;
    return L.start + ((now - L.start) / L.repeat + 1) * L.repeat;
}

// 可以暂停的倒计时：独立倒计时，或按剩余时长设定（_CD）的任务；周期提醒的 _PAUSE 另算
static bool IsCountdownLike(const LineInfo& L)
{
    return L.repeat <= 0 && L.hasDue && (L.kind == LK_COUNTDOWN || (L.kind == LK_TODO && L.cd));
}

// 旧写法换算成新写法（L.legacy = true 表示需要写回）：
//   没有截止时间的 `_PAUSE=25m30s`（旧版暂停中的倒计时）→ 补截止时间 = 现在 + 剩余时长，仍保持暂停；
//   没有可暂停对象的 `_PAUSE`（固定截止日期、没有截止时间也没有周期提醒）→ 去掉；
//   没有开始时间的 `_EVERY` → 补开始时间：有截止时间的取「截止 − k × 间隔」中不晚于现在的那个，原来的提醒节奏不变；
//   没有截止时间的取现在（CheckDeadlines 写回前会换成 deadlines 文件里记下的周期锚点）。
static void NormalizeLegacy(LineInfo& L, bool bang)
{
    long long now = NowEpoch();
    if (L.paused && L.repeat <= 0) {
        if (!L.hasDue && L.pauseLeft > 0) {
            L.hasDue = true; L.due = now + L.pauseLeft; if (!bang) L.cd = true;
            L.legacy = true;
        } else if (!L.hasDue || !(bang || L.cd)) {
            L.paused = false; L.pauseLeft = 0;
            L.legacy = true;
        }
    }
    if (L.repeat > 0 && !L.hasStart) {
        L.hasStart = true;
        if (L.hasDue && L.due > now) L.start = L.due - (L.due - now + L.repeat - 1) / L.repeat * L.repeat;
        else if (L.hasDue) L.start = L.due;
        else L.start = now;
        L.legacy = true;
    }
}

static LineInfo ParseLine(const std::wstring& raw)
{
    LineInfo L;
    std::wstring s = raw;
    TrimLineRight(s);
    size_t b = 0;
    while (b < s.size() && (s[b] == L' ' || s[b] == L'\t')) b++;
    std::wstring indent = s.substr(0, b);
    std::wstring t = s.substr(b);
    if (t.empty()) return L;

    if (t.size() >= 2 && t[0] == L'#' && t[1] == L'#') {
        size_t hashes = 0;
        while (hashes < t.size() && t[hashes] == L'#') hashes++;
        std::wstring body = TrimCopy(t.substr(hashes));
        L.level = (int)hashes - 1;
        L.lead = indent + std::wstring(hashes, L'#') + L" ";
        if (body.empty()) { L.kind = LK_GROUP_END; return L; }
        L.kind = LK_GROUP;
        StripItemFlags(body, L, false, false, true);
        L.text = TrimCopy(body);
        return L;
    }
    if (t[0] == L'#' || t[0] == L'>') {
        L.kind = (t[0] == L'#') ? LK_HEADING : LK_META;
        size_t n = (t.size() > 1 && t[1] == L' ') ? 2 : 1;
        L.lead = indent + t.substr(0, n);
        std::wstring body = t.substr(n);
        StripItemFlags(body, L, false, false, false);
        L.text = body;
        return L;
    }
    if (t[0] == L'!') {
        LineInfo C;
        std::wstring body = TrimCopy(t.substr(1));
        StripItemFlags(body, C, true, true, false);
        NormalizeLegacy(C, true);
        if (C.hasDue) {
            C.kind = LK_COUNTDOWN;
            C.lead = indent + L"! ";
            C.text = TrimCopy(body);
            return C;
        }
        // 没有截止时间的 ! 行仍按普通待办处理（兼容旧文件）
    }
    L.kind = LK_TODO;
    std::wstring body;
    if ((t[0] == L'-' || t[0] == L'*') && t.size() > 1 && t[1] == L' ') {
        L.lead = indent + t.substr(0, 2);
        body = t.substr(2);
    } else {
        L.lead = indent;
        body = t;
    }
    StripItemFlags(body, L, true, true, false);
    NormalizeLegacy(L, false);
    L.text = body;
    return L;
}

static std::wstring FormatLine(const LineInfo& L)
{
    std::wstring s = L.lead + L.text;
    switch (L.kind) {
    case LK_BLANK: return L"";
    case LK_GROUP_END: return std::wstring((size_t)(L.level > 0 ? L.level + 1 : 2), L'#');
    case LK_HEADING:
    case LK_META:
        if (L.hide) s += L" _HIDE";
        return s;
    case LK_GROUP:
        if (L.hide) s += L" _HIDE";
        if (L.fold) s += L" _FOLD";
        return s;
    default: break;
    }
    bool marker = false;
    bool every = L.repeat > 0 && L.hasStart;   // 周期提醒必须有开始时间
    if (L.hasStart) { s += L" ^" + FormatDueText(L.start); marker = true; }
    if (L.hasDue) { s += L" @" + FormatDueText(L.due); marker = true; }
    if (every) s += L" _EVERY=" + FormatRepeatText(L.repeat);
    if (L.hasDue && L.cd && L.kind == LK_TODO) s += L" _CD";
    if (L.paused && (every || IsCountdownLike(L)))
        s += L.pauseLeft > 0 ? L" _PAUSE=" + FormatSpanText(L.pauseLeft) : std::wstring(L" _PAUSE");
    if (L.showDate && (L.hasDue || every)) { s += L" _DATE"; marker = true; }
    if (L.hide) { s += L" _HIDE"; marker = true; }
    if (L.show) { s += L" _SHOW"; marker = true; }
    if (L.ok) s += marker ? L" _OK" : L"_OK";
    return s;
}

// 条目键：任务 = 正文；独立倒计时 / 分组带内部前缀，避免与任务重名冲突
static std::wstring ItemKey(const LineInfo& L)
{
    switch (L.kind) {
    case LK_TODO: return TrimCopy(L.text);
    case LK_COUNTDOWN: return KEY_CD_PREFIX + TrimCopy(L.text);
    case LK_GROUP: return KEY_GROUP_PREFIX + TrimCopy(L.text);
    default: return L"";
    }
}

static std::wstring KeyDisplayName(const std::wstring& key)
{
    if (IsCountdownKey(key) || IsGroupKey(key)) return key.substr(2);
    return key;
}

static bool ParseTodoLineState(const std::wstring& line, std::wstring* todoText, bool* completed)
{
    LineInfo L = ParseLine(line);
    if (L.kind != LK_TODO) return false;
    if (todoText) *todoText = L.text;
    if (completed) *completed = L.ok;
    return true;
}

static bool IsTodoLine(const std::wstring& line)
{
    return ParseLine(line).kind == LK_TODO;
}

// 只在同一段内（分组标题 / 分组结束 / # 大标题 都会开启新段）把已完成的待办排到未完成之后
static void SortTodoLinesByCompletion(std::vector<std::wstring>& lines)
{
    std::vector<size_t> slots;
    std::vector<std::wstring> openLines, doneLines;
    auto flush = [&]() {
        size_t n = 0;
        for (const auto& l : openLines) lines[slots[n++]] = l;
        for (const auto& l : doneLines) lines[slots[n++]] = l;
        slots.clear(); openLines.clear(); doneLines.clear();
    };
    for (size_t i = 0; i < lines.size(); ++i) {
        LineInfo L = ParseLine(lines[i]);
        if (L.kind == LK_GROUP || L.kind == LK_GROUP_END || L.kind == LK_HEADING) { flush(); continue; }
        if (L.kind != LK_TODO) continue;
        slots.push_back(i);
        (L.ok ? doneLines : openLines).push_back(lines[i]);
    }
    flush();
}

// 按键找到条目所在行；hint 为行号提示（文件期间被改过也能找到）
static int FindItemLine(const std::vector<std::wstring>& lines, int hint, const std::wstring& key)
{
    if (key.empty()) return -1;
    if (hint >= 0 && (size_t)hint < lines.size() && ItemKey(ParseLine(lines[(size_t)hint])) == key) return hint;
    for (size_t i = 0; i < lines.size(); ++i) {
        if (ItemKey(ParseLine(lines[i])) == key) return (int)i;
    }
    return -1;
}

static bool ToggleTodoLineCompletion(int sourceIndex)
{
    if (sourceIndex < 0) return false;
    std::vector<std::wstring> lines;
    if (!ReadTodoFileLinesW(lines)) return false;
    if ((size_t)sourceIndex >= lines.size()) return false;
    LineInfo L = ParseLine(lines[(size_t)sourceIndex]);
    if (L.kind != LK_TODO) return false;
    L.ok = !L.ok;
    lines[(size_t)sourceIndex] = FormatLine(L);
    if (g_sinkCompleted) SortTodoLinesByCompletion(lines);   // 默认不移动：已完成项留在原位
    return WriteTodoFileLinesW(lines);
}

// 修改某个条目所在的行（找不到返回 false）。fn 返回 false 表示删除该行。
static bool EditItemLine(int hint, const std::wstring& key, const std::function<bool(LineInfo&)>& fn)
{
    std::vector<std::wstring> lines;
    if (!ReadTodoFileLinesW(lines)) return false;
    int idx = FindItemLine(lines, hint, key);
    if (idx < 0) return false;
    LineInfo L = ParseLine(lines[(size_t)idx]);
    if (fn(L)) lines[(size_t)idx] = FormatLine(L);
    else lines.erase(lines.begin() + idx);
    return WriteTodoFileLinesW(lines);
}

// 新建独立倒计时：放在已有倒计时之后；没有的话放在第一条待办 / 分组之前；都没有就追加到末尾
static bool InsertCountdownLine(const std::wstring& name, long long due, long long repeat)
{
    std::vector<std::wstring> lines;
    if (!ReadTodoFileLinesW(lines)) return false;
    LineInfo C;
    C.kind = LK_COUNTDOWN; C.lead = L"! "; C.text = name;
    C.hasDue = true; C.due = due; C.repeat = repeat;
    if (repeat > 0) { C.hasStart = true; C.start = NowEpoch(); }
    int lastCd = -1, firstList = -1;
    for (size_t i = 0; i < lines.size(); ++i) {
        LineInfo L = ParseLine(lines[i]);
        if (L.kind == LK_GROUP) { if (firstList < 0) firstList = (int)i; break; }
        if (L.kind == LK_COUNTDOWN) lastCd = (int)i;
        if (L.kind == LK_TODO && firstList < 0) firstList = (int)i;
    }
    size_t pos;
    if (lastCd >= 0) pos = (size_t)lastCd + 1;
    else if (firstList >= 0) pos = (size_t)firstList;
    else {
        pos = lines.size();
        while (pos > 0 && TrimCopy(lines[pos - 1]).empty()) pos--;
    }
    lines.insert(lines.begin() + pos, FormatLine(C));
    return WriteTodoFileLinesW(lines);
}

static int HitTestTodoCheckbox(int x, int y)
{
    for (const auto& hit : g_todoHitRects) {
        if (x >= hit.rc.left && x <= hit.rc.right && y >= hit.rc.top && y <= hit.rc.bottom) {
            return hit.sourceIndex;
        }
    }
    return -1;
}

static double ClampDouble(double value, double lo, double hi)
{
    if (hi < lo) hi = lo;
    if (value < lo) return lo;
    if (value > hi) return hi;
    return value;
}

static int ClampByte(double value)
{
    return (int)ClampDouble(value + 0.5, 0.0, 255.0);
}

static int CALLBACK EnumSystemFontProc(const LOGFONTW* lf, const TEXTMETRICW*, DWORD, LPARAM lParam)
{
    auto fonts = reinterpret_cast<std::vector<std::wstring>*>(lParam);
    if (!lf || !fonts) return 1;
    std::wstring name = lf->lfFaceName;
    if (name.empty() || name[0] == L'@') return 1; // 跳过竖排字体别名
    fonts->push_back(name);
    return 1;
}

static void EnsureSystemFontsLoaded()
{
    if (!g_systemFonts.empty()) return;

    HDC dc = GetDC(NULL);
    if (dc) {
        LOGFONTW lf = { 0 };
        lf.lfCharSet = DEFAULT_CHARSET;
        EnumFontFamiliesExW(dc, &lf, EnumSystemFontProc, (LPARAM)&g_systemFonts, 0);
        ReleaseDC(NULL, dc);
    }

    std::sort(g_systemFonts.begin(), g_systemFonts.end());
    g_systemFonts.erase(std::unique(g_systemFonts.begin(), g_systemFonts.end()), g_systemFonts.end());
    if (g_systemFonts.empty()) {
        g_systemFonts.push_back(L"Microsoft YaHei UI");
        g_systemFonts.push_back(L"Segoe UI");
        g_systemFonts.push_back(L"Arial");
    }
}

static std::wstring TrimCopy(const std::wstring& text)
{
    size_t first = 0;
    while (first < text.size() && iswspace((wint_t)text[first])) first++;
    size_t last = text.size();
    while (last > first && iswspace((wint_t)text[last - 1])) last--;
    return text.substr(first, last - first);
}

static bool TryParseUnsigned(const std::wstring& text, int& value)
{
    std::wstring s = TrimCopy(text);
    if (s.empty()) return false;
    int n = 0;
    for (wchar_t ch : s) {
        if (!iswdigit((wint_t)ch)) return false;
        n = n * 10 + (ch - L'0');
        if (n > 24 * 60 * 60) return false;
    }
    value = n;
    return true;
}

static std::vector<std::wstring> SplitWide(const std::wstring& text, wchar_t sep)
{
    std::vector<std::wstring> parts;
    size_t start = 0;
    while (start <= text.size()) {
        size_t pos = text.find(sep, start);
        if (pos == std::wstring::npos) {
            parts.push_back(text.substr(start));
            break;
        }
        parts.push_back(text.substr(start, pos - start));
        start = pos + 1;
    }
    return parts;
}

static bool HoverHideActive()
{
    return ((g_hoverHideEnabled && g_displayMode == 1) || g_peekActive) && !g_alertActive && !g_restoringAlert;
}

static void SetClickThrough(HWND hwnd, bool on)
{
    LONG_PTR ex = GetWindowLongPtr(hwnd, GWL_EXSTYLE);
    LONG_PTR nex = on ? (ex | WS_EX_TRANSPARENT) : (ex & ~(LONG_PTR)WS_EX_TRANSPARENT);
    if (nex != ex) SetWindowLongPtr(hwnd, GWL_EXSTYLE, nex);
}

// 只改整体不透明度，不重新绘制内容（hdcSrc 传 NULL 时 UpdateLayeredWindow 保留现有位图）
static void ApplyHoverAlpha(HWND hwnd)
{
    BLENDFUNCTION bf = { AC_SRC_OVER, 0, (BYTE)g_hoverAlpha, AC_SRC_ALPHA };
    UpdateLayeredWindow(hwnd, NULL, NULL, NULL, NULL, NULL, 0, &bf, ULW_ALPHA);
}

static void ResetHoverHide(HWND hwnd)
{
    KillTimer(hwnd, TIMER_HOVER_HIDE);
    g_hoverHidden = false;
    g_hoverStartTick = 0;
    SetClickThrough(hwnd, false);
    if (g_hoverAlpha != 255) {
        g_hoverAlpha = 255;
        ApplyHoverAlpha(hwnd);
    }
}

// 根据当前显示模式/设置启动或停止悬停检测
static void UpdateHoverHideTimer(HWND hwnd)
{
    if (HoverHideActive()) SetTimer(hwnd, TIMER_HOVER_HIDE, HOVER_HIDE_POLL_MS, nullptr);
    else ResetHoverHide(hwnd);
}

static void TickHoverHide(HWND hwnd)
{
    if (!HoverHideActive()) { ResetHoverHide(hwnd); return; }

    POINT pt; GetCursorPos(&pt);
    RECT wr; GetWindowRect(hwnd, &wr);
    bool inside = PtInRect(&wr, pt) != FALSE;
    bool reveal = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;   // 按住 Ctrl：显示并可操作
    bool busy = g_dragging || g_contextMenuOpen || GetCapture() == hwnd;
    bool wantHidden;   // true = 鼠标穿透
    int target;
    if (g_peekActive) {   // 轻浮层：默认半透明且穿透；悬停更淡；按住 Ctrl 才变实可操作
        bool interactive = reveal || busy;
        wantHidden = !interactive;
        target = interactive ? 255 : (inside ? PEEK_HOVER_ALPHA : PEEK_ALPHA);
    } else {
        wantHidden = inside && !reveal && !busy;
        // 悬停延时：需连续悬停满 g_hoverHideDelayMs 才隐藏；已隐藏时只要鼠标仍在卡片内就保持隐藏
        if (wantHidden && !g_hoverHidden) {
            ULONGLONG nowTick = GetTickCount64();
            if (g_hoverStartTick == 0) g_hoverStartTick = nowTick;
            if (nowTick - g_hoverStartTick < (ULONGLONG)g_hoverHideDelayMs) wantHidden = false;
        }
        else if (!wantHidden) {
            g_hoverStartTick = 0;
        }
        target = wantHidden ? 0 : 255;
    }

    if (wantHidden != g_hoverHidden) {
        g_hoverHidden = wantHidden;
        SetClickThrough(hwnd, wantHidden);
    }

    if (g_hoverAlpha != target) {
        if (target > g_hoverAlpha) g_hoverAlpha = (std::min)(target, g_hoverAlpha + HOVER_HIDE_FADE_STEP);
        else                       g_hoverAlpha = (std::max)(target, g_hoverAlpha - HOVER_HIDE_FADE_STEP);
        ApplyHoverAlpha(hwnd);
    }
}

// ============================================================================
//  正计时（每项任务的秒表）
//  保存在 C:\ProgramData\DesktopTip\timers，每行：kind\tduration\tstart\taccum\tfired\t任务文本
//  kind: up = 正计时；start 为本次开始计时的 Unix 秒（0 = 暂停中）；accum 为此前累计秒数。
//  旧版本的 down（倒计时）记录会在启动时换算成截止时间写进 TODO 文件（见 MigrateLegacyCountdowns）。
// ============================================================================
static const char* TIMERS_DIR = "C:\\ProgramData\\DesktopTip";
static const char* TIMERS_PATH = "C:\\ProgramData\\DesktopTip\\timers";
static const char* DUES_PATH = "C:\\ProgramData\\DesktopTip\\deadlines";
static const int kTaskPresetMinutes[] = { 5, 10, 15, 25, 30, 45, 60, 90 };
static const int kTaskPresetCount = (int)(sizeof(kTaskPresetMinutes) / sizeof(kTaskPresetMinutes[0]));

static long long NowEpoch() { return (long long)std::time(nullptr); }

void confWrite();

static long long TimerElapsed(const TaskTimer& t)
{
    long long e = t.accum + (t.start > 0 ? NowEpoch() - t.start : 0);
    return e < 0 ? 0 : e;
}

static void SaveTaskTimers()
{
    std::error_code ec;
    fs::create_directories(TIMERS_DIR, ec);
    std::ofstream f(TIMERS_PATH, std::ios::binary | std::ios::trunc);
    if (!f.is_open()) return;
    for (const auto& t : g_taskTimers) {
        std::ostringstream o;
        o << (t.countdown ? "down" : "up") << '\t' << t.duration << '\t' << t.start << '\t'
          << t.accum << '\t' << (t.fired ? 1 : 0) << '\t' << WideToUtf8(t.key) << '\n';
        f << o.str();
    }
}

static void NoteDueSet(const std::wstring& key, long long due);

// 旧版的任务倒计时（timers 文件里的 down 记录）→ 换算成截止时间写进 TODO 文件
static void MigrateLegacyCountdowns()
{
    bool any = false;
    for (const auto& t : g_taskTimers) if (t.countdown) { any = true; break; }
    if (!any) return;
    std::vector<std::wstring> lines;
    if (!ReadTodoFileLinesW(lines)) return;   // TODO 文件暂时读不到：下次再迁移
    long long now = NowEpoch();
    bool fileChanged = false;
    for (const auto& t : g_taskTimers) {
        if (!t.countdown || t.fired) continue;
        int idx = FindItemLine(lines, -1, t.key);
        if (idx < 0) continue;
        LineInfo L = ParseLine(lines[(size_t)idx]);
        if (L.kind != LK_TODO || L.hasDue || L.ok) continue;
        long long rem = t.duration - TimerElapsed(t);
        L.hasDue = true;
        L.due = now + (rem > 0 ? rem : 0);
        L.repeat = 0;
        L.cd = true;
        lines[(size_t)idx] = FormatLine(L);
        fileChanged = true;
        NoteDueSet(t.key, L.due);
    }
    if (fileChanged && !WriteTodoFileLinesW(lines)) return;
    g_taskTimers.erase(std::remove_if(g_taskTimers.begin(), g_taskTimers.end(),
        [](const TaskTimer& t) { return t.countdown; }), g_taskTimers.end());
    SaveTaskTimers();
}

static void LoadTaskTimers()
{
    g_taskTimersLoaded = true;
    g_taskTimers.clear();
    std::ifstream f(TIMERS_PATH, std::ios::binary);
    if (!f.is_open()) return;
    std::string bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    f.close();
    for (const auto& line : SplitLinesW(DecodeAutoToUtf16(bytes))) {
        std::vector<std::wstring> p = SplitWide(line, L'\t');
        if (p.size() < 6) continue;
        TaskTimer t;
        t.countdown = (p[0] == L"down");
        try {
            t.duration = std::stoll(p[1]);
            t.start = std::stoll(p[2]);
            t.accum = std::stoll(p[3]);
        } catch (...) { continue; }
        t.fired = (p[4] == L"1");
        std::wstring key = p[5];
        for (size_t k = 6; k < p.size(); ++k) key += L"\t" + p[k];
        if (key.empty()) continue;
        t.key = key;
        g_taskTimers.push_back(t);
    }
    MigrateLegacyCountdowns();
}

// 只返回正计时（旧版倒计时记录在迁移前一律忽略）
static TaskTimer* FindTaskTimer(const std::wstring& key)
{
    if (!g_taskTimersLoaded) LoadTaskTimers();
    for (auto& t : g_taskTimers) {
        if (t.key == key && !t.countdown) return &t;
    }
    return nullptr;
}

static TaskTimer& EnsureTaskTimer(const std::wstring& key)
{
    if (TaskTimer* t = FindTaskTimer(key)) return *t;
    TaskTimer t;
    t.key = key;
    t.countdown = false;
    g_taskTimers.push_back(t);
    return g_taskTimers.back();
}

static bool AnyTaskTimerRunning()
{
    if (!g_taskTimersLoaded) LoadTaskTimers();
    for (const auto& t : g_taskTimers) {
        if (t.start > 0 && !t.countdown) return true;
    }
    return false;
}

static void StartTaskStopwatch(const std::wstring& key)
{
    TaskTimer& t = EnsureTaskTimer(key);
    t.countdown = false;
    t.duration = 0;
    t.accum = 0;
    t.start = NowEpoch();
    t.fired = false;
    SaveTaskTimers();
}

static void PauseTaskTimer(TaskTimer& t)
{
    if (t.start > 0) {
        t.accum = TimerElapsed(t);
        t.start = 0;
    }
}

static void ToggleTaskTimerPause(const std::wstring& key)
{
    TaskTimer* t = FindTaskTimer(key);
    if (!t) return;
    if (t->start > 0) PauseTaskTimer(*t);
    else t->start = NowEpoch();
    SaveTaskTimers();
}

static void RestartTaskTimer(const std::wstring& key)
{
    TaskTimer* t = FindTaskTimer(key);
    if (!t) return;
    t->accum = 0;
    t->start = NowEpoch();
    t->fired = false;
    SaveTaskTimers();
}

static void RemoveTaskTimer(const std::wstring& key)
{
    if (!g_taskTimersLoaded) LoadTaskTimers();
    g_taskTimers.erase(std::remove_if(g_taskTimers.begin(), g_taskTimers.end(),
        [&](const TaskTimer& t) { return t.key == key; }), g_taskTimers.end());
    SaveTaskTimers();
}

// ============================================================================
//  截止时间的运行状态（不写进 TODO 文件的部分）
//  C:\ProgramData\DesktopTip\deadlines，每行：due\tsetAt\tfired\t条目键
//  setAt = 设定（或第一次看到）该截止时间的时刻，用于画进度环；fired = 是否已提醒过。
//  旧版还有 due = 0（暂停中的倒计时）与 due = -1（DUE_CYCLE，无截止日期的周期锚点）的记录：
//  现在周期提醒按 ^开始时间 推算，DUE_CYCLE 只在把旧写法换算成开始时间时读一次。
// ============================================================================
struct DueMeta {
    long long due = 0;
    long long setAt = 0;
    bool fired = false;
    bool seen = false;
    std::wstring key;
};
static std::vector<DueMeta> g_dueMeta;
static const long long DUE_CYCLE = -1;   // 长期周期提醒在 deadlines 文件里的记录
static bool g_dueMetaLoaded = false;

static std::wstring KeyForFile(const std::wstring& key)
{
    // 内部前缀 0x01 不便写入文本文件：独立倒计时写成 "!C:"、分组写成 "!G:"
    if (IsCountdownKey(key)) return L"!C:" + key.substr(2);
    if (IsGroupKey(key)) return L"!G:" + key.substr(2);
    return L"T:" + key;
}

static std::wstring KeyFromFile(const std::wstring& s)
{
    if (s.compare(0, 3, L"!C:") == 0) return KEY_CD_PREFIX + s.substr(3);
    if (s.compare(0, 3, L"!G:") == 0) return KEY_GROUP_PREFIX + s.substr(3);
    if (s.compare(0, 2, L"T:") == 0) return s.substr(2);
    return s;
}

static void LoadDueMeta()
{
    g_dueMetaLoaded = true;
    g_dueMeta.clear();
    std::ifstream f(DUES_PATH, std::ios::binary);
    if (!f.is_open()) return;
    std::string bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    for (const auto& line : SplitLinesW(DecodeAutoToUtf16(bytes))) {
        std::vector<std::wstring> p = SplitWide(line, L'\t');
        if (p.size() < 4) continue;
        DueMeta m;
        try {
            m.due = std::stoll(p[0]);
            m.setAt = std::stoll(p[1]);
        } catch (...) { continue; }
        m.fired = (p[2] == L"1");
        std::wstring k = p[3];
        for (size_t i = 4; i < p.size(); ++i) k += L"\t" + p[i];
        m.key = KeyFromFile(k);
        g_dueMeta.push_back(m);
    }
}

static void SaveDueMeta()
{
    std::error_code ec;
    fs::create_directories(TIMERS_DIR, ec);
    std::ofstream f(DUES_PATH, std::ios::binary | std::ios::trunc);
    if (!f.is_open()) return;
    for (const auto& m : g_dueMeta) {
        std::ostringstream o;
        o << m.due << '\t' << m.setAt << '\t' << (m.fired ? 1 : 0) << '\t' << WideToUtf8(KeyForFile(m.key)) << '\n';
        f << o.str();
    }
}

static int FindDueMeta(const std::wstring& key, long long due)
{
    if (!g_dueMetaLoaded) LoadDueMeta();
    for (size_t i = 0; i < g_dueMeta.size(); ++i) {
        if (g_dueMeta[i].due == due && g_dueMeta[i].key == key) return (int)i;
    }
    return -1;
}

// 通过界面设定 / 修改截止时间后调用：进度环从现在开始走，且可以再次提醒
static void NoteDueSet(const std::wstring& key, long long due)
{
    int i = FindDueMeta(key, due);
    if (i < 0) {
        DueMeta m;
        m.key = key; m.due = due;
        g_dueMeta.push_back(m);
        i = (int)g_dueMeta.size() - 1;
    }
    g_dueMeta[(size_t)i].setAt = NowEpoch();
    g_dueMeta[(size_t)i].fired = false;
    SaveDueMeta();
}

static long long DueSetAt(const std::wstring& key, long long due)
{
    int i = FindDueMeta(key, due);
    return i >= 0 ? g_dueMeta[(size_t)i].setAt : 0;
}

// 在 base 上加 months 个自然月（月末自动收拢，如 1-31 + 1 月 = 2-28/29）
static long long AddMonthsEpoch(long long base, int months)
{
    if (months <= 0) return base;
    std::tm t = LocalTm(base);
    int mon = t.tm_mon + months;
    t.tm_year += mon / 12;
    t.tm_mon = mon % 12;
    int dim = DaysInMonth(t.tm_year + 1900, t.tm_mon + 1);
    if (t.tm_mday > dim) t.tm_mday = dim;
    t.tm_isdst = -1;
    return (long long)std::mktime(&t);
}

// 把 now → due 拆成 月 / 天 / 时 / 分 / 秒
static void SplitRemain(long long now, long long due, long long out[5])
{
    for (int k = 0; k < 5; ++k) out[k] = 0;
    if (due <= now) return;
    int months = 0;
    while (months < 1200 && AddMonthsEpoch(now, months + 1) <= due) months++;
    long long rest = due - AddMonthsEpoch(now, months);
    if (rest < 0) rest = 0;
    out[0] = months;
    out[1] = rest / 86400;
    out[2] = (rest % 86400) / 3600;
    out[3] = (rest % 3600) / 60;
    out[4] = rest % 60;
}

// 计时显示：mm:ss 或 h:mm:ss
static std::wstring FormatClock(long long s)
{
    if (s < 0) s = 0;
    wchar_t buf[32];
    long long h = s / 3600, m = (s % 3600) / 60, sec = s % 60;
    if (h > 0) swprintf(buf, 32, L"%lld:%02lld:%02lld", h, m, sec);
    else swprintf(buf, 32, L"%02lld:%02lld", m, sec);
    return buf;
}

// 剩余时长：< 1 天用时钟格式，>= 1 天用「N天 hh:mm」，很久以后只显示天数
static std::wstring FormatRemain(long long s)
{
    if (s < 0) s = -s;
    if (s < 86400) return FormatClock(s);
    wchar_t buf[48];
    long long d = s / 86400, h = (s % 86400) / 3600, m = (s % 3600) / 60;
    if (d < 100) swprintf(buf, 48, L"%lld天 %02lld:%02lld", d, h, m);
    else swprintf(buf, 48, L"%lld天", d);
    return buf;
}

// 截止时刻：今天 / 明天 / 今年内 / 更远
static std::wstring FormatDueShort(long long due)
{
    std::tm d = LocalTm(due), n = LocalTm(NowEpoch());
    std::tm tm1 = LocalTm(NowEpoch() + 86400);
    wchar_t buf[48];
    if (d.tm_year == n.tm_year && d.tm_yday == n.tm_yday) swprintf(buf, 48, L"今天 %02d:%02d", d.tm_hour, d.tm_min);
    else if (d.tm_year == tm1.tm_year && d.tm_yday == tm1.tm_yday) swprintf(buf, 48, L"明天 %02d:%02d", d.tm_hour, d.tm_min);
    else if (d.tm_year == n.tm_year) swprintf(buf, 48, L"%02d-%02d %02d:%02d", d.tm_mon + 1, d.tm_mday, d.tm_hour, d.tm_min);
    else swprintf(buf, 48, L"%04d-%02d-%02d", d.tm_year + 1900, d.tm_mon + 1, d.tm_mday);
    return buf;
}

// 按任务文本切换完成状态（sourceIndex 只是提示，文件期间被改过也能找到正确的行）
static bool ToggleTodoByKey(int sourceIndex, const std::wstring& key)
{
    std::vector<std::wstring> lines;
    if (!ReadTodoFileLinesW(lines)) return false;
    int idx = FindItemLine(lines, sourceIndex, key);
    if (idx < 0 || !IsTodoLine(lines[(size_t)idx])) return false;
    return ToggleTodoLineCompletion(idx);
}

// 设置 / 清除截止时间；repeat < 0 表示保留原来的周期提醒；cd < 0 表示保留原来的「倒计时 / 固定日期」属性；
// start ≥ 0 时，已有开始时间的条目把开始时间改成它（「再计一轮」从现在起算）
static bool SetItemDue(int hint, const std::wstring& key, long long due, long long repeat, int cd = -1, long long start = -1)
{
    bool ok = EditItemLine(hint, key, [&](LineInfo& L) {
        if (L.kind != LK_TODO && L.kind != LK_COUNTDOWN) return true;
        L.hasDue = true;
        L.due = due;
        if (repeat >= 0) L.repeat = repeat;
        if (repeat > 0 && !L.hasStart) { L.hasStart = true; L.start = NowEpoch(); }
        if (start >= 0 && L.hasStart) L.start = start;
        if (cd >= 0) L.cd = cd != 0;
        if (L.repeat <= 0) { L.paused = false; L.pauseLeft = 0; }   // 重新设定倒计时即取消暂停
        return true;
    });
    if (ok) NoteDueSet(key, due);
    return ok;
}

static bool ClearItemDue(int hint, const std::wstring& key)
{
    return EditItemLine(hint, key, [&](LineInfo& L) {
        if (L.kind == LK_COUNTDOWN) return false;   // 独立倒计时没有截止时间就没有意义：直接删除
        L.hasDue = false;                            // 开始时间与周期提醒保留
        L.cd = false;
        if (L.repeat <= 0) { L.paused = false; L.pauseLeft = 0; }
        if (L.repeat <= 0) L.showDate = false;
        return true;
    });
}

// 该项的计时胶囊在「剩余时间」（默认）和「截止日期」（_DATE）之间切换
static bool ToggleItemDueDisplay(int hint, const std::wstring& key)
{
    return EditItemLine(hint, key, [&](LineInfo& L) {
        if (L.kind != LK_TODO && L.kind != LK_COUNTDOWN) return false;
        L.showDate = !L.showDate;
        return true;
    });
}

// 暂停（_PAUSE）对象：周期提醒（只停提醒，截止时间不受影响），或倒计时（独立倒计时 / 按剩余时长设定的任务）
//   withTime = true（右键菜单手动暂停）：记下剩余时长 `_PAUSE=25m30s`，继续时从这个时长接着倒计时；
//   withTime = false（提醒横幅「不再提醒」）：只加 `_PAUSE`。继续时周期提醒按开始时间推算下一次，
//   倒计时按「开始 → 截止」的时长再计一轮。
static bool PauseItem(int hint, const std::wstring& key, bool withTime)
{
    return EditItemLine(hint, key, [&](LineInfo& L) {
        long long now = NowEpoch();
        if (L.repeat > 0 && L.hasStart) {
            long long nx = EveryNextPoint(L, now);
            L.paused = true;
            L.pauseLeft = (withTime && nx > now) ? nx - now : 0;
        } else if (IsCountdownLike(L)) {
            L.paused = true;
            L.pauseLeft = (withTime && L.due > now) ? L.due - now : 0;
        }
        return true;
    });
}

static void MarkEveryChanged(const std::wstring& key);

// 继续：带剩余时长的从这个时长接着计；不带的周期提醒按开始时间推算，倒计时再计一轮（开始移到现在）
static bool ResumeItem(int hint, const std::wstring& key)
{
    bool every = false, due = false;
    long long newDue = 0;
    bool ok = EditItemLine(hint, key, [&](LineInfo& L) {
        if (!L.paused) return true;
        long long now = NowEpoch();
        if (L.repeat > 0 && L.hasStart) {
            every = true;
            if (L.pauseLeft > 0) {   // 下一次提醒 = 现在 + 剩余时长，之后每隔 _EVERY 一次：把开始时间对齐到这个节奏
                long long t = now + L.pauseLeft;
                L.start += ((t - L.start) % L.repeat + L.repeat) % L.repeat;
            }
        } else if (IsCountdownLike(L)) {
            long long nd = 0;
            if (L.pauseLeft > 0) nd = now + L.pauseLeft;
            else if (L.hasStart && L.due > L.start) nd = now + (L.due - L.start);
            if (nd > 0) {
                if (L.hasStart) L.start = (L.pauseLeft > 0) ? L.start + (nd - L.due) : now;
                L.due = nd;
                due = true; newDue = nd;
            }
        }
        L.paused = false;
        L.pauseLeft = 0;
        return true;
    });
    if (ok && every) MarkEveryChanged(key);
    if (ok && due) NoteDueSet(key, newDue);
    return ok;
}

// 勾选完成：按「勾选完成后」设置保留（划掉）、隐藏（_OK _HIDE）或删除该行
static bool CompleteTodoByKey(int hint, const std::wstring& key)
{
    if (g_completeAction == 2) {
        return EditItemLine(hint, key, [](LineInfo& L) { return L.kind != LK_TODO; });
    }
    if (g_completeAction == 1) {
        return EditItemLine(hint, key, [](LineInfo& L) {
            if (L.kind == LK_TODO) { L.ok = true; L.hide = true; L.show = false; }
            return true;
        });
    }
    return ToggleTodoByKey(hint, key);
}

static bool DeleteItem(int hint, const std::wstring& key)
{
    return EditItemLine(hint, key, [](LineInfo&) { return false; });
}

static bool ToggleItemHidden(int hint, const std::wstring& key)
{
    return EditItemLine(hint, key, [](LineInfo& L) { L.hide = !L.hide; return true; });
}

static bool ToggleItemShow(int hint, const std::wstring& key)
{
    return EditItemLine(hint, key, [](LineInfo& L) {
        if (L.kind == LK_TODO || L.kind == LK_COUNTDOWN) L.show = !L.show;
        return true;
    });
}

static bool ToggleGroupFold(int hint, const std::wstring& key)
{
    return EditItemLine(hint, key, [](LineInfo& L) {
        if (L.kind == LK_GROUP) L.fold = !L.fold;
        return true;
    });
}

// ============================================================================
//  到点提醒：卡片升到最前端 + 抖动 + 卡片顶部的提醒横幅（替代原先的全屏黑洞动画）
//  提醒期间暂停「悬停隐藏」，保证卡片可见、可点击；处理后恢复原显示模式。
// ============================================================================
static void SetAnimTimer(HWND hwnd);
static void BeginToggle(HWND hwnd, const TodoHitRect& hit);

static void RaiseForAlert(HWND hwnd)
{
    if (GetParent(hwnd) != NULL) {
        g_reparenting = true;
        SetParent(hwnd, NULL);
        g_reparenting = false;
    }
    SetWindowLongPtr(hwnd, GWLP_HWNDPARENT, 0);   // 解除与桌面层的 owner 关系，才能浮到最上层
    LONG_PTR ex = GetWindowLongPtr(hwnd, GWL_EXSTYLE);
    ex |= WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
    SetWindowLongPtr(hwnd, GWL_EXSTYLE, ex);
    SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0,
        SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_FRAMECHANGED | SWP_SHOWWINDOW);
}

static void StartShake(HWND hwnd)
{
    if (g_dragging) return;
    if (!g_shaking) {
        RECT wr; GetWindowRect(hwnd, &wr);
        g_shakeBase = { wr.left, wr.top };
    }
    g_shaking = true;
    g_shakeStart = steady_clock::now();
    g_shakeTimes++;
    MessageBeep(MB_ICONEXCLAMATION);
}

static void StopShake(HWND hwnd)
{
    if (!g_shaking) return;
    g_shaking = false;
    SetWindowPos(hwnd, NULL, g_shakeBase.x, g_shakeBase.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

static void TickShake(HWND hwnd)
{
    if (!g_shaking) return;
    if (g_dragging) { g_shaking = false; return; }   // 用户开始拖动：不再拉回
    double t = duration<double>(steady_clock::now() - g_shakeStart).count();
    if (t >= SHAKE_SEC) { StopShake(hwnd); return; }
    double base = (double)(fontHeight > 8 ? fontHeight : 24);
    double amp = (std::max)(10.0, base * 0.6);
    double k = 1.0 - t / SHAKE_SEC;                     // 衰减包络，收尾柔和
    int dx = (int)std::lround(amp * k * k * std::sin(2.0 * 3.14159265358979 * 7.5 * t));
    SetWindowPos(hwnd, NULL, g_shakeBase.x + dx, g_shakeBase.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

static void StartCardAlert(HWND hwnd, const std::wstring& title, const std::wstring& detail, const std::wstring& taskKey,
                           int offer = OFFER_NONE, long long span = 0, long long due = 0, bool loop = false)
{
    g_alertLoop = loop && offer == OFFER_RESTART && span > 0;
    g_alertTitle = title;
    g_alertDetail = detail;
    g_alertTaskKey = taskKey;
    g_alertOffer = (offer == OFFER_CYCLE || span > 0) ? offer : OFFER_NONE;
    g_alertRestartSpan = span;
    g_alertRestartDue = due;
    g_alertStarted = steady_clock::now();
    g_shakeTimes = 0;
    if (!g_alertActive) {
        g_alertActive = true;
        g_peekActive = false;   // 醒目提醒接管轻浮层
        g_peekGlance = false;
        ResetHoverHide(hwnd);   // 覆盖悬停隐藏：立即完全显示且可点击
    }
    RaiseForAlert(hwnd);
    StartShake(hwnd);
    SetAnimTimer(hwnd);
    RenderTip(hwnd);
}

static void StopCardAlert(HWND hwnd)
{
    if (!g_alertActive) return;
    StopShake(hwnd);
    g_restoringAlert = true;
    g_alertActive = false;
    g_alertTaskKey.clear();
    g_alertOffer = OFFER_NONE;
    g_bannerButtons.clear();
    ApplyDisplayMode(hwnd, g_displayMode);   // 恢复原来的层级（附着桌面 / 始终置顶），并重绘
    g_restoringAlert = false;
    UpdateHoverHideTimer(hwnd);
    confWrite();
    SetAnimTimer(hwnd);
}

// 前台是否处于全屏 / 演示 / 免打扰（此时不做轻浮现）
static bool UserIsBusy()
{
    QUERY_USER_NOTIFICATION_STATE st;
    if (FAILED(SHQueryUserNotificationState(&st))) return false;
    return st == QUNS_BUSY || st == QUNS_RUNNING_D3D_FULL_SCREEN || st == QUNS_PRESENTATION_MODE;
}

static void EndPeek(HWND hwnd)
{
    if (!g_peekActive) return;
    g_peekActive = false;
    g_peekGlance = false;
    ApplyDisplayMode(hwnd, g_displayMode);   // 沉回桌面层，并恢复完全不透明、可点击
}

// 轻浮层上 Ctrl 双击：沉回桌面层。当前已进入提前量的条目不再因临近截止而浮现（到点提醒照常）；
// 定时轻浮现从现在起重新计时。不在轻浮层时返回 false。
static bool SinkPeek(HWND hwnd)
{
    if (!g_peekActive || g_alertActive) return false;
    long long now = NowEpoch();
    for (const auto& d : g_openDues)
        if (d.first - now <= (long long)g_surfaceLeadSec) g_sunkDues.push_back(d);
    g_nextOpenDue = 0;                    // 下一次截止时间检查（1 秒内）会重新算出
    g_lastGlance = now;
    EndPeek(hwnd);
    return true;
}

// 智能浮现：每秒随截止时间检查一起调用，决定是否以轻浮层浮到最上面
static void UpdatePeek(HWND hwnd)
{
    if (g_displayMode != 2 || g_alertActive || g_restoringAlert) {
        if (g_displayMode != 2) { g_peekActive = false; g_peekGlance = false; }
        return;   // 提醒期间由提醒接管层级，结束后 StopCardAlert 会恢复显示模式
    }
    long long now = NowEpoch();
    if (g_lastGlance == 0) g_lastGlance = now;   // 启动后先等一个完整间隔
    bool busy = UserIsBusy();
    bool upcoming = g_surfaceLeadSec > 0 && g_nextOpenDue > 0 && g_nextOpenDue - now <= (long long)g_surfaceLeadSec;
    bool glance = false;
    if (g_peekActive && g_peekGlance && now < g_peekUntil) glance = true;
    else if (!g_peekActive && g_surfaceEverySec > 0 && g_hasOpenItems
             && now - g_lastGlance >= (long long)g_surfaceEverySec) {
        g_lastGlance = now;
        if (!busy) { glance = true; g_peekUntil = now + PEEK_GLANCE_SEC; }
    }
    bool want = !busy && (upcoming || glance);
    if (g_dragging || g_contextMenuOpen) want = g_peekActive;   // 操作中不切换层级
    if (want && !g_peekActive) {
        g_peekActive = true;
        g_peekGlance = !upcoming;
        g_hoverAlpha = 0;                 // 从透明淡入到轻浮层
        RaiseForAlert(hwnd);
        RenderTip(hwnd);
        g_hoverHidden = false;
        UpdateHoverHideTimer(hwnd);
        SetClickThrough(hwnd, true);
        g_hoverHidden = true;
    } else if (g_peekActive) {
        if (upcoming) g_peekGlance = false;
        if (!want) EndPeek(hwnd);
    }
}

// 「1天」「2小时30分」「25分钟」：周期的简短写法（最多两段）
static std::wstring FormatSpanHuman(long long s)
{
    if (s < 1) s = 1;
    long long parts[4] = { s / 86400, (s % 86400) / 3600, (s % 3600) / 60, s % 60 };
    const wchar_t* units[4] = { L"天", L"小时", L"分", L"秒" };
    std::wstring out;
    int n = 0;
    for (int i = 0; i < 4 && n < 2; ++i) {
        if (parts[i] == 0) { if (n > 0) break; continue; }
        out += std::to_wstring(parts[i]) + units[i];
        n++;
    }
    if (n == 1 && out.back() == L'分') out += L"钟";
    return out;
}

// 每秒检查截止时间是否已到（任务与独立倒计时共用）
static void CheckDeadlines(HWND hwnd)
{
    if (!g_dueMetaLoaded) LoadDueMeta();
    std::vector<std::wstring> lines;
    if (!ReadTodoFileLinesW(lines)) return;
    long long now = NowEpoch();
    for (auto& m : g_dueMeta) m.seen = false;
    bool metaChanged = false, fileChanged = false;
    struct Fire { std::wstring key, title, detail; int offer = OFFER_NONE; long long span = 0; long long due = 0; bool loop = false; };

    std::vector<Fire> fires;

    auto meta = [&](const std::wstring& key, long long due) -> size_t {
        int i = FindDueMeta(key, due);
        if (i < 0) {
            DueMeta m;
            m.key = key; m.due = due; m.setAt = now;
            g_dueMeta.push_back(m);
            metaChanged = true;
            i = (int)g_dueMeta.size() - 1;
        }
        g_dueMeta[(size_t)i].seen = true;
        return (size_t)i;
    };

    // 智能浮现 / 到点提醒统筹各标记：
    //   _OK 已完成 → 不提醒；_PAUSE 只停周期提醒，截止时间照常提醒；
    //   _HIDE 隐藏（自身隐藏，或所在分组隐藏且自身没有 _SHOW）→ 不浮现、到点也不提醒（静默记为已提醒）；
    //     例外：_EVERY 周期提醒隐藏了也照常提醒；
    //   _FOLD 只是收起显示，照常提醒。
    long long nextDue = 0;
    bool openItems = false;
    g_openDues.clear();
    std::vector<std::pair<int, bool>> groupHidden;   // 分组层级 → 是否隐藏
    for (size_t i = 0; i < lines.size(); ++i) {
        LineInfo L = ParseLine(lines[i]);
        if (L.kind == LK_HEADING) { groupHidden.clear(); continue; }
        if (L.kind == LK_GROUP_END || L.kind == LK_GROUP) {
            while (!groupHidden.empty() && groupHidden.back().first >= L.level) groupHidden.pop_back();
            if (L.kind == LK_GROUP) groupHidden.push_back({ L.level, L.hide });
            continue;
        }
        if (L.kind != LK_TODO && L.kind != LK_COUNTDOWN) continue;
        bool ancHidden = false;
        for (const auto& g : groupHidden) if (g.second) ancHidden = true;
        bool hidden = L.hide || (ancHidden && !L.show);
        std::wstring key = ItemKey(L);
        if (L.legacy) {   // 旧写法（/1h、没有开始时间的 _EVERY、_PAUSE=剩余时长）→ 写回新写法
            if (!L.hasDue && L.repeat > 0) {   // 无截止日期的周期提醒：沿用 deadlines 文件里记下的周期锚点
                int ci = FindDueMeta(key, DUE_CYCLE);
                if (ci >= 0 && g_dueMeta[(size_t)ci].setAt > 0 && g_dueMeta[(size_t)ci].setAt <= now) L.start = g_dueMeta[(size_t)ci].setAt;
            }
            lines[i] = FormatLine(L);
            fileChanged = true;
            g_lastPing[key] = EveryLastPoint(L, now);   // 换算出来的周期点不当作新到的提醒
        }
        if (!L.ok && !hidden) openItems = true;
        // 周期提醒：从开始时间起每隔 _EVERY 提醒一次（提醒时刻 = 开始 + k × 间隔），有截止时间的到截止为止。
        // 隐藏的也提醒，暂停（_PAUSE）的不提醒；程序关着时错过超过 1 分钟的不补。
        if (L.repeat > 0 && L.hasStart && !L.ok) {
            long long p = EveryLastPoint(L, now);
            auto lp = g_lastPing.find(key);
            if (lp == g_lastPing.end()) g_lastPing[key] = (now - p <= 60) ? 0 : p;
            if (p > 0 && now - p <= 60 && g_lastPing[key] != p && !L.paused && (!L.hasDue || p < L.due)) {
                g_lastPing[key] = p;
                Fire f;
                f.key = key;
                f.title = L"周期提醒 · 每 " + FormatSpanHuman(L.repeat);
                f.detail = ProcessPlaceholdersW(TrimCopy(L.text));
                if (L.hasDue) f.detail += L" · 截止 " + FormatDueShort(L.due);
                f.offer = OFFER_CYCLE;
                fires.push_back(f);
            }
        }
        if (!L.hasDue) continue;
        size_t mi = meta(key, L.due);
        if (L.paused && IsCountdownLike(L)) continue;   // 暂停中的倒计时：不计时、到点不提醒
        bool fixedDate = (L.kind == LK_TODO && !L.cd);
        if (!L.ok && !hidden && L.due > now) {
            OpenDue d(L.due, key);
            g_openDues.push_back(d);
            bool sunk = std::find(g_sunkDues.begin(), g_sunkDues.end(), d) != g_sunkDues.end();
            if (!sunk && (nextDue == 0 || L.due < nextDue)) nextDue = L.due;
        }
        if (L.ok || g_dueMeta[mi].fired || now < L.due) continue;
        g_dueMeta[mi].fired = true;
        metaChanged = true;

        Fire f;
        f.key = key;
        std::wstring name = ProcessPlaceholdersW(TrimCopy(L.text));
        if (L.kind == LK_COUNTDOWN) {
            f.title = name.empty() ? L"倒计时结束" : name;
            f.detail = L"倒计时结束 · " + FormatDueText(L.due);
        } else {
            f.title = L"截止时间到";
            f.detail = name;
        }
        // 不再自动循环：到点时询问是否继续（20 秒内无人响应就不继续）
        //   倒计时 → 「再计一轮」：时长 = 开始 → 截止，或这一轮设定的总长；
        //   固定截止日期 → 「推迟」：按这一轮设定的时长（设定时刻 → 截止）顺延，未知时按 1 天
        {
            long long setAt = g_dueMeta[mi].setAt;
            long long round = (setAt > 0 && L.due > setAt) ? L.due - setAt : 0;
            if (fixedDate) { f.offer = OFFER_POSTPONE; f.span = round >= 60 ? round : 86400; }
            else { f.offer = OFFER_RESTART; f.span = (L.hasStart && L.due > L.start) ? L.due - L.start : round; f.loop = L.hasStart; }
            f.due = L.due;
        }
        if (hidden) continue;                    // 隐藏的条目：静默记为已提醒
        fires.push_back(f);
    }
    size_t before = g_dueMeta.size();
    g_dueMeta.erase(std::remove_if(g_dueMeta.begin(), g_dueMeta.end(),
        [](const DueMeta& m) { return !m.seen; }), g_dueMeta.end());
    if (g_dueMeta.size() != before) metaChanged = true;
    if (fileChanged) WriteTodoFileLinesW(lines);
    if (metaChanged) SaveDueMeta();
    g_nextOpenDue = nextDue;
    g_hasOpenItems = openItems;
    g_sunkDues.erase(std::remove_if(g_sunkDues.begin(), g_sunkDues.end(), [](const OpenDue& d) {
        return std::find(g_openDues.begin(), g_openDues.end(), d) == g_openDues.end();
    }), g_sunkDues.end());                // 已到点 / 完成 / 改期的不再记着
    for (const auto& f : fires) {
        StartCardAlert(hwnd, f.title, f.detail, f.key, f.offer, f.span, f.due, f.loop);
    }
    UpdatePeek(hwnd);
}

// 限时选项还剩几秒（0 = 已过期或不提供）
static int AlertRestartLeft()
{
    if (!g_alertActive || g_alertOffer == OFFER_NONE || g_alertTaskKey.empty()) return 0;
    double el = duration<double>(steady_clock::now() - g_alertStarted).count();
    int left = (int)std::ceil((double)ALERT_RESTART_SEC - el);
    return left > 0 ? left : 0;
}

static std::vector<std::pair<int, std::wstring>> BannerButtonSpec()
{
    std::vector<std::pair<int, std::wstring>> v;
    bool task = !g_alertTaskKey.empty() && !IsCountdownKey(g_alertTaskKey);
    int left = AlertRestartLeft();
    wchar_t sec[16];
    swprintf(sec, 16, L" · %02ds", left);
    if (g_alertOffer == OFFER_CYCLE || (g_alertOffer == OFFER_RESTART && g_alertLoop)) {   // 继续提醒 / 不再提醒，默认继续
        v.push_back({ BANNER_RESTART, std::wstring(L"继续提醒") + (left > 0 ? sec : L"") });
        v.push_back({ BANNER_STOP_EVERY, L"不再提醒" });
        return v;
    }
    if (g_alertOffer == OFFER_POSTPONE && task) {                // 固定截止日期：确认完成 / 更新截止日期，默认显示逾期
        v.push_back({ BANNER_DONE, L"确认完成" });
        v.push_back({ BANNER_EDIT_DUE, L"更新截止日期…" });
        return v;
    }
    if (task) v.push_back({ BANNER_DONE, L"完成" });
    if (left > 0 && g_alertOffer == OFFER_RESTART)
        v.push_back({ BANNER_RESTART, L"再计 " + FormatSpanHuman(g_alertRestartSpan) + sec });
    v.push_back({ BANNER_SNOOZE, L"+5 分钟" });
    v.push_back({ BANNER_DISMISS, L"知道了" });
    return v;
}

// 限时选项 20 秒没人点：周期提醒 → 默认继续（关掉横幅）；有开始时间的倒计时 → 自动再计一轮；
// 固定截止日期 → 关掉横幅，条目显示逾期。没有开始时间的倒计时照旧：「再计」按钮消失，横幅留着。
static void ExpireAlertOffer(HWND hwnd)
{
    if (!g_alertActive || g_alertOffer == OFFER_NONE || g_alertTaskKey.empty() || AlertRestartLeft() > 0) return;
    if (g_alertOffer == OFFER_RESTART && !g_alertLoop) return;
    if (g_alertOffer == OFFER_RESTART) {
        long long now = NowEpoch();
        SetItemDue(-1, g_alertTaskKey, now + g_alertRestartSpan, -1, -1, now);
    }
    StopCardAlert(hwnd);
    RenderTip(hwnd);
}

static void PromptItemDue(HWND hwnd, int hint, const std::wstring& key);
static bool SetItemEvery(int hint, const std::wstring& key, long long every);

// 「知道了」：不重复的独立倒计时到点后从文件里移除；任务保留截止时间（显示为已超时）
static void DismissDueItem(const std::wstring& key)
{
    if (!IsCountdownKey(key)) return;
    std::vector<std::wstring> lines;
    if (!ReadTodoFileLinesW(lines)) return;
    int idx = FindItemLine(lines, -1, key);
    if (idx < 0) return;
    LineInfo L = ParseLine(lines[(size_t)idx]);
    if (L.kind == LK_COUNTDOWN && L.due <= NowEpoch()) {
        lines.erase(lines.begin() + idx);
        WriteTodoFileLinesW(lines);
    }
}

static void HandleBannerAction(HWND hwnd, int action)
{
    std::wstring key = g_alertTaskKey;
    if (action == BANNER_DONE && !key.empty() && !IsCountdownKey(key)) {
        StopCardAlert(hwnd);
        for (const auto& h : g_todoHitRects) {
            if (h.key == key && !h.completed) {
                TodoHitRect copy = h;
                BeginToggle(hwnd, copy);   // 播放完成动画
                return;
            }
        }
        if (CompleteTodoByKey(-1, key)) RenderTip(hwnd);
        return;
    }
    if (action == BANNER_RESTART && !key.empty() && (AlertRestartLeft() > 0 || g_alertOffer == OFFER_CYCLE)) {
        long long now = NowEpoch(), span = g_alertRestartSpan;
        if (g_alertOffer == OFFER_CYCLE) {         // 周期提醒：继续，下一次照常提醒
        } else if (g_alertOffer == OFFER_POSTPONE) {   // 固定截止日期：按同样的时长把截止日期推迟到将来
            long long nd = g_alertRestartDue > 0 ? g_alertRestartDue : now;
            while (nd <= now) nd += span;
            SetItemDue(-1, key, nd, -1);
        } else {                                   // 倒计时：从现在起按同样的时长再计一轮（有开始时间的一并移到现在）
            SetItemDue(-1, key, now + span, -1, -1, now);
        }
    } else if (action == BANNER_EDIT_DUE && !key.empty()) {
        StopCardAlert(hwnd);
        PromptItemDue(hwnd, -1, key);
        RenderTip(hwnd);
        return;
    } else if (action == BANNER_STOP_EVERY && !key.empty()) {
        PauseItem(-1, key, false);   // 不再提醒：加 `_PAUSE`（不带时长）。周期提醒停提醒、截止时间照常；循环倒计时停在这里。右键菜单里继续
    } else if (action == BANNER_SNOOZE && !key.empty()) {
        SetItemDue(-1, key, NowEpoch() + 5 * 60, -1);   // 截止时间改为 5 分钟后
    } else if (action == BANNER_DISMISS) {
        DismissDueItem(key);
    }
    StopCardAlert(hwnd);
}

// ============================================================================
//  完成动画 / 行滑动
// ============================================================================
static void SetAnimTimer(HWND hwnd)
{
    bool fast = g_completeAnim.active || g_settling || g_shaking;
    bool on = fast || g_alertActive;
    if (!on) {
        if (g_animTimerOn) { KillTimer(hwnd, TIMER_ANIM); g_animTimerOn = false; }
        return;
    }
    UINT iv = fast ? 15 : 50;   // 动画 ~60fps；提醒横幅呼吸光 ~20fps
    if (!g_animTimerOn || iv != g_animTimerInterval) {
        SetTimer(hwnd, TIMER_ANIM, iv, nullptr);
        g_animTimerOn = true;
        g_animTimerInterval = iv;
    }
}

static void SnapshotRowsForSettle()
{
    g_settleFrom = g_lastRowY;
    g_settling = true;
    g_settleStart = steady_clock::now();
}

static void CommitCompletion(HWND hwnd)
{
    if (!g_completeAnim.active) return;
    CompleteAnim a = g_completeAnim;
    g_completeAnim.active = false;
    SnapshotRowsForSettle();   // 开启「已完成项沉底」/ 完成后隐藏或删除时各行平滑滑到新位置；否则原位不动
    if (CompleteTodoByKey(a.sourceIndex, a.key)) {
        g_justCompletedKey = a.key;
        if (TaskTimer* t = FindTaskTimer(a.key)) {   // 完成即停表，保留最终用时
            PauseTaskTimer(*t);
            t->fired = true;
            SaveTaskTimers();
        }
        if (g_alertActive && g_alertTaskKey == a.key) StopCardAlert(hwnd);
    } else {
        g_settling = false;
        g_settleFrom.clear();
    }
    SetAnimTimer(hwnd);
}

static void BeginToggle(HWND hwnd, const TodoHitRect& hit)
{
    if (g_completeAnim.active) CommitCompletion(hwnd);   // 上一个动画未结束：直接落定
    if (!hit.completed) {
        g_completeAnim.active = true;
        g_completeAnim.sourceIndex = hit.sourceIndex;
        g_completeAnim.key = hit.key;
        g_completeAnim.start = steady_clock::now();
    } else {
        SnapshotRowsForSettle();
        g_justCompletedKey.clear();
        if (!ToggleTodoByKey(hit.sourceIndex, hit.key)) {
            g_settling = false;
            g_settleFrom.clear();
        }
    }
    SetAnimTimer(hwnd);
    RenderTip(hwnd);
}

static void TickAnimations(HWND hwnd)
{
    auto now = steady_clock::now();
    if (g_completeAnim.active && duration<double>(now - g_completeAnim.start).count() >= COMPLETE_ANIM_SEC) {
        CommitCompletion(hwnd);
    }
    if (g_settling && duration<double>(now - g_settleStart).count() >= SETTLE_ANIM_SEC) {
        g_settling = false;
        g_settleFrom.clear();
        g_justCompletedKey.clear();
    }
    if (g_alertActive && !g_shaking && g_shakeTimes < SHAKE_MAX_TIMES &&
        duration<double>(now - g_shakeStart).count() >= SHAKE_REPEAT_SEC) {
        StartShake(hwnd);
    }
    TickShake(hwnd);
    RenderTip(hwnd);
    SetAnimTimer(hwnd);
}

static std::wstring Ellipsize(const std::wstring& s, size_t maxChars)
{
    if (s.size() <= maxChars) return s;
    return s.substr(0, maxChars) + L"…";
}

// ============================================================================
//  倒计时设定对话框
//  两种设定方式可随时切换、互相换算：「截止时间」（年月日 时分秒）与「剩余时长」（月 天 时 分 秒）。
//  确定后一律换算成截止时间（@YYYY-MM-DD HH:MM:SS）写进 TODO 文件。
// ============================================================================
#define IDC_DUE_NAME     3301
#define IDC_DUE_TAB_ABS  3302
#define IDC_DUE_TAB_REL  3303
#define IDC_DUE_PICKER   3304
#define IDC_DUE_REL0     3310   // 3310..3314：月 天 时 分 秒
#define IDC_DUE_SPIN0    3320
#define IDC_DUE_REPEAT   3330
#define IDC_DUE_PREVIEW  3331

struct DueDialogState {
    std::wstring heading, sub;
    bool askName = false;
    std::wstring name;
    long long due = 0;          // 初始值 / 结果
    long long repeat = 0;       // 初始值 / 结果
    long long fixedRepeat = 0;  // 编辑已有的重复项时保留原间隔
    bool repeatChecked = false;
    int mode = 1;               // 0 = 截止时间，1 = 剩余时长
    bool isStart = false;       // 设定开始时间：可以是过去的时刻，「剩余时长」页改为「多久后开始」
    bool accepted = false;
    double k = 1.0;             // DPI 缩放
    HFONT font = NULL, fontBold = NULL, fontSmall = NULL;
    HBRUSH bg = NULL;
    HWND nameEdit = NULL, tabAbs = NULL, tabRel = NULL, picker = NULL, preview = NULL, repeatBox = NULL;
    HWND relEdit[5] = {}, relSpin[5] = {}, relLabel[5] = {};
};

static void PickerSet(HWND picker, long long due)
{
    std::tm t = LocalTm(due);
    SYSTEMTIME st = {};
    st.wYear = (WORD)(t.tm_year + 1900); st.wMonth = (WORD)(t.tm_mon + 1); st.wDay = (WORD)t.tm_mday;
    st.wDayOfWeek = (WORD)t.tm_wday;
    st.wHour = (WORD)t.tm_hour; st.wMinute = (WORD)t.tm_min; st.wSecond = (WORD)t.tm_sec;
    SendMessageW(picker, DTM_SETSYSTEMTIME, GDT_VALID, (LPARAM)&st);
}

static long long PickerGet(HWND picker)
{
    SYSTEMTIME st = {};
    if (SendMessageW(picker, DTM_GETSYSTEMTIME, 0, (LPARAM)&st) != GDT_VALID) return 0;
    return LocalEpoch(st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
}

static long long RelGet(DueDialogState* s, long long now)
{
    long long v[5] = { 0, 0, 0, 0, 0 };
    for (int i = 0; i < 5; ++i) {
        wchar_t buf[32] = { 0 };
        GetWindowTextW(s->relEdit[i], buf, 32);
        long long n = 0;
        for (wchar_t* p = buf; *p; ++p) {
            if (*p >= L'0' && *p <= L'9') { n = n * 10 + (*p - L'0'); if (n > 100000000) break; }
        }
        v[i] = n;
    }
    if (v[0] > 1200) v[0] = 1200;
    return AddMonthsEpoch(now, (int)v[0]) + v[1] * 86400 + v[2] * 3600 + v[3] * 60 + v[4];
}

static void RelSet(DueDialogState* s, long long now, long long due)
{
    long long v[5];
    SplitRemain(now, due, v);
    for (int i = 0; i < 5; ++i) SetWindowTextW(s->relEdit[i], std::to_wstring(v[i]).c_str());
}

static long long DueDlgCurrent(DueDialogState* s)
{
    long long now = NowEpoch();
    return s->mode == 0 ? PickerGet(s->picker) : RelGet(s, now);
}

// 到点后不再自动循环（倒计时会询问是否再计一轮），「重复」勾选框不再显示；
// 原有的 _EVERY 间隔（截止前的周期提醒）编辑时原样保留，改用右键 ▸ 截止时间 ▸ 周期提醒 设置
static bool DueDlgRepeatAllowed(DueDialogState*) { return false; }

static void DueDlgPreview(DueDialogState* s)
{
    long long now = NowEpoch();
    long long due = DueDlgCurrent(s);
    std::wstring text;
    if (s->isStart) {
        if (s->mode == 1 && due <= now) text = L"现在开始";
        else if (due <= now) text = L"已于 " + FormatRemain(now - due) + L" 前开始";
        else if (s->mode == 0) text = FormatRemain(due - now) + L" 后开始";
        else text = L"将于 " + FormatDueText(due) + L" 开始";
        SetWindowTextW(s->preview, text.c_str());
        return;
    }
    if (due <= now) {
        text = L"这个时间已经过去了，请设一个将来的时刻";
    } else if (s->mode == 0) {
        text = L"还剩 " + FormatRemain(due - now);
    } else {
        text = L"将于 " + FormatDueText(due) + L" 到点";
    }
    if (due > now && DueDlgRepeatAllowed(s) && SendMessageW(s->repeatBox, BM_GETCHECK, 0, 0) == BST_CHECKED) {
        long long rep = s->fixedRepeat > 0 ? s->fixedRepeat : due - now;
        text += L"，之后每隔 " + FormatRemain(rep) + L" 重复";
    }
    SetWindowTextW(s->preview, text.c_str());
}

static void DueDlgShowMode(DueDialogState* s)
{
    ShowWindow(s->picker, s->mode == 0 ? SW_SHOW : SW_HIDE);
    for (int i = 0; i < 5; ++i) {
        ShowWindow(s->relEdit[i], s->mode == 1 ? SW_SHOW : SW_HIDE);
        ShowWindow(s->relSpin[i], s->mode == 1 ? SW_SHOW : SW_HIDE);
        ShowWindow(s->relLabel[i], s->mode == 1 ? SW_SHOW : SW_HIDE);
    }
    SendMessageW(s->tabAbs, BM_SETCHECK, s->mode == 0 ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(s->tabRel, BM_SETCHECK, s->mode == 1 ? BST_CHECKED : BST_UNCHECKED, 0);
    ShowWindow(s->repeatBox, DueDlgRepeatAllowed(s) ? SW_SHOW : SW_HIDE);
}

static LRESULT CALLBACK DueDialogProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    DueDialogState* s = (DueDialogState*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg) {
    case WM_CREATE: {
        CREATESTRUCTW* cs = (CREATESTRUCTW*)lParam;
        s = (DueDialogState*)cs->lpCreateParams;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)s);
        HINSTANCE hi = GetModuleHandle(NULL);
        double k = s->k;
        auto X = [k](int v) { return (int)(v * k + 0.5); };
        auto mk = [&](DWORD ex, const wchar_t* cls, const wchar_t* text, DWORD style, int x, int y, int w, int h, int id, HFONT f) {
            HWND c = CreateWindowExW(ex, cls, text, WS_CHILD | WS_VISIBLE | style, X(x), X(y), X(w), X(h),
                hwnd, (HMENU)(INT_PTR)id, hi, NULL);
            SendMessageW(c, WM_SETFONT, (WPARAM)f, TRUE);
            return c;
        };
        const int W = 400, P = 22;
        int y = 18;
        mk(0, L"STATIC", s->heading.c_str(), 0, P, y, W - 2 * P, 24, 0, s->fontBold);
        y += 26;
        if (!s->sub.empty()) { mk(0, L"STATIC", s->sub.c_str(), SS_ENDELLIPSIS | SS_NOPREFIX, P, y, W - 2 * P, 20, 1, s->fontSmall); y += 22; }
        y += 10;
        if (s->askName) {
            mk(0, L"STATIC", L"名称（可留空）", 0, P, y, W - 2 * P, 20, 0, s->font);
            y += 22;
            s->nameEdit = mk(WS_EX_CLIENTEDGE, L"EDIT", s->name.c_str(), WS_TABSTOP | ES_AUTOHSCROLL, P, y, W - 2 * P, 28, IDC_DUE_NAME, s->font);
            y += 40;
        }
        s->tabAbs = mk(0, L"BUTTON", s->isStart ? L"开始时间" : L"截止时间", WS_TABSTOP | WS_GROUP | BS_AUTORADIOBUTTON | BS_PUSHLIKE, P, y, 112, 30, IDC_DUE_TAB_ABS, s->font);
        s->tabRel = mk(0, L"BUTTON", s->isStart ? L"多久后开始" : L"剩余时长", BS_AUTORADIOBUTTON | BS_PUSHLIKE, P + 112, y, 112, 30, IDC_DUE_TAB_REL, s->font);
        y += 44;
        s->picker = mk(0, DATETIMEPICK_CLASSW, L"", WS_TABSTOP | WS_GROUP, P, y, 260, 30, IDC_DUE_PICKER, s->font);
        SendMessageW(s->picker, DTM_SETFORMATW, 0, (LPARAM)L"yyyy'-'MM'-'dd'   'HH':'mm':'ss");
        static const wchar_t* units[5] = { L"月", L"天", L"时", L"分", L"秒" };
        static const int maxv[5] = { 1200, 9999, 999, 999, 999 };
        for (int i = 0; i < 5; ++i) {
            int x = P + i * 71;
            s->relEdit[i] = mk(WS_EX_CLIENTEDGE, L"EDIT", L"0", WS_TABSTOP | ES_NUMBER | ES_RIGHT, x, y + 1, 48, 28, IDC_DUE_REL0 + i, s->font);
            s->relSpin[i] = CreateWindowExW(0, UPDOWN_CLASSW, L"", WS_CHILD | WS_VISIBLE | UDS_SETBUDDYINT | UDS_ALIGNRIGHT |
                UDS_ARROWKEYS | UDS_NOTHOUSANDS | UDS_HOTTRACK, 0, 0, 0, 0, hwnd, (HMENU)(INT_PTR)(IDC_DUE_SPIN0 + i), hi, NULL);
            SendMessageW(s->relSpin[i], UDM_SETBUDDY, (WPARAM)s->relEdit[i], 0);
            SendMessageW(s->relSpin[i], UDM_SETRANGE32, 0, maxv[i]);
            s->relLabel[i] = mk(0, L"STATIC", units[i], SS_CENTERIMAGE, x + 50, y, 20, 30, 0, s->font);
        }
        y += 42;
        s->preview = mk(0, L"STATIC", L"", SS_NOPREFIX | SS_ENDELLIPSIS, P, y, W - 2 * P, 20, IDC_DUE_PREVIEW, s->fontSmall);
        y += 30;
        s->repeatBox = mk(0, L"BUTTON", L"到点后按同样的间隔重复", WS_TABSTOP | BS_AUTOCHECKBOX, P, y, W - 2 * P, 24, IDC_DUE_REPEAT, s->font);
        SendMessageW(s->repeatBox, BM_SETCHECK, s->repeatChecked ? BST_CHECKED : BST_UNCHECKED, 0);
        y += 44;
        mk(0, L"BUTTON", L"确定", WS_TABSTOP | BS_DEFPUSHBUTTON, W - P - 2 * 92 - 10, y, 92, 32, IDOK, s->font);
        mk(0, L"BUTTON", L"取消", WS_TABSTOP, W - P - 92, y, 92, 32, IDCANCEL, s->font);

        long long now = NowEpoch();
        PickerSet(s->picker, s->due);
        RelSet(s, now, s->due);
        DueDlgShowMode(s);
        DueDlgPreview(s);
        SetFocus(s->askName ? s->nameEdit : (s->mode == 0 ? s->picker : s->relEdit[3]));
        if (s->mode == 1) SendMessageW(s->relEdit[3], EM_SETSEL, 0, -1);
        SetTimer(hwnd, 1, 1000, NULL);   // 「还剩…」每秒更新
        return 0;
    }
    case WM_CTLCOLORSTATIC: {
        HDC dc = (HDC)wParam;
        SetBkMode(dc, TRANSPARENT);
        HWND c = (HWND)lParam;
        int id = GetDlgCtrlID(c);
        SetTextColor(dc, (id == IDC_DUE_PREVIEW || id == 1) ? RGB(110, 116, 128) : RGB(28, 32, 40));
        return (LRESULT)s->bg;
    }
    case WM_CTLCOLORBTN:
        return (LRESULT)s->bg;
    case WM_TIMER:
        if (s && s->mode == 0) DueDlgPreview(s);
        return 0;
    case WM_NOTIFY: {
        NMHDR* nh = (NMHDR*)lParam;
        if (nh && nh->idFrom == IDC_DUE_PICKER && nh->code == DTN_DATETIMECHANGE) DueDlgPreview(s);
        break;
    }
    case WM_COMMAND: {
        int id = LOWORD(wParam), code = HIWORD(wParam);
        if ((id == IDC_DUE_TAB_ABS || id == IDC_DUE_TAB_REL) && code == BN_CLICKED) {
            int nm = (id == IDC_DUE_TAB_ABS) ? 0 : 1;
            if (nm != s->mode) {
                long long now = NowEpoch();
                long long due = DueDlgCurrent(s);
                if (due <= now && !s->isStart) due = now + 60;
                s->mode = nm;
                if (nm == 0) PickerSet(s->picker, due); else RelSet(s, now, due);
                DueDlgShowMode(s);
                DueDlgPreview(s);
            }
            return 0;
        }
        if (id >= IDC_DUE_REL0 && id < IDC_DUE_REL0 + 5 && code == EN_CHANGE) { DueDlgPreview(s); return 0; }
        if (id == IDC_DUE_REPEAT) { DueDlgPreview(s); return 0; }
        if (id == IDOK) {
            long long now = NowEpoch();
            long long due = DueDlgCurrent(s);
            if (s->isStart && due < now) due = (s->mode == 1) ? now : due;
            if (due <= now && !s->isStart) {
                MessageBoxW(hwnd, L"请设一个将来的时刻。", L"DesktopTip", MB_OK | MB_ICONINFORMATION);
                return 0;
            }
            s->due = due;
            bool rep = DueDlgRepeatAllowed(s) && SendMessageW(s->repeatBox, BM_GETCHECK, 0, 0) == BST_CHECKED;
            s->repeat = rep ? (s->fixedRepeat > 0 ? s->fixedRepeat : due - now) : s->fixedRepeat;
            if (s->askName) {
                wchar_t buf[512] = { 0 };
                GetWindowTextW(s->nameEdit, buf, 512);
                s->name = TrimCopy(buf);
            }
            s->accepted = true;
            DestroyWindow(hwnd);
            return 0;
        }
        if (id == IDCANCEL) { DestroyWindow(hwnd); return 0; }
        break;
    }
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        KillTimer(hwnd, 1);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

static bool ShowDueDialog(HWND owner, DueDialogState& st)
{
    static bool registered = false;
    if (!registered) {
        WNDCLASSW wc = { 0 };
        wc.lpfnWndProc = DueDialogProc;
        wc.hInstance = GetModuleHandle(NULL);
        wc.lpszClassName = L"DesktopTipDueDialog";
        wc.hCursor = LoadCursor(NULL, IDC_ARROW);
        wc.hbrBackground = (HBRUSH)GetStockObject(WHITE_BRUSH);
        wc.hIcon = LoadIcon(GetModuleHandle(NULL), MAKEINTRESOURCE(IDI_DESKTOPTIP));
        RegisterClassW(&wc);
        registered = true;
    }
    HDC sdc = GetDC(NULL);
    st.k = GetDeviceCaps(sdc, LOGPIXELSY) / 96.0;
    ReleaseDC(NULL, sdc);
    if (st.k < 1.0) st.k = 1.0;
    st.font = CreateFontW(-(int)(14 * st.k), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Microsoft YaHei UI");
    st.fontBold = CreateFontW(-(int)(17 * st.k), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Microsoft YaHei UI");
    st.fontSmall = CreateFontW(-(int)(12.5 * st.k), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Microsoft YaHei UI");
    st.bg = (HBRUSH)GetStockObject(WHITE_BRUSH);

    int clientH = 18 + 26 + (st.sub.empty() ? 0 : 22) + 10 + (st.askName ? 62 : 0) + 44 + 42 + 30 + 44 + 32 + 20;
    RECT rc = { 0, 0, (LONG)(400 * st.k), (LONG)(clientH * st.k) };
    DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
    DWORD ex = WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_DLGMODALFRAME;
    AdjustWindowRectEx(&rc, style, FALSE, ex);
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    RECT wa;
    SystemParametersInfo(SPI_GETWORKAREA, 0, &wa, 0);
    int x = wa.left + ((wa.right - wa.left) - w) / 2;
    int y = wa.top + ((wa.bottom - wa.top) - h) / 2;

    HWND dlg = CreateWindowExW(ex, L"DesktopTipDueDialog", st.isStart ? L"开始时间" : (st.askName ? L"倒计时" : L"任务倒计时"),
        style, x, y, w, h, owner, NULL, GetModuleHandle(NULL), &st);
    if (dlg) {
        ShowWindow(dlg, SW_SHOW);
        SetForegroundWindow(dlg);
        if (owner) EnableWindow(owner, FALSE);
        MSG msg;
        BOOL gm = TRUE;
        while (IsWindow(dlg) && (gm = GetMessageW(&msg, NULL, 0, 0)) > 0) {
            if (!IsDialogMessageW(dlg, &msg)) {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
        }
        if (owner) EnableWindow(owner, TRUE);
        if (gm == 0) PostQuitMessage((int)msg.wParam);
    }
    DeleteObject(st.font);
    DeleteObject(st.fontBold);
    DeleteObject(st.fontSmall);
    return st.accepted;
}

// ── 输入一段时长（菜单里的「自定义时长…」）──
// 接受 30s / 2m / 1h30m / 1d，也接受中文单位：45秒、2分钟、1小时30分、1天；纯数字按分钟
static bool ParseDurationInput(const std::wstring& raw, long long& out)
{
    std::wstring t;
    for (wchar_t c : raw) {
        if (c == L' ' || c == L'\t' || c == 0x3000) continue;
        if (c >= L'０' && c <= L'９') c = (wchar_t)(L'0' + (c - L'０'));
        if (c >= L'A' && c <= L'Z') c = (wchar_t)(c - L'A' + L'a');
        t += c;
    }
    static const std::pair<const wchar_t*, const wchar_t*> subs[] = {
        { L"小时", L"h" }, { L"钟头", L"h" }, { L"分钟", L"m" }, { L"秒钟", L"s" }, { L"min", L"m" }, { L"sec", L"s" },
        { L"天", L"d" }, { L"时", L"h" }, { L"分", L"m" }, { L"秒", L"s" } };
    for (const auto& sb : subs) {
        size_t pos;
        while ((pos = t.find(sb.first)) != std::wstring::npos) t.replace(pos, wcslen(sb.first), sb.second);
    }
    if (t.empty()) return false;
    if (t.find_first_not_of(L"0123456789") == std::wstring::npos) t += L"m";
    return ParseSpanText(t, out);
}

struct SpanPromptState {
    std::wstring title, hint, initial;
    HWND edit = NULL;
    HFONT font = NULL, fontSmall = NULL;
    long long value = 0;
    bool accepted = false;
    double k = 1.0;
};

static LRESULT CALLBACK SpanPromptProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    SpanPromptState* s = (SpanPromptState*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg) {
    case WM_CREATE: {
        s = (SpanPromptState*)((CREATESTRUCTW*)lParam)->lpCreateParams;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)s);
        HINSTANCE hi = GetModuleHandle(NULL);
        double k = s->k;
        auto X = [k](int v) { return (int)(v * k + 0.5); };
        auto mk = [&](DWORD ex, const wchar_t* cls, const wchar_t* text, DWORD style, int x, int y, int w, int h, int id, HFONT f) {
            HWND c = CreateWindowExW(ex, cls, text, WS_CHILD | WS_VISIBLE | style, X(x), X(y), X(w), X(h),
                hwnd, (HMENU)(INT_PTR)id, hi, NULL);
            SendMessageW(c, WM_SETFONT, (WPARAM)f, TRUE);
            return c;
        };
        const int W = 360, P = 20;
        mk(0, L"STATIC", s->hint.c_str(), SS_NOPREFIX, P, 16, W - 2 * P, 40, 0, s->fontSmall);
        s->edit = mk(WS_EX_CLIENTEDGE, L"EDIT", s->initial.c_str(), WS_TABSTOP | ES_AUTOHSCROLL, P, 60, W - 2 * P, 28, 100, s->font);
        mk(0, L"BUTTON", L"确定", WS_TABSTOP | BS_DEFPUSHBUTTON, W - P - 2 * 88 - 10, 104, 88, 30, IDOK, s->font);
        mk(0, L"BUTTON", L"取消", WS_TABSTOP, W - P - 88, 104, 88, 30, IDCANCEL, s->font);
        SetFocus(s->edit);
        SendMessageW(s->edit, EM_SETSEL, 0, -1);
        return 0;
    }
    case WM_CTLCOLORSTATIC:
        SetBkMode((HDC)wParam, TRANSPARENT);
        SetTextColor((HDC)wParam, RGB(70, 76, 88));
        return (LRESULT)GetStockObject(WHITE_BRUSH);
    case WM_CTLCOLORBTN:
        return (LRESULT)GetStockObject(WHITE_BRUSH);
    case WM_COMMAND:
        if (LOWORD(wParam) == IDOK) {
            wchar_t buf[128] = { 0 };
            GetWindowTextW(s->edit, buf, 128);
            long long v = 0;
            if (!ParseDurationInput(buf, v)) {
                MessageBoxW(hwnd, L"没看懂这个时长。可以写 45秒、2分钟、1小时30分，或 90s、1h30m。", L"DesktopTip", MB_OK | MB_ICONINFORMATION);
                SetFocus(s->edit);
                return 0;
            }
            s->value = v;
            s->accepted = true;
            DestroyWindow(hwnd);
            return 0;
        }
        if (LOWORD(wParam) == IDCANCEL) { DestroyWindow(hwnd); return 0; }
        break;
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

static bool PromptSpanInput(HWND owner, const std::wstring& title, const std::wstring& hint, long long initial, long long& out)
{
    static bool registered = false;
    if (!registered) {
        WNDCLASSW wc = { 0 };
        wc.lpfnWndProc = SpanPromptProc;
        wc.hInstance = GetModuleHandle(NULL);
        wc.lpszClassName = L"DesktopTipSpanPrompt";
        wc.hCursor = LoadCursor(NULL, IDC_ARROW);
        wc.hbrBackground = (HBRUSH)GetStockObject(WHITE_BRUSH);
        wc.hIcon = LoadIcon(GetModuleHandle(NULL), MAKEINTRESOURCE(IDI_DESKTOPTIP));
        RegisterClassW(&wc);
        registered = true;
    }
    SpanPromptState st;
    st.title = title;
    st.hint = hint;
    st.initial = FormatSpanHuman(initial);
    HDC sdc = GetDC(NULL);
    st.k = (std::max)(1.0, GetDeviceCaps(sdc, LOGPIXELSY) / 96.0);
    ReleaseDC(NULL, sdc);
    st.font = CreateFontW(-(int)(14 * st.k), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Microsoft YaHei UI");
    st.fontSmall = CreateFontW(-(int)(12.5 * st.k), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Microsoft YaHei UI");
    RECT rc = { 0, 0, (LONG)(360 * st.k), (LONG)(150 * st.k) };
    DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
    DWORD ex = WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_DLGMODALFRAME;
    AdjustWindowRectEx(&rc, style, FALSE, ex);
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    RECT wa;
    SystemParametersInfo(SPI_GETWORKAREA, 0, &wa, 0);
    HWND dlg = CreateWindowExW(ex, L"DesktopTipSpanPrompt", title.c_str(), style,
        wa.left + ((wa.right - wa.left) - w) / 2, wa.top + ((wa.bottom - wa.top) - h) / 2, w, h,
        owner, NULL, GetModuleHandle(NULL), &st);
    if (dlg) {
        ShowWindow(dlg, SW_SHOW);
        SetForegroundWindow(dlg);
        if (owner) EnableWindow(owner, FALSE);
        MSG msg;
        BOOL gm = TRUE;
        while (IsWindow(dlg) && (gm = GetMessageW(&msg, NULL, 0, 0)) > 0) {
            if (!IsDialogMessageW(dlg, &msg)) {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
        }
        if (owner) EnableWindow(owner, TRUE);
        if (gm == 0) PostQuitMessage((int)msg.wParam);
    }
    DeleteObject(st.font);
    DeleteObject(st.fontSmall);
    if (st.accepted) out = st.value;
    return st.accepted;
}

// 为任务 / 独立倒计时设定截止时间（对话框）
static void PromptItemDue(HWND hwnd, int hint, const std::wstring& key)
{
    std::vector<std::wstring> lines;
    if (!ReadTodoFileLinesW(lines)) return;
    int idx = FindItemLine(lines, hint, key);
    if (idx < 0) return;
    LineInfo L = ParseLine(lines[(size_t)idx]);
    long long now = NowEpoch();

    DueDialogState st;
    bool isCd = (L.kind == LK_COUNTDOWN);
    st.heading = isCd ? L"修改倒计时" : (L.hasDue ? L"修改截止时间" : L"设置截止时间");
    if (!isCd) st.sub = ProcessPlaceholdersW(TrimCopy(L.text));
    st.askName = isCd;
    st.name = L.text;
    st.due = (L.hasDue && L.due > now) ? L.due : now + 25 * 60;
    st.fixedRepeat = L.repeat;
    st.repeatChecked = L.repeat > 0;
    st.mode = g_dueInputMode;
    if (!ShowDueDialog(hwnd, st)) return;
    g_dueInputMode = st.mode;

    std::wstring newKey = key;
    bool ok = EditItemLine(idx, key, [&](LineInfo& E) {
        if (E.kind != LK_TODO && E.kind != LK_COUNTDOWN) return true;
        if (E.kind == LK_COUNTDOWN) E.text = st.name;
        E.hasDue = true;
        E.due = st.due;
        E.repeat = st.repeat;
        E.cd = (st.mode == 1);   // 「剩余时长」页设定的是倒计时；「截止时间」页设定的是固定日期
        newKey = ItemKey(E);
        return true;
    });
    if (ok) NoteDueSet(newKey, st.due);
    if (g_alertActive && g_alertTaskKey == key) StopCardAlert(hwnd);
    confWrite();
}

// 新建独立倒计时（不挂在任务上），同样写进 TODO 文件
static void PromptNewCountdown(HWND hwnd)
{
    DueDialogState st;
    st.heading = L"新建倒计时";
    st.sub = L"会以「! 名称 @截止时间」的形式写进 TODO 文件";
    st.askName = true;
    st.due = NowEpoch() + 10 * 60;
    st.repeatChecked = g_countdownRepeatEnabled;
    st.mode = g_dueInputMode;
    if (!ShowDueDialog(hwnd, st)) return;
    g_dueInputMode = st.mode;
    g_countdownRepeatEnabled = st.repeat > 0;
    if (InsertCountdownLine(st.name, st.due, st.repeat)) {
        NoteDueSet(KEY_CD_PREFIX + st.name, st.due);
    } else {
        MessageBoxW(hwnd, L"无法写入 TODO 文件。", L"DesktopTip", MB_OK | MB_ICONWARNING);
    }
    confWrite();
}

static const long long kEveryPresets[] = { 15 * 60, 30 * 60, 3600, 2 * 3600, 4 * 3600, 86400 };
static const int kEveryPresetCount = 6;

// 周期提醒的时刻改过（开始时间 / 间隔）：当前已到的那个周期点不当作新的提醒
static void MarkEveryChanged(const std::wstring& key)
{
    std::vector<std::wstring> lines;
    if (!ReadTodoFileLinesW(lines)) return;
    int idx = FindItemLine(lines, -1, key);
    if (idx >= 0) g_lastPing[key] = EveryLastPoint(ParseLine(lines[(size_t)idx]), NowEpoch());
}

// 设置 / 关闭周期提醒（_EVERY=）。周期提醒必须有开始时间：还没有的，开始时间设为现在（取整到分钟）
static bool SetItemEvery(int hint, const std::wstring& key, long long every)
{
    bool ok = EditItemLine(hint, key, [&](LineInfo& L) {
        if (L.kind != LK_TODO) return true;
        L.repeat = every > 0 ? every : 0;
        if (every > 0 && !L.hasStart) { L.hasStart = true; L.start = NowEpoch() / 60 * 60; }
        if (every <= 0) { L.paused = false; L.pauseLeft = 0; }
        return true;
    });
    if (ok) MarkEveryChanged(key);
    return ok;
}

// 设定 / 修改开始时间（对话框）；可以是过去的时刻
static void PromptItemStart(HWND hwnd, int hint, const std::wstring& key)
{
    std::vector<std::wstring> lines;
    if (!ReadTodoFileLinesW(lines)) return;
    int idx = FindItemLine(lines, hint, key);
    if (idx < 0) return;
    LineInfo L = ParseLine(lines[(size_t)idx]);
    DueDialogState st;
    st.isStart = true;
    st.heading = L.hasStart ? L"修改开始时间" : L"设置开始时间";
    st.sub = ProcessPlaceholdersW(TrimCopy(L.text));
    st.due = L.hasStart ? L.start : NowEpoch() / 60 * 60;
    st.mode = 0;
    if (!ShowDueDialog(hwnd, st)) return;
    if (EditItemLine(idx, key, [&](LineInfo& E) {
        if (E.kind != LK_TODO && E.kind != LK_COUNTDOWN) return true;
        E.hasStart = true;
        E.start = st.due;
        return true;
    })) MarkEveryChanged(key);
}

// 清除开始时间：周期提醒必须有开始时间，一并关闭
static bool ClearItemStart(int hint, const std::wstring& key)
{
    return EditItemLine(hint, key, [&](LineInfo& L) {
        if (L.kind != LK_TODO && L.kind != LK_COUNTDOWN) return true;
        if (L.repeat > 0) { L.paused = false; L.pauseLeft = 0; }   // 周期提醒的暂停一并去掉；倒计时的暂停保留
        L.hasStart = false; L.start = 0; L.repeat = 0;
        if (!L.hasDue) L.showDate = false;
        return true;
    });
}

static void HandleItemCommand(HWND hwnd, int id)
{
    std::wstring key = g_menuTaskKey;
    int hint = g_menuHint;
    if (key.empty()) return;
    bool stopAlert = false;
    if (id >= ID_TASK_CD_FIRST && id < ID_TASK_CD_FIRST + kTaskPresetCount) {
        SetItemDue(hint, key, NowEpoch() + (long long)kTaskPresetMinutes[id - ID_TASK_CD_FIRST] * 60, -1, 1);
        stopAlert = true;
    } else if (id == ID_TASK_DUE_PAUSE) {   // 暂停（记下剩余时长）/ 继续：周期提醒或倒计时
        std::vector<std::wstring> lines;
        int idx = ReadTodoFileLinesW(lines) ? FindItemLine(lines, hint, key) : -1;
        if (idx >= 0) {
            if (ParseLine(lines[(size_t)idx]).paused) ResumeItem(idx, key);
            else PauseItem(idx, key, true);
            stopAlert = true;
        }
    } else if (id == ID_TASK_START_SET) {
        PromptItemStart(hwnd, hint, key);
    } else if (id == ID_TASK_START_CLEAR) {
        ClearItemStart(hint, key);
    } else if (id == ID_TASK_DUE_SET) {
        PromptItemDue(hwnd, hint, key);
    } else if (id == ID_TASK_DUE_CLEAR) {
        ClearItemDue(hint, key);
        stopAlert = true;
    } else if (id == ID_TASK_DUE_DISPLAY) {
        ToggleItemDueDisplay(hint, key);
    } else if (id >= ID_TASK_EVERY_FIRST && id < ID_TASK_EVERY_FIRST + kEveryPresetCount) {
        SetItemEvery(hint, key, kEveryPresets[id - ID_TASK_EVERY_FIRST]);
    } else if (id == ID_TASK_EVERY_OFF) {
        SetItemEvery(hint, key, 0);
    } else if (id == ID_TASK_STOPWATCH) {
        StartTaskStopwatch(key);
    } else if (id == ID_TASK_PAUSE) {
        ToggleTaskTimerPause(key);
    } else if (id == ID_TASK_RESTART) {
        RestartTaskTimer(key);
    } else if (id == ID_TASK_REMOVE) {
        RemoveTaskTimer(key);
    } else if (id == ID_ITEM_HIDE) {
        SnapshotRowsForSettle();
        ToggleItemHidden(hint, key);
        SetAnimTimer(hwnd);
    } else if (id == ID_GROUP_FOLD) {
        SnapshotRowsForSettle();
        ToggleGroupFold(hint, key);
        SetAnimTimer(hwnd);
    } else if (id == ID_ITEM_SHOW) {
        SnapshotRowsForSettle();
        ToggleItemShow(hint, key);
        SetAnimTimer(hwnd);
    } else if (id == ID_CD_DELETE || id == ID_TASK_DELETE) {
        DeleteItem(hint, key);
        stopAlert = true;
    }
    if (stopAlert && g_alertActive && g_alertTaskKey == key) StopCardAlert(hwnd);
    RenderTip(hwnd);
}

// 右键菜单的消息处理
// ============================================================================
//  设置面板：现代化滑动条控制台（字号 / 行距 / 卡片透明度）
//  拖动滑块实时驱动 RenderTip —— 丝滑无级调节。
// ============================================================================
#define IDC_SL_FONT     3001
#define IDC_SL_SPACE    3002
#define IDC_SL_OPACITY  3003
#define IDC_BTN_TXTCOL  3011
#define IDC_BTN_CARDCOL 3012

#define SP_W    380
#define SP_H    392
#define SP_PAD  28
#define SP_TITLE 60

static HWND   g_hSettings  = NULL;
static HFONT  g_uiTitle    = NULL;
static HFONT  g_uiLabel    = NULL;
static HFONT  g_uiValue    = NULL;
static HBRUSH g_panelBrush = NULL;

void confWrite();
void RenderTip(HWND);
void ShowSettingsPanel(HWND);
void ChooseTextColor(HWND);
void ChooseCardColor(HWND);
void ChooseFontFamily(HWND);

struct SliderRow { const wchar_t* caption; int ctrlId; int y; };
static void SP_Rows(SliderRow rows[3]) {
    rows[0] = { L"字号",       IDC_SL_FONT,    SP_TITLE + 26 };
    rows[1] = { L"行距",         IDC_SL_SPACE,   SP_TITLE + 104 };
    rows[2] = { L"卡片不透明度",   IDC_SL_OPACITY, SP_TITLE + 182 };
}

static LRESULT CALLBACK SettingsProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE: {
        g_panelBrush = CreateSolidBrush(RGB(26, 31, 42));
        g_uiTitle = CreateFontW(-21, 0,0,0, FW_SEMIBOLD, 0,0,0, DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0, L"Microsoft YaHei UI");
        g_uiLabel = CreateFontW(-15, 0,0,0, FW_NORMAL,   0,0,0, DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0, L"Microsoft YaHei UI");
        g_uiValue = CreateFontW(-17, 0,0,0, FW_SEMIBOLD, 0,0,0, DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0, L"Microsoft YaHei UI");

        SliderRow rows[3]; SP_Rows(rows);
        int sx = SP_PAD, sw = SP_W - SP_PAD*2;
        int lo[3] = {10, 0, 0}, hi[3] = {60, 90, 255};
        int vals[3] = { fontHeight, lineHeight, g_bgAlpha };
        for (int i=0;i<3;i++) {
            HWND tb = CreateWindowExW(0, TRACKBAR_CLASSW, L"",
                WS_CHILD|WS_VISIBLE|TBS_HORZ|TBS_NOTICKS,
                sx, rows[i].y + 28, sw, 32, hwnd, (HMENU)(INT_PTR)rows[i].ctrlId, GetModuleHandle(NULL), NULL);
            SendMessageW(tb, TBM_SETRANGE, TRUE, MAKELONG(lo[i], hi[i]));
            int v = vals[i]; if (v<lo[i]) v=lo[i]; if (v>hi[i]) v=hi[i];
            SendMessageW(tb, TBM_SETPOS, TRUE, v);
            SendMessageW(tb, TBM_SETPAGESIZE, 0, 4);
        }
        int by = SP_TITLE + 264, bw = (sw - 16) / 2;
        CreateWindowExW(0, L"BUTTON", L"", WS_CHILD|WS_VISIBLE|BS_OWNERDRAW,
            sx, by, bw, 44, hwnd, (HMENU)(INT_PTR)IDC_BTN_TXTCOL, GetModuleHandle(NULL), NULL);
        CreateWindowExW(0, L"BUTTON", L"", WS_CHILD|WS_VISIBLE|BS_OWNERDRAW,
            sx+bw+16, by, bw, 44, hwnd, (HMENU)(INT_PTR)IDC_BTN_CARDCOL, GetModuleHandle(NULL), NULL);
        return 0;
    }
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN: {
        HDC dc = (HDC)wParam; SetBkMode(dc, TRANSPARENT); SetTextColor(dc, RGB(230,233,240));
        return (LRESULT)g_panelBrush;
    }
    case WM_HSCROLL: {
        HWND tb = (HWND)lParam; if (!tb) break;
        int id = GetDlgCtrlID(tb);
        int pos = (int)SendMessageW(tb, TBM_GETPOS, 0, 0);
        if (id == IDC_SL_FONT)         fontHeight = pos;
        else if (id == IDC_SL_SPACE)   lineHeight = pos;
        else if (id == IDC_SL_OPACITY) g_bgAlpha  = pos;
        RenderTip(::hWnd);
        InvalidateRect(hwnd, NULL, FALSE);
        int code = LOWORD(wParam);
        if (code == TB_ENDTRACK || code == SB_ENDSCROLL) confWrite();
        return 0;
    }
    case WM_DRAWITEM: {
        DRAWITEMSTRUCT* d = (DRAWITEMSTRUCT*)lParam;
        bool isTxt = (d->CtlID == IDC_BTN_TXTCOL);
        COLORREF swatch = isTxt ? g_textColor : g_bgColor;
        RECT r = d->rcItem;
        FillRect(d->hDC, &r, g_panelBrush);
        HBRUSH fill = CreateSolidBrush(RGB(36,42,55));
        HPEN pen = CreatePen(PS_SOLID, 1, (d->itemState & ODS_SELECTED) ? RGB(118,128,146) : RGB(58,66,82));
        HGDIOBJ ob = SelectObject(d->hDC, fill), op = SelectObject(d->hDC, pen);
        RoundRect(d->hDC, r.left, r.top, r.right, r.bottom, 12, 12);
        HBRUSH swb = CreateSolidBrush(swatch);
        HPEN swp = CreatePen(PS_SOLID, 1, RGB(86,94,110));
        SelectObject(d->hDC, swb); SelectObject(d->hDC, swp);
        RoundRect(d->hDC, r.left+13, r.top+12, r.left+13+20, r.top+12+20, 6, 6);
        SetBkMode(d->hDC, TRANSPARENT); SetTextColor(d->hDC, RGB(230,233,240));
        HGDIOBJ of = SelectObject(d->hDC, g_uiLabel);
        RECT tr = { r.left+45, r.top, r.right-8, r.bottom };
        DrawTextW(d->hDC, isTxt ? L"文字颜色" : L"卡片颜色", -1, &tr, DT_LEFT|DT_VCENTER|DT_SINGLELINE);
        SelectObject(d->hDC, of); SelectObject(d->hDC, ob); SelectObject(d->hDC, op);
        DeleteObject(fill); DeleteObject(pen); DeleteObject(swb); DeleteObject(swp);
        return TRUE;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(hwnd, &ps);
        RECT rc; GetClientRect(hwnd, &rc);
        FillRect(dc, &rc, g_panelBrush);
        HPEN bp = CreatePen(PS_SOLID, 1, RGB(56,64,80));
        HGDIOBJ ob = SelectObject(dc, bp), obr = SelectObject(dc, GetStockObject(NULL_BRUSH));
        RoundRect(dc, rc.left, rc.top, rc.right-1, rc.bottom-1, 18, 18);
        SelectObject(dc, obr); SelectObject(dc, ob); DeleteObject(bp);
        SetBkMode(dc, TRANSPARENT);
        SelectObject(dc, g_uiTitle); SetTextColor(dc, RGB(244,245,248));
        TextOutW(dc, SP_PAD, 19, L"外观", 2);
        SetTextColor(dc, RGB(150,158,172));
        RECT xr = { SP_W-48, 15, SP_W-18, 45 };
        DrawTextW(dc, L"\u2715", -1, &xr, DT_CENTER|DT_VCENTER|DT_SINGLELINE);
        HPEN lp = CreatePen(PS_SOLID, 1, RGB(44,51,66));
        HGDIOBJ ol = SelectObject(dc, lp);
        MoveToEx(dc, SP_PAD, SP_TITLE-1, NULL); LineTo(dc, SP_W-SP_PAD, SP_TITLE-1);
        SelectObject(dc, ol); DeleteObject(lp);
        SliderRow rows[3]; SP_Rows(rows);
        int sx = SP_PAD, sw = SP_W - SP_PAD*2;
        int vals[3] = { fontHeight, lineHeight, (int)((long)g_bgAlpha*100/255) };
        const wchar_t* unit[3] = { L" px", L" px", L"%" };
        wchar_t buf[40];
        for (int i=0;i<3;i++) {
            SelectObject(dc, g_uiLabel); SetTextColor(dc, RGB(150,158,172));
            TextOutW(dc, sx, rows[i].y, rows[i].caption, (int)wcslen(rows[i].caption));
            SelectObject(dc, g_uiValue); SetTextColor(dc, RGB(232,176,150));
            swprintf(buf, 40, L"%d%s", vals[i], unit[i]);
            RECT vr = { sx, rows[i].y-2, sx+sw, rows[i].y+24 };
            DrawTextW(dc, buf, -1, &vr, DT_RIGHT|DT_TOP|DT_SINGLELINE);
        }
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_NCHITTEST: {
        int x = (short)LOWORD(lParam), y = (short)HIWORD(lParam);
        POINT p = { x, y }; ScreenToClient(hwnd, &p);
        if (p.y < SP_TITLE && p.x < SP_W-52) return HTCAPTION;
        return HTCLIENT;
    }
    case WM_LBUTTONDOWN: {
        int x = (short)LOWORD(lParam), y = (short)HIWORD(lParam);
        if (x >= SP_W-50 && x <= SP_W-14 && y >= 12 && y <= 48) { DestroyWindow(hwnd); return 0; }
        break;
    }
    case WM_COMMAND: {
        int id = LOWORD(wParam);
        if (id == IDC_BTN_TXTCOL)  { ChooseTextColor(::hWnd); InvalidateRect(hwnd, NULL, FALSE); }
        else if (id == IDC_BTN_CARDCOL) { ChooseCardColor(::hWnd); InvalidateRect(hwnd, NULL, FALSE); }
        return 0;
    }
    case WM_DESTROY:
        if (g_panelBrush) { DeleteObject(g_panelBrush); g_panelBrush = NULL; }
        if (g_uiTitle)    { DeleteObject(g_uiTitle);    g_uiTitle = NULL; }
        if (g_uiLabel)    { DeleteObject(g_uiLabel);    g_uiLabel = NULL; }
        if (g_uiValue)    { DeleteObject(g_uiValue);    g_uiValue = NULL; }
        g_hSettings = NULL;
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

void ShowSettingsPanel(HWND owner) {
    static bool reg = false;
    if (!reg) {
        WNDCLASSW wc = { 0 };
        wc.lpfnWndProc = SettingsProc;
        wc.hInstance = GetModuleHandle(NULL);
        wc.lpszClassName = L"DesktopTipSettings";
        wc.hCursor = LoadCursor(NULL, IDC_ARROW);
        wc.hbrBackground = NULL;
        RegisterClassW(&wc);
        reg = true;
    }
    if (g_hSettings && IsWindow(g_hSettings)) {
        SetForegroundWindow(g_hSettings);
        return;
    }
    RECT wa; SystemParametersInfo(SPI_GETWORKAREA, 0, &wa, 0);
    POINT anchor = g_hasLastContextMenuPt ? g_lastContextMenuPt : POINT{ wa.right - SP_W - 24, wa.bottom - SP_H - 24 };
    int px = anchor.x;
    int py = anchor.y;
    if (px + SP_W > wa.right) px = wa.right - SP_W;
    if (py + SP_H > wa.bottom) py = wa.bottom - SP_H;
    if (px < wa.left) px = wa.left;
    if (py < wa.top) py = wa.top;
    g_hSettings = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST,
        L"DesktopTipSettings", L"DesktopTip 设置",
        WS_POPUP | WS_VISIBLE | WS_CLIPCHILDREN,
        px, py, SP_W, SP_H, NULL, NULL, GetModuleHandle(NULL), NULL);
    HRGN rgn = CreateRoundRectRgn(0, 0, SP_W+1, SP_H+1, 20, 20);
    SetWindowRgn(g_hSettings, rgn, TRUE);
    SetForegroundWindow(g_hSettings);
}

void ShowContextMenu(HWND hwnd, bool fromCard = false) {
    POINT pt;
    GetCursorPos(&pt);
    g_lastContextMenuPt = pt;
    g_hasLastContextMenuPt = true;

    HMENU hMenu = CreatePopupMenu();

    // 两套菜单：在条目上右键 → 只显示围绕该条目的操作；空白处 / 托盘 → 软件本身的操作
    g_menuTaskKey.clear();
    g_menuHint = -1;
    bool onItem = false;
    if (fromCard) {
        POINT cp = pt;
        ScreenToClient(hwnd, &cp);
        for (const auto& row : g_rowHitRects) {
            if (!PtInRect(&row.rc, cp)) continue;
            g_menuTaskKey = row.key;
            g_menuHint = row.sourceIndex;
            LineInfo L;
            {
                std::vector<std::wstring> lines;
                if (ReadTodoFileLinesW(lines)) {
                    int idx = FindItemLine(lines, row.sourceIndex, row.key);
                    if (idx >= 0) { L = ParseLine(lines[(size_t)idx]); g_menuHint = idx; }
                }
            }
            std::wstring name = Ellipsize(ProcessPlaceholdersW(KeyDisplayName(row.key)), 18);
            if (name.empty()) name = IsGroupKey(row.key) ? L"未命名分组" : L"倒计时";
            AppendMenuW(hMenu, MF_STRING | MF_GRAYED, 0, name.c_str());

            if (IsGroupKey(row.key)) {
                AppendMenuW(hMenu, MF_STRING, ID_GROUP_FOLD, L.fold ? L"展开分组" : L"折叠分组");
                AppendMenuW(hMenu, MF_STRING, ID_ITEM_HIDE, L.hide ? L"取消隐藏分组" : L"隐藏分组");
            } else {
                bool isCd = IsCountdownKey(row.key);
                HMENU hQuick = CreatePopupMenu();
                for (int i = 0; i < kTaskPresetCount; ++i) {
                    wchar_t buf[48];
                    if (kTaskPresetMinutes[i] % 60 == 0) swprintf(buf, 48, L"%d 小时后", kTaskPresetMinutes[i] / 60);
                    else swprintf(buf, 48, L"%d 分钟后", kTaskPresetMinutes[i]);
                    AppendMenuW(hQuick, MF_STRING, ID_TASK_CD_FIRST + i, buf);
                }
                // ① 时间 ▸：截止时间 / 倒计时的设置、快速设定、取消；开始时间与周期提醒（暂停只停周期提醒）
                // 暂停：周期提醒 / 倒计时都可以；手动暂停记下剩余时长（_PAUSE=…），继续时接着计
                std::wstring pauseLabel;
                long long nowM = NowEpoch();
                if (L.repeat > 0) {
                    pauseLabel = L.paused ? (L.pauseLeft > 0 ? L"继续周期提醒（" + FormatRemain(L.pauseLeft) + L"后提醒）" : std::wstring(L"继续周期提醒"))
                                          : std::wstring(L"暂停周期提醒");
                } else if (IsCountdownLike(L)) {
                    if (L.paused) pauseLabel = L.pauseLeft > 0 ? L"继续倒计时（剩 " + FormatRemain(L.pauseLeft) + L"）" : std::wstring(L"继续（再计一轮）");
                    else if (L.due > nowM) pauseLabel = L"暂停倒计时";
                }
                HMENU hTime = CreatePopupMenu();
                const wchar_t* timeTitle;
                if (isCd) {
                    timeTitle = L"倒计时";
                    AppendMenuW(hTime, MF_STRING, ID_TASK_DUE_SET, L"修改倒计时…");
                    AppendMenuW(hTime, MF_POPUP, (UINT_PTR)hQuick, L"快速设定");
                    if (!pauseLabel.empty()) AppendMenuW(hTime, MF_STRING, ID_TASK_DUE_PAUSE, pauseLabel.c_str());
                    // 有开始时间的倒计时：到点后 20 秒不操作自动再计一轮（开始 → 截止的时长）
                    AppendMenuW(hTime, MF_SEPARATOR, 0, NULL);
                    std::wstring cdStart = L.hasStart ? L"修改开始时间（" + FormatDueShort(L.start) + L"）…" : L"设置开始时间（到点后自动循环）…";
                    AppendMenuW(hTime, MF_STRING, ID_TASK_START_SET, cdStart.c_str());
                    if (L.hasStart) AppendMenuW(hTime, MF_STRING, ID_TASK_START_CLEAR, L"清除开始时间（不再循环）");
                    if (!pauseLabel.empty()) AppendMenuW(hTime, MF_STRING, ID_TASK_DUE_PAUSE, pauseLabel.c_str());
                    if (L.hasDue) {
                        AppendMenuW(hTime, MF_SEPARATOR, 0, NULL);
                        AppendMenuW(hTime, MF_STRING, ID_TASK_DUE_DISPLAY, L.showDate ? L"显示为剩余时间" : L"显示为截止日期");
                    }
                } else {
                    bool isCountdown = L.hasDue && L.cd;
                    timeTitle = isCountdown ? L"倒计时" : (L.hasDue || !L.hasStart ? L"截止时间" : L"开始 / 周期提醒");
                    AppendMenuW(hTime, MF_STRING, ID_TASK_DUE_SET,
                        !L.hasDue ? L"设置截止时间…" : (isCountdown ? L"修改倒计时…" : L"修改截止时间…"));
                    AppendMenuW(hTime, MF_POPUP, (UINT_PTR)hQuick, L"快速倒计时");
                    if (L.hasDue) AppendMenuW(hTime, MF_STRING, ID_TASK_DUE_CLEAR, isCountdown ? L"取消倒计时" : L"取消截止日期");
                    if (!pauseLabel.empty() && L.repeat <= 0) AppendMenuW(hTime, MF_STRING, ID_TASK_DUE_PAUSE, pauseLabel.c_str());
                    AppendMenuW(hTime, MF_SEPARATOR, 0, NULL);
                    std::wstring startLabel = L.hasStart ? L"修改开始时间（" + FormatDueShort(L.start) + L"）…" : L"设置开始时间…";
                    AppendMenuW(hTime, MF_STRING, ID_TASK_START_SET, startLabel.c_str());
                    HMENU hEvery = CreatePopupMenu();   // 周期提醒：从开始时间起循环（没有开始时间的从现在开始）
                    for (int i = 0; i < kEveryPresetCount; ++i) {
                        std::wstring t = L"每 " + FormatSpanHuman(kEveryPresets[i]);
                        AppendMenuW(hEvery, MF_STRING | (L.repeat == kEveryPresets[i] ? MF_CHECKED : 0), ID_TASK_EVERY_FIRST + i, t.c_str());
                    }
                    if (L.repeat > 0) {
                        AppendMenuW(hEvery, MF_SEPARATOR, 0, NULL);
                        AppendMenuW(hEvery, MF_STRING, ID_TASK_EVERY_OFF, L"关闭周期提醒");
                    }
                    std::wstring et = L.repeat > 0 ? L"周期提醒（每 " + FormatSpanHuman(L.repeat) + (L.paused ? L"，已暂停）" : L"）") : L"周期提醒";
                    AppendMenuW(hTime, MF_POPUP, (UINT_PTR)hEvery, et.c_str());
                    if (!pauseLabel.empty() && L.repeat > 0) AppendMenuW(hTime, MF_STRING, ID_TASK_DUE_PAUSE, pauseLabel.c_str());
                    if (L.hasStart) AppendMenuW(hTime, MF_STRING, ID_TASK_START_CLEAR, L.repeat > 0 ? L"清除开始时间（并关闭周期提醒）" : L"清除开始时间");
                    if (L.hasDue || L.repeat > 0) {
                        AppendMenuW(hTime, MF_SEPARATOR, 0, NULL);
                        AppendMenuW(hTime, MF_STRING, ID_TASK_DUE_DISPLAY, L.showDate ? L"显示为剩余时间" : L"显示为日期");
                    }
                }
                AppendMenuW(hMenu, MF_POPUP, (UINT_PTR)hTime, timeTitle);
                // ② 正计时 ▸
                if (!isCd) {
                    HMENU hSw = CreatePopupMenu();
                    const wchar_t* swTitle = L"正计时";
                    if (TaskTimer* t = FindTaskTimer(row.key)) {
                        swTitle = t->start > 0 ? L"正计时（计时中）" : L"正计时（已暂停）";
                        AppendMenuW(hSw, MF_STRING, ID_TASK_PAUSE, t->start > 0 ? L"暂停" : L"继续");
                        AppendMenuW(hSw, MF_STRING, ID_TASK_RESTART, L"重新开始");
                        AppendMenuW(hSw, MF_SEPARATOR, 0, NULL);
                        AppendMenuW(hSw, MF_STRING, ID_TASK_REMOVE, L"移除正计时");
                    } else {
                        AppendMenuW(hSw, MF_STRING, ID_TASK_STOPWATCH, L"开始正计时");
                    }
                    AppendMenuW(hMenu, MF_POPUP, (UINT_PTR)hSw, swTitle);
                }
                // ③ 可见性 ▸
                {
                    HMENU hVis = CreatePopupMenu();
                    AppendMenuW(hVis, MF_STRING, ID_ITEM_HIDE, L.hide ? L"取消隐藏" : L"隐藏");
                    AppendMenuW(hVis, MF_STRING | (L.show ? MF_CHECKED : MF_UNCHECKED), ID_ITEM_SHOW, L"分组折叠 / 隐藏时仍显示");
                    AppendMenuW(hMenu, MF_POPUP, (UINT_PTR)hVis, L.hide ? L"可见性（已隐藏）" : L"可见性");
                }
                // ④ 删除放最后，和其它操作隔开
                AppendMenuW(hMenu, MF_SEPARATOR, 0, NULL);
                AppendMenuW(hMenu, MF_STRING, isCd ? ID_CD_DELETE : ID_TASK_DELETE, isCd ? L"删除倒计时" : L"删除任务");
            }
            onItem = true;
            break;
        }
    }

    if (onItem) {
        // 条目菜单只围绕条目本身；正在响铃时顺手给一个停止入口
        if (g_alertActive) {
            AppendMenuW(hMenu, MF_SEPARATOR, 0, NULL);
            AppendMenuW(hMenu, MF_STRING, ID_REMINDER_CANCEL, L"停止提醒");
        }
    } else {
    // ═══ 软件菜单：空白处 / 托盘右键 ═══
    // ── 常用
    AppendMenuW(hMenu, MF_STRING, ID_NEW_COUNTDOWN, L"新建倒计时…");
    if (g_alertActive) AppendMenuW(hMenu, MF_STRING, ID_REMINDER_CANCEL, L"停止提醒");
    AppendMenuW(hMenu, MF_STRING, ID_TRAY_EDIT, L"编辑 TODO");

    // ── 设置：显示方式 / 列表 / 外观 / 同步 / TODO 文件
    AppendMenuW(hMenu, MF_SEPARATOR, 0, NULL);
    HMENU hModeMenu = CreatePopupMenu();
    AppendMenuW(hModeMenu, MF_STRING | (g_displayMode == 2 ? MF_CHECKED : MF_UNCHECKED), ID_MODE_SMART, L"智能浮现");
    AppendMenuW(hModeMenu, MF_STRING | (g_displayMode == 0 ? MF_CHECKED : MF_UNCHECKED), ID_MODE_DESKTOP, L"附着桌面");
    AppendMenuW(hModeMenu, MF_STRING | (g_displayMode == 1 ? MF_CHECKED : MF_UNCHECKED), ID_MODE_TOPMOST, L"始终置顶");
    AppendMenuW(hModeMenu, MF_SEPARATOR, 0, NULL);
    {
        UINT dis = g_displayMode == 2 ? 0 : MF_GRAYED;
        // 预设 → 自定义时长… → 分隔 → 关闭；当前值不是预设时勾在「自定义（…）」上
        HMENU hLead = CreatePopupMenu();
        bool leadPreset = false;
        for (int i = 0; i < 4; ++i) {
            bool on = g_surfaceLeadSec == kSurfaceLeadOpts[i];
            leadPreset |= on;
            std::wstring t = L"提前 " + FormatSpanHuman(kSurfaceLeadOpts[i]);
            AppendMenuW(hLead, MF_STRING | (on ? MF_CHECKED : 0), ID_SURFACE_LEAD_FIRST + i, t.c_str());
        }
        bool leadCustom = !leadPreset && g_surfaceLeadSec > 0;
        AppendMenuW(hLead, MF_STRING | (leadCustom ? MF_CHECKED : 0), ID_SURFACE_LEAD_CUSTOM,
            leadCustom ? (L"自定义（提前 " + FormatSpanHuman(g_surfaceLeadSec) + L"）…").c_str() : L"自定义时长…");
        AppendMenuW(hLead, MF_SEPARATOR, 0, NULL);
        AppendMenuW(hLead, MF_STRING | (g_surfaceLeadSec == 0 ? MF_CHECKED : 0), ID_SURFACE_LEAD_FIRST + 4, L"关闭");
        AppendMenuW(hModeMenu, MF_POPUP | dis, (UINT_PTR)hLead, L"临近截止时浮现");
        HMENU hEvery = CreatePopupMenu();
        bool everyPreset = false;
        for (int i = 0; i < 3; ++i) {
            bool on = g_surfaceEverySec == kSurfaceEveryOpts[i];
            everyPreset |= on;
            std::wstring t = L"每 " + FormatSpanHuman(kSurfaceEveryOpts[i]);
            AppendMenuW(hEvery, MF_STRING | (on ? MF_CHECKED : 0), ID_SURFACE_EVERY_FIRST + i, t.c_str());
        }
        bool everyCustom = !everyPreset && g_surfaceEverySec > 0;
        AppendMenuW(hEvery, MF_STRING | (everyCustom ? MF_CHECKED : 0), ID_SURFACE_EVERY_CUSTOM,
            everyCustom ? (L"自定义（每 " + FormatSpanHuman(g_surfaceEverySec) + L"）…").c_str() : L"自定义时长…");
        AppendMenuW(hEvery, MF_SEPARATOR, 0, NULL);
        AppendMenuW(hEvery, MF_STRING | (g_surfaceEverySec == 0 ? MF_CHECKED : 0), ID_SURFACE_EVERY_FIRST + 3, L"关闭");
        AppendMenuW(hModeMenu, MF_POPUP | dis, (UINT_PTR)hEvery, L"定时轻浮现");
    }
    AppendMenuW(hModeMenu, MF_STRING | (g_hoverHideEnabled ? MF_CHECKED : MF_UNCHECKED) | (g_displayMode == 1 ? 0 : MF_GRAYED),
        ID_HOVER_HIDE, L"置顶时悬停隐藏（按住 Ctrl 可操作）");
    {
        HMENU hDelayMenu = CreatePopupMenu();
        bool on = g_hoverHideEnabled && g_displayMode == 1;
        for (int i = 0; i < (int)(sizeof(kHoverDelayPresetsMs) / sizeof(kHoverDelayPresetsMs[0])); ++i) {
            int ms = kHoverDelayPresetsMs[i];
            wchar_t label[64];
            if (ms == 0) wcscpy_s(label, L"立即");
            else swprintf_s(label, L"%g 秒", ms / 1000.0);
            AppendMenuW(hDelayMenu, MF_STRING | (g_hoverHideDelayMs == ms ? MF_CHECKED : MF_UNCHECKED), ID_HOVER_DELAY_FIRST + i, label);
        }
        AppendMenuW(hModeMenu, MF_POPUP | (on ? 0 : MF_GRAYED), (UINT_PTR)hDelayMenu, L"悬停多久后隐藏");
    }
    AppendMenuW(hMenu, MF_POPUP, (UINT_PTR)hModeMenu, L"显示方式");
    HMENU hList = CreatePopupMenu();
    AppendMenuW(hList, MF_STRING | (g_showHidden ? MF_CHECKED : MF_UNCHECKED), ID_SHOW_HIDDEN, L"显示隐藏的条目");
    AppendMenuW(hList, MF_SEPARATOR, 0, NULL);
    {
        HMENU hDone = CreatePopupMenu();
        for (int i = 0; i < 3; ++i)
            AppendMenuW(hDone, MF_STRING | (g_completeAction == i ? MF_CHECKED : 0), ID_COMPLETE_ACTION_FIRST + i, kCompleteActionLabels[i]);
        AppendMenuW(hList, MF_POPUP, (UINT_PTR)hDone, L"勾选完成后");
    }
    AppendMenuW(hList, MF_STRING | (g_sinkCompleted ? MF_CHECKED : MF_UNCHECKED) | (g_completeAction == 0 ? 0 : MF_GRAYED),
        ID_SINK_DONE, L"已完成项沉底");
    AppendMenuW(hMenu, MF_POPUP, (UINT_PTR)hList, L"任务列表");
    {
        HMENU hLook = CreatePopupMenu();
        AppendMenuW(hLook, MF_STRING, ID_SETTINGS, L"外观设置…");
        std::wstring fontLabel = L"字体：" + (g_fontFamily.empty() ? std::wstring(L"默认") : g_fontFamily) + L"…";
        AppendMenuW(hLook, MF_STRING, ID_FONT_SELECT, fontLabel.c_str());
        AppendMenuW(hMenu, MF_POPUP, (UINT_PTR)hLook, L"外观");
    }
    AppendSyncMenu(hMenu);
    {
        HMENU hFile = CreatePopupMenu();
        AppendMenuW(hFile, MF_STRING, ID_TRAY_REFRESH, L"刷新");
        AppendMenuW(hFile, MF_SEPARATOR, 0, NULL);
        AppendMenuW(hFile, MF_STRING, ID_TODO_CHANGE, L"更换 TODO 文件…");
        AppendMenuW(hMenu, MF_POPUP, (UINT_PTR)hFile, L"TODO 文件");
    }
    AppendMenuW(hMenu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(hMenu, MF_STRING, ID_TRAY_EXIT,    L"退出");
    } // 软件菜单

    // 显示菜单（弹出期间暂停悬停隐藏，避免菜单还开着卡片就消失）
    g_contextMenuOpen = true;
    TrackPopupMenu(hMenu, TPM_BOTTOMALIGN | TPM_LEFTBUTTON, pt.x, pt.y, 0, hwnd, NULL);
    g_contextMenuOpen = false;

    DestroyMenu(hMenu);
}

// 这个函数用于创建托盘图标
void AddTrayIcon(HWND hwnd) {

    NOTIFYICONDATA nid = { 0 };
    nid.cbSize = sizeof(nid);
    nid.hWnd = hwnd;
    nid.uID = 1;
    nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    nid.uCallbackMessage = WM_TASKBAR;
    //nid.hIcon = (HICON)LoadImage(NULL, "Tip.ico", IMAGE_ICON, 0, 0, LR_LOADFROMFILE);
    nid.hIcon = LoadIcon(GetModuleHandle(NULL), MAKEINTRESOURCE(IDI_DESKTOPTIP));
    lstrcpy(nid.szTip, "Tips");  // 托盘图标提示信息

    Shell_NotifyIcon(NIM_ADD, &nid);
}

void confWrite();
void ChooseTextColor(HWND hwnd) {
    CHOOSECOLOR cc = { 0 };
    static COLORREF customColors[16] = { 0 };
    cc.lStructSize = sizeof(cc);
    cc.hwndOwner = hwnd;
    cc.lpCustColors = customColors;
    cc.rgbResult = g_textColor;
    cc.Flags = CC_FULLOPEN | CC_RGBINIT;

    if (ChooseColor(&cc)) {
        g_textColor = cc.rgbResult;
        confWrite();  // 保存新的颜色设置
        RenderTip(hwnd);
    }
}

void ChooseCardColor(HWND hwnd) {
    CHOOSECOLOR cc = { 0 };
    static COLORREF customColors[16] = { 0 };
    cc.lStructSize = sizeof(cc);
    cc.hwndOwner = hwnd;
    cc.lpCustColors = customColors;
    cc.rgbResult = g_bgColor;
    cc.Flags = CC_FULLOPEN | CC_RGBINIT;
    if (ChooseColor(&cc)) {
        g_bgColor = cc.rgbResult;
        confWrite();
        RenderTip(hwnd);
    }
}

void ChooseFontFamily(HWND hwnd)
{
    LOGFONTW lf = { 0 };
    std::wstring face = g_fontFamily.empty() ? L"Microsoft YaHei UI" : g_fontFamily;
    wcsncpy_s(lf.lfFaceName, face.c_str(), _TRUNCATE);
    lf.lfHeight = -(fontHeight > 8 ? fontHeight : 18);
    lf.lfCharSet = DEFAULT_CHARSET;

    CHOOSEFONTW cf = { 0 };
    cf.lStructSize = sizeof(cf);
    cf.hwndOwner = hwnd;
    cf.lpLogFont = &lf;
    cf.Flags = CF_SCREENFONTS | CF_INITTOLOGFONTSTRUCT | CF_FORCEFONTEXIST |
        CF_NOSIZESEL | CF_NOSTYLESEL | CF_NOVERTFONTS;

    if (ChooseFontW(&cf)) {
        if (lf.lfFaceName[0] != L'\0') {
            g_fontFamily = lf.lfFaceName;
            EnsureSystemFontsLoaded();
            confWrite();
            RenderTip(hwnd);
        }
    }
}

static std::vector<std::wstring> ReadLinesFromFileW()
{
    std::vector<std::wstring> lines;

    std::ifstream file(TODO_PATH, std::ios::binary);
    if (!file.is_open()) {
        lines.push_back(L"Error: Unable to open file!");
        return lines;
    }

    std::string bytes((std::istreambuf_iterator<char>(file)),
        std::istreambuf_iterator<char>());

    bytes = ProcessPlaceholders(bytes);

    std::wstring w = DecodeAutoToUtf16(bytes);

    // 统一换行：把 \r\n 或 \r 转成 \n
    for (size_t i = 0; i < w.size(); ++i) {
        if (w[i] == L'\r') w[i] = L'\n';
    }

    // 按 \n 分割
    size_t start = 0;
    while (start <= w.size()) {
        size_t pos = w.find(L'\n', start);
        if (pos == std::wstring::npos) pos = w.size();
        std::wstring one = w.substr(start, pos - start);
        if (!one.empty() && one.back() == L'\n') one.pop_back();
        lines.push_back(one);
        start = pos + 1;
        if (pos == w.size()) break;
    }

    return lines;
}


// 获取当前窗口位置
void getCurrentWindowPosition(int& x, int& y) {
    RECT rect;
    if (GetWindowRect(hWnd, &rect)) {
        x = rect.left;
        y = rect.top;
    }
    else {
        x = y = 0;
    }
}

// 配置文件位置
static const std::string CONFIG_PATH = "C:\\ProgramData\\DesktopTip\\config";
static const std::string BASE_PATH = "C:\\PROGRAMDATA\\Desktoptip";

void confWrite() {
    if (g_alertActive || g_restoringAlert) return;
    int x, y;
    getCurrentWindowPosition(x, y);
    //if (x == 0 && y == 0)
    //    return;
    std::ofstream ofs(CONFIG_PATH);
    ofs << "Window_X: " << x << std::endl;
    ofs << "Window_Y: " << y << std::endl;
    ofs << "TODO_path: " << TODO_PATH << std::endl;
    ofs << "FontHeight: " << fontHeight << std::endl;
    ofs << "LineHeight: " << lineHeight << std::endl;

    // 保存文本颜色的 R、G、B 分量
    ofs << "TextColor_R: " << (int)GetRValue(g_textColor) << std::endl;
    ofs << "TextColor_G: " << (int)GetGValue(g_textColor) << std::endl;
    ofs << "TextColor_B: " << (int)GetBValue(g_textColor) << std::endl;
    ofs << "BgAlpha: " << g_bgAlpha << std::endl;
    ofs << "BgColor_R: " << (int)GetRValue(g_bgColor) << std::endl;
    ofs << "BgColor_G: " << (int)GetGValue(g_bgColor) << std::endl;
    ofs << "BgColor_B: " << (int)GetBValue(g_bgColor) << std::endl;
    ofs << "FontFamily: " << WideToUtf8(g_fontFamily) << std::endl;
    ofs << "DisplayMode: " << g_displayMode << std::endl;
    ofs << "CountdownRepeat: " << (g_countdownRepeatEnabled ? 1 : 0) << std::endl;
    ofs << "HoverHide: " << (g_hoverHideEnabled ? 1 : 0) << std::endl;
    ofs << "HoverHideDelay: " << g_hoverHideDelayMs << std::endl;
    ofs << "SurfaceLead: " << (g_surfaceLeadSec + 59) / 60 << std::endl;     // 旧版本读的分钟值
    ofs << "SurfaceEvery: " << (g_surfaceEverySec + 59) / 60 << std::endl;
    ofs << "SurfaceLeadSec: " << g_surfaceLeadSec << std::endl;
    ofs << "SurfaceEverySec: " << g_surfaceEverySec << std::endl;
    ofs << "CompleteAction: " << g_completeAction << std::endl;
    ofs << "ShowHidden: " << (g_showHidden ? 1 : 0) << std::endl;
    ofs << "SinkCompleted: " << (g_sinkCompleted ? 1 : 0) << std::endl;
    ofs << "DueInputMode: " << g_dueInputMode << std::endl;
    ofs << "SyncGoogle: " << (g_syncGoogle ? 1 : 0) << std::endl;
    ofs << "SyncList: " << WideToUtf8(g_syncList) << std::endl;
    ofs << "SyncEvery: " << g_syncEvery << std::endl;
    ofs << "GoogleClientId: " << g_googleClientId << std::endl;
    ofs << "GoogleClientSecret: " << g_googleClientSecret << std::endl;
    ofs << "SyncOneWay: " << (g_syncOneWay ? 1 : 0) << std::endl;
    ofs << "BoardSync: " << (g_boardSync ? 1 : 0) << std::endl;
    ofs << "BoardURL: " << g_boardUrl << std::endl;
    ofs << "BoardToken: " << g_boardToken << std::endl;
}

// 简单的窗口过程，用于绘制文本
std::string OpenFileDialog();

// ============================================================================
//  现代化渲染：GDI+ 逐像素 Alpha 分层窗口 (UpdateLayeredWindow)
//  支持半透明磨砂卡片、柔和阴影、发丝描边、抗锯齿微软雅黑文字。
//  行角色：'# 标题(大字时钟)  > 次要(灰字日期)  - 待办(圆点)  空行=间隔'
// ============================================================================
static Gdiplus::FontFamily* PickFamily(std::initializer_list<const wchar_t*> names) {
    for (auto n : names) {
        if (!n || !*n) continue;
        Gdiplus::FontFamily* ff = new Gdiplus::FontFamily(n);
        if (ff->IsAvailable()) return ff;
        delete ff;
    }
    return new Gdiplus::FontFamily(L"Microsoft Sans Serif");
}

static void RoundRectPath(Gdiplus::GraphicsPath& p,
    Gdiplus::REAL x, Gdiplus::REAL y, Gdiplus::REAL w, Gdiplus::REAL h, Gdiplus::REAL r) {
    if (r < 0) r = 0;
    if (r > w / 2) r = w / 2;
    if (r > h / 2) r = h / 2;
    Gdiplus::REAL d = 2 * r;
    p.Reset();
    p.AddArc(x, y, d, d, 180, 90);
    p.AddArc(x + w - d, y, d, d, 270, 90);
    p.AddArc(x + w - d, y + h - d, d, d, 0, 90);
    p.AddArc(x, y + h - d, d, d, 90, 90);
    p.CloseFigure();
}


enum TipRowType { RT_SPACER, RT_HEADING, RT_META, RT_TODO, RT_COUNTDOWN, RT_GROUP };
struct TipRow {
    TipRowType type = RT_SPACER;
    std::wstring text;
    float w = 0;
    float tw = 0;          // 纯文字宽度（删除线动画用）
    float h = 0;
    float y = 0;
    int sourceIndex = -1;
    bool completed = false;
    std::wstring key;      // 条目键（计时器 / 菜单 / 提醒都用它）
    int seg = 0;           // 所在段（分组），已完成项只在段内沉底
    int depth = 0;         // 嵌套深度（用于缩进）
    double fade = 1.0;     // 隐藏项在「显示隐藏的条目」时淡显
    bool orphan = false;   // 不在任何可见分组标题下（无分组，或分组被隐藏但本条 _SHOW）→ 归入「其他」
    bool synthetic = false; // 程序生成的「计时」/「其他」标题（不对应文件中的行；折叠状态存配置）
    bool hasDue = false;
    long long due = 0;
    bool paused = false;   // 周期提醒已暂停（_PAUSE）
    bool pausedCd = false; // 倒计时已暂停（_PAUSE）
    long long pauseLeft = 0; // _PAUSE=… 记下的剩余时长
    bool hasStart = false;
    long long start = 0;   // ^开始时间
    long long every = 0;   // _EVERY 间隔
    bool showDate = false; // _DATE：胶囊显示截止日期
    // 分组
    bool folded = false;
    int openCount = 0;     // 折叠时：未完成的待办数量
    long long nearestDue = 0;
    std::wstring summary;  // 折叠时右侧的摘要
    // 计时胶囊
    bool pill = false;
    bool pillDue = false;  // true = 截止时间，false = 正计时
    bool pillRunning = true;
    bool pillPaused = false; // 暂停中的周期提醒：点击胶囊继续
    bool pillExpired = false;
    double pillFrac = 0.0;
    int pillTone = 0;      // 0 = 常态，1 = 快到点，2 = 已到点 / 超时，3 = 正计时
    std::wstring pillLabel;
};

static const double ANIM_PI = 3.14159265358979323846;
static double Clamp01(double v) { return v < 0.0 ? 0.0 : (v > 1.0 ? 1.0 : v); }
static double EaseOutCubic(double t) { t = Clamp01(t); double u = 1.0 - t; return 1.0 - u * u * u; }
static double EaseInOutCubic(double t) { t = Clamp01(t); return t < 0.5 ? 4.0 * t * t * t : 1.0 - std::pow(-2.0 * t + 2.0, 3.0) / 2.0; }
static double EaseOutBack(double t)
{
    t = Clamp01(t);
    const double c1 = 1.70158, c3 = c1 + 1.0;
    return 1.0 + c3 * std::pow(t - 1.0, 3.0) + c1 * std::pow(t - 1.0, 2.0);
}
static Gdiplus::Color LerpColor(const Gdiplus::Color& a, const Gdiplus::Color& b, double t)
{
    t = Clamp01(t);
    auto L = [&](BYTE x, BYTE y) { return (BYTE)ClampByte(x + (y - x) * t); };
    return Gdiplus::Color(L(a.GetA(), b.GetA()), L(a.GetR(), b.GetR()), L(a.GetG(), b.GetG()), L(a.GetB(), b.GetB()));
}
static Gdiplus::Color WithAlpha(const Gdiplus::Color& c, double a)
{
    return Gdiplus::Color((BYTE)ClampByte(a), c.GetR(), c.GetG(), c.GetB());
}
static Gdiplus::Color Faded(const Gdiplus::Color& c, double f)
{
    return Gdiplus::Color((BYTE)ClampByte(c.GetA() * f), c.GetR(), c.GetG(), c.GetB());
}

// 对勾（按路径长度比例 t 逐步描绘）
static void DrawTick(Gdiplus::Graphics& g, float x, float y, float d, double t, const Gdiplus::Color& c, float width)
{
    using namespace Gdiplus;
    if (t <= 0.0) return;
    PointF p0(x + d * 0.27f, y + d * 0.52f), p1(x + d * 0.44f, y + d * 0.68f), p2(x + d * 0.74f, y + d * 0.34f);
    double l1 = std::hypot(p1.X - p0.X, p1.Y - p0.Y), l2 = std::hypot(p2.X - p1.X, p2.Y - p1.Y);
    double len = (l1 + l2) * Clamp01(t);
    Pen pen(c, width);
    pen.SetStartCap(LineCapRound);
    pen.SetEndCap(LineCapRound);
    pen.SetLineJoin(LineJoinRound);
    if (len <= l1) {
        float k = (float)(len / l1);
        g.DrawLine(&pen, p0, PointF(p0.X + (p1.X - p0.X) * k, p0.Y + (p1.Y - p0.Y) * k));
    } else {
        float k = (float)((len - l1) / l2);
        PointF pts[3] = { p0, p1, PointF(p1.X + (p2.X - p1.X) * k, p1.Y + (p2.Y - p1.Y) * k) };
        g.DrawLines(&pen, pts, 3);
    }
}

// 把数字替换成 8，用来按「最宽数字」测量，计时数字跳动时胶囊宽度不抖
static std::wstring DigitsTo8(std::wstring s)
{
    for (auto& ch : s) if (ch >= L'0' && ch <= L'9') ch = L'8';
    return s;
}

// 阴影位图缓存：高斯模糊是渲染里最贵的一步，尺寸不变时复用（计时/动画需要频繁重绘）
static Gdiplus::Bitmap* g_shadowCache = nullptr;
static int g_shadowKey[6] = { 0 };

void RenderTip(HWND hwnd)
{
    using namespace Gdiplus;

    if (!g_taskTimersLoaded) LoadTaskTimers();
    if (!g_dueMetaLoaded) LoadDueMeta();
    auto nowSteady = steady_clock::now();
    long long nowE = NowEpoch();
    double alertT = g_alertActive ? duration<double>(nowSteady - g_alertStarted).count() : 0.0;
    double pulse = g_alertActive ? 0.5 + 0.5 * std::sin(alertT * 2.0 * ANIM_PI / 1.4) : 0.0;

    // ---- 读取并解析行 ----
    std::vector<std::wstring> raw;
    bool fileOk = ReadTodoFileLinesW(raw);
    if (!fileOk) raw.push_back(L"Error: Unable to open file!");

    // ---- 基础尺寸（由配置的字号驱动）----
    float base   = (float)(fontHeight > 8 ? fontHeight : 24); // 待办文字像素高
    float headSz = base * 2.0f;   // 时钟/标题
    float metaSz = base * 0.64f;  // 日期/页脚
    float groupSz = base * 0.66f; // 分组标题

    int PADX    = (int)(base * 1.15f);
    int PADTOP  = (int)(base * 0.95f);
    int PADBOT  = (int)(base * 1.05f);
    int checkD  = (int)(base * 0.62f); if (checkD < 12) checkD = 12;
    int checkGap = (int)(base * 0.50f);
    int divGap  = (int)(base * 0.80f);
    int metaGap = (int)(base * 0.28f);
    int headGap = (int)(base * 0.12f);
    int groupGapTop = (int)(base * 0.62f);
    int groupGapBot = (int)(base * 0.30f);
    int todoExtra = lineHeight - fontHeight; if (todoExtra < 0) todoExtra = 0;
    int todoGap = (int)(base * 0.45f) + todoExtra;
    int M       = (int)(base * 2.10f); // 阴影外扩边距（需 > 模糊半径）
    float indentStep = base * 0.95f;   // 子分组每深一级的缩进
    float radius = base * 0.70f;

    FontFamily* famText = PickFamily({ g_fontFamily.c_str(), L"Microsoft YaHei UI", L"Microsoft YaHei", L"微软雅黑" });
    FontFamily* famHead = PickFamily({ g_fontFamily.c_str(), L"Microsoft YaHei Light", L"Microsoft YaHei UI Light", L"Microsoft YaHei UI", L"Microsoft YaHei" });
    FontFamily* famNum  = PickFamily({ L"Segoe UI", L"Microsoft YaHei UI", L"Arial" });   // 数字字形，计时不跳动
    Font fHead(famHead, headSz, FontStyleRegular, UnitPixel);
    Font fText(famText, base,   FontStyleRegular, UnitPixel);
    Font fTextDone(famText, base, FontStyleStrikeout, UnitPixel);
    Font fMeta(famText, metaSz, FontStyleRegular, UnitPixel);
    Font fGroup(famText, groupSz, FontStyleBold, UnitPixel);
    Font fTimer(famNum, base * 0.64f, FontStyleRegular, UnitPixel);
    Font fBTitle(famText, base * 0.84f, FontStyleBold, UnitPixel);
    Font fBDetail(famText, base * 0.62f, FontStyleRegular, UnitPixel);
    Font fBtn(famText, base * 0.58f, FontStyleRegular, UnitPixel);

    StringFormat fmt(StringFormat::GenericTypographic());
    fmt.SetFormatFlags(StringFormatFlagsNoWrap | StringFormatFlagsMeasureTrailingSpaces);

    HDC screen = GetDC(NULL);
    Graphics mg(screen);
    mg.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);

    // ---- 构建行模型：多级分组 / 折叠 / 隐藏 / _SHOW ----
    std::vector<TipRow> rows;
    rows.reserve(raw.size());
    {
        struct GroupFrame { int level; int row; bool hidden; bool folded; double fade; };
        std::vector<GroupFrame> stack;
        int seg = 0;
        auto popTo = [&](int level) { while (!stack.empty() && stack.back().level >= level) stack.pop_back(); };
        for (size_t i = 0; i < raw.size(); ++i) {
            TipRow r;
            r.sourceIndex = fileOk ? (int)i : -1;
            if (!fileOk) { r.type = RT_META; r.text = raw[i]; rows.push_back(r); continue; }
            LineInfo L = ParseLine(raw[i]);
            if (L.kind == LK_GROUP_END) { popTo(L.level); seg++; continue; }
            if (L.kind == LK_HEADING) { stack.clear(); seg++; }

            // 祖先分组的状态
            bool ancHidden = false, ancFolded = false;
            double ancFade = 1.0;
            int summaryRow = -1;   // 最外层、标题可见的折叠分组：被折叠的条目计入它的摘要
            for (const auto& f : stack) {
                if (f.hidden) ancHidden = true;
                if (f.folded) { if (!ancFolded && !ancHidden && f.row >= 0) summaryRow = f.row; ancFolded = true; }
                ancFade *= f.fade;
            }
            bool ancBlocked = (ancHidden && !g_showHidden) || ancFolded;

            if (L.kind == LK_GROUP) {
                popTo(L.level);
                // 重新计算（弹栈后祖先可能变了）
                ancHidden = ancFolded = false; ancFade = 1.0; summaryRow = -1;
                for (const auto& f : stack) {
                    if (f.hidden) ancHidden = true;
                    if (f.folded) { if (!ancFolded && !ancHidden && f.row >= 0) summaryRow = f.row; ancFolded = true; }
                    ancFade *= f.fade;
                }
                ancBlocked = (ancHidden && !g_showHidden) || ancFolded;
                seg++;
                GroupFrame fr = { L.level, -1, L.hide, L.fold, L.hide ? 0.42 : 1.0 };
                bool visible = !ancBlocked && !(L.hide && !g_showHidden);
                if (visible) {
                    r.type = RT_GROUP;
                    r.text = ProcessPlaceholdersW(L.text);
                    if (r.text.empty()) r.text = L"未命名分组";
                    r.key = ItemKey(L);
                    r.folded = L.fold;
                    r.fade = ancFade * fr.fade;
                    r.seg = seg;
                    r.depth = (int)stack.size();
                    rows.push_back(r);
                    fr.row = (int)rows.size() - 1;
                }
                stack.push_back(fr);
                continue;
            }

            bool isItem = (L.kind == LK_TODO || L.kind == LK_COUNTDOWN);
            bool selfHidden = L.hide && !g_showHidden;
            // _SHOW：所在分组折叠或隐藏时，这一条仍显示（自身带 _HIDE 时除外）
            bool pinned = isItem && L.show && !selfHidden;
            if ((ancBlocked && !pinned) || selfHidden) {
                if (ancFolded && summaryRow >= 0 && isItem && !L.ok && !L.hide) {
                    TipRow& gr = rows[(size_t)summaryRow];
                    if (L.kind == LK_TODO) gr.openCount++;
                    if (L.hasDue && (gr.nearestDue == 0 || L.due < gr.nearestDue)) gr.nearestDue = L.due;
                }
                continue;
            }
            r.seg = seg;
            r.depth = (int)stack.size();
            r.fade = (pinned && ancBlocked ? 1.0 : ancFade) * (L.hide ? 0.42 : 1.0);
            r.orphan = isItem && (stack.empty() || (pinned && ancHidden && !g_showHidden));
            switch (L.kind) {
            case LK_BLANK: r.type = RT_SPACER; break;
            case LK_HEADING: r.type = RT_HEADING; r.text = ProcessPlaceholdersW(L.text); r.depth = 0; break;
            case LK_META: r.type = RT_META; r.text = ProcessPlaceholdersW(L.text); break;
            case LK_COUNTDOWN:
                r.type = RT_COUNTDOWN;
                r.text = ProcessPlaceholdersW(TrimCopy(L.text));
                if (r.text.empty()) r.text = L"倒计时";
                r.key = ItemKey(L);
                r.completed = L.ok;
                r.hasDue = L.hasDue; r.due = L.due;
                r.paused = L.paused; r.hasStart = L.hasStart; r.start = L.start; r.every = L.repeat; r.showDate = L.showDate;
                r.pausedCd = L.paused && IsCountdownLike(L); r.pauseLeft = L.pauseLeft;
                break;
            default:
                r.type = RT_TODO;
                r.text = ProcessPlaceholdersW(L.text);
                r.key = ItemKey(L);
                r.completed = L.ok;
                r.hasDue = L.hasDue; r.due = L.due;
                r.paused = L.paused; r.hasStart = L.hasStart; r.start = L.start; r.every = L.repeat; r.showDate = L.showDate;
                r.pausedCd = L.paused && IsCountdownLike(L); r.pauseLeft = L.pauseLeft;
                break;
            }
            rows.push_back(r);
        }

        // 程序生成的分组标题（「计时」「其他」）：可折叠（状态存配置），折叠时条目计入右侧摘要，展开时条目缩进一级
        auto appendSynthetic = [&](std::vector<TipRow>& out, std::vector<TipRow>& items, const wchar_t* title, const wchar_t* key, bool folded) {
            seg++;
            TipRow h;
            h.type = RT_GROUP;
            h.text = title;
            h.synthetic = true;
            h.key = key;
            h.folded = folded;
            h.seg = seg;
            out.push_back(h);
            if (folded) {
                TipRow& hr = out.back();
                for (const auto& r : items) {
                    if (r.completed || r.fade < 1.0) continue;
                    if (r.type == RT_TODO) hr.openCount++;
                    if (r.hasDue && (hr.nearestDue == 0 || r.due < hr.nearestDue)) hr.nearestDue = r.due;
                }
            } else {
                for (auto& r : items) { r.depth = 1; r.seg = seg; out.push_back(r); }
            }
        };

        // 独立倒计时 + 带正计时的未完成任务：提到最上面的「计时」标题下（只影响显示，不改文件）
        std::vector<TipRow> timers, rest;
        for (auto& r : rows) {
            bool isTimer = r.type == RT_COUNTDOWN || (r.type == RT_TODO && !r.completed && FindTaskTimer(r.key));
            if (isTimer) { r.orphan = false; timers.push_back(r); } else rest.push_back(r);
        }
        if (!timers.empty()) {
            size_t at = rest.size();   // 插在第一条列表行（任务 / 分组）之前，即标题与说明之后
            for (size_t i = 0; i < rest.size(); ++i)
                if (rest[i].type == RT_TODO || rest[i].type == RT_COUNTDOWN || rest[i].type == RT_GROUP) { at = i; break; }
            std::vector<TipRow> out(rest.begin(), rest.begin() + at);
            appendSynthetic(out, timers, L"计时", KEY_TIMER_GROUP, g_timerFolded);
            out.insert(out.end(), rest.begin() + at, rest.end());
            rows.swap(out);
        }

        // 无分组的条目 + 分组隐藏但自身 _SHOW 的条目：合并到末尾的「其他」标题下，
        // 与显示标题的分组区分开（仅在至少有一个可见分组标题时；只影响显示，不改文件）
        bool anyGroup = false, anyOrphan = false;
        for (const auto& r : rows) { if (r.type == RT_GROUP) anyGroup = true; if (r.orphan) anyOrphan = true; }
        if (anyGroup && anyOrphan) {
            std::vector<TipRow> kept, orphans;
            for (auto& r : rows) (r.orphan ? orphans : kept).push_back(r);
            appendSynthetic(kept, orphans, L"其他", KEY_OTHER_GROUP, g_otherFolded);
            rows.swap(kept);
        }
    }

    // 开启「已完成项沉底」时：已完成排在后面（只在同一段内，与文件内的排序一致，容错手工编辑）
    if (g_sinkCompleted) {

        std::unordered_map<int, std::vector<size_t>> slotsBySeg;
        std::vector<int> segOrder;
        for (size_t i = 0; i < rows.size(); ++i) {
            if (rows[i].type != RT_TODO) continue;
            if (!slotsBySeg.count(rows[i].seg)) segOrder.push_back(rows[i].seg);
            slotsBySeg[rows[i].seg].push_back(i);
        }
        for (int sg : segOrder) {
            auto& slots = slotsBySeg[sg];
            std::vector<TipRow> todos;
            for (size_t ix : slots) todos.push_back(rows[ix]);
            std::stable_sort(todos.begin(), todos.end(), [](const TipRow& a, const TipRow& b) { return a.completed < b.completed; });
            for (size_t n = 0; n < slots.size(); ++n) rows[slots[n]] = todos[n];
        }
    }

    auto measure = [&](const std::wstring& str, Font& f) -> RectF {
        RectF bb;
        if (str.empty()) return bb;
        mg.MeasureString(str.c_str(), (INT)str.size(), &f, PointF(0, 0), &fmt, &bb);
        return bb;
    };

    // ---- 计时胶囊内容（截止时间优先；任务完成后只保留正计时的最终用时）----
    float pillH = base * 1.0f;
    float ringD = base * 0.62f;
    float pillPadX = base * 0.34f;
    float pillInnerGap = base * 0.28f;
    float pillGap = base * 0.75f;
    float pillColW = 0.0f;
    g_hasDuePill = false;
    auto dueLabel = [&](long long due, bool showDate) -> std::wstring {
        long long rem = due - nowE;
        if (showDate) return FormatDueShort(due);
        return rem > 0 ? FormatRemain(rem) : L"+" + FormatRemain(-rem);
    };
    for (auto& r : rows) {
        if (r.type == RT_GROUP && r.folded) {
            std::wstring s;
            if (r.openCount > 0) s = std::to_wstring(r.openCount) + L" 项";
            if (r.nearestDue > 0) { s += (s.empty() ? L"" : L"  ·  ") + dueLabel(r.nearestDue, false); g_hasDuePill = true; }
            r.summary = s;
            continue;
        }
        if (r.type != RT_TODO && r.type != RT_COUNTDOWN) continue;
        if (r.hasDue && !r.completed && r.pausedCd) {
            // 暂停中的倒计时：停在暂停时的剩余时长（不带时长的显示一轮的时长），点击继续
            long long setAt = DueSetAt(r.key, r.due);
            long long total = (r.hasStart && r.due > r.start) ? r.due - r.start : ((setAt > 0 && r.due > setAt) ? r.due - setAt : 0);
            long long left = r.pauseLeft > 0 ? r.pauseLeft : total;
            r.pill = true; r.pillDue = true; r.pillRunning = false; r.pillPaused = true;
            r.pillExpired = false;
            r.pillFrac = (total > 0 && left > 0) ? Clamp01((double)left / (double)total) : 1.0;
            r.pillTone = 0;
            r.pillLabel = left > 0 ? FormatRemain(left) : L"已暂停";
            g_hasDuePill = true;
        } else if (r.hasDue && !r.completed) {
            long long rem = r.due - nowE;
            long long setAt = DueSetAt(r.key, r.due);
            long long total = (setAt > 0 && r.due > setAt) ? r.due - setAt : 0;
            r.pill = true; r.pillDue = true; r.pillRunning = true;
            r.pillExpired = rem <= 0;
            r.pillFrac = rem <= 0 ? 1.0 : (total > 0 ? Clamp01((double)rem / (double)total) : 1.0);
            r.pillTone = rem <= 0 ? 2 : ((rem <= 60 || (total > 0 && rem * 5 <= total)
                || (g_displayMode == 2 && rem <= (long long)g_surfaceLeadSec)) ? 1 : 0);
            r.pillLabel = dueLabel(r.due, r.showDate);
            g_hasDuePill = true;
        } else if (r.every > 0 && r.hasStart && !r.completed) {
            // 没有截止时间的周期提醒：显示距下一次提醒还有多久（暂停时照样推算，带暂停符号，点击继续）
            LineInfo E; E.hasStart = true; E.start = r.start; E.repeat = r.every;
            long long nx = EveryNextPoint(E, nowE), rem = nx - nowE;
            r.pill = true; r.pillDue = true; r.pillRunning = !r.paused; r.pillPaused = r.paused;
            r.pillExpired = false;
            r.pillFrac = nowE < r.start ? 1.0 : Clamp01((double)rem / (double)r.every);
            r.pillTone = (!r.paused && rem <= 60) ? 1 : 0;
            r.pillLabel = dueLabel(nx, r.showDate);
            if (r.paused && r.pauseLeft > 0) {   // 带剩余时长的暂停：继续后从这个时长接着倒计时
                r.pillLabel = FormatRemain(r.pauseLeft);
                r.pillFrac = Clamp01((double)r.pauseLeft / (double)r.every);
            }
            g_hasDuePill = true;
        } else if (r.type == RT_TODO) {
            TaskTimer* t = FindTaskTimer(r.key);
            if (!t) continue;
            long long el = TimerElapsed(*t);
            r.pill = true; r.pillDue = false; r.pillRunning = t->start > 0;
            r.pillFrac = (double)(el % 60) / 60.0;
            r.pillTone = 3;
            r.pillLabel = FormatClock(el);
        }
        if (r.pill) {
            float w = pillPadX * 2 + ringD + pillInnerGap + measure(DigitsTo8(r.pillLabel), fTimer).Width;
            if (w > pillColW) pillColW = w;
        }
    }

    // ---- 第一遍：测量 + 计算布局 ----
    float contentW = base * 4.0f;
    for (auto& r : rows) {
        if (r.type == RT_SPACER) { r.h = base * 0.45f; continue; }
        Font* f = (r.type == RT_HEADING) ? &fHead : (r.type == RT_META) ? &fMeta : (r.type == RT_GROUP) ? &fGroup : &fText;
        RectF bb = measure(r.text, *f);
        r.h = bb.Height;
        r.tw = bb.Width;
        r.w = bb.Width;
        if (r.type == RT_TODO || r.type == RT_COUNTDOWN || r.type == RT_GROUP) r.w += (float)(checkD + checkGap);
        r.w += r.depth * indentStep;
        if (r.pill) r.w += pillGap + pillColW;
        if (r.type == RT_GROUP && !r.summary.empty()) r.w += pillGap + measure(DigitsTo8(r.summary), fMeta).Width;
        if (r.w > contentW) contentW = r.w;
    }

    // ---- 提醒横幅尺寸 ----
    float bPad = base * 0.60f, iconD = base * 1.30f, btnH = base * 1.15f, btnPadX = base * 0.70f, btnGap = base * 0.30f;
    float bannerH = 0.0f, bTitleH = 0.0f, bDetailH = 0.0f, bHeadBlock = 0.0f;
    auto btnSpec = BannerButtonSpec();
    std::vector<float> btnW;
    if (g_alertActive) {
        RectF tb = measure(g_alertTitle, fBTitle), db = measure(g_alertDetail, fBDetail);
        bTitleH = tb.Height; bDetailH = db.Height;
        float textW = (std::max)(tb.Width, db.Width);
        float btnsW = 0.0f;
        for (const auto& b : btnSpec) {
            float w = measure(DigitsTo8(b.second), fBtn).Width + btnPadX * 2;   // 秒数跳动时宽度不变
            btnW.push_back(w);
            btnsW += w;
        }
        btnsW += btnGap * (float)(btnSpec.size() - 1);
        float need = (std::max)(bPad + iconD + bPad * 0.8f + textW + bPad, bPad * 2 + btnsW);
        bHeadBlock = (std::max)(iconD, bTitleH + base * 0.10f + bDetailH);
        bannerH = bPad + bHeadBlock + base * 0.55f + btnH + bPad;
        if (need > contentW) contentW = need;
    }

    float y = (float)PADTOP;
    float bannerY = y;
    if (g_alertActive) y += bannerH + base * 0.85f;
    float dividerY = -1.0f;
    bool placedDivider = false, seenContent = g_alertActive, seenList = false;
    float lastGap = 0.0f;
    for (auto& r : rows) {
        if (r.type == RT_SPACER) { y += r.h; lastGap = 0; continue; }
        bool listRow = (r.type == RT_TODO || r.type == RT_COUNTDOWN || r.type == RT_GROUP);
        if (listRow && !placedDivider) {
            if (seenContent) { y += divGap; dividerY = y; y += 1 + divGap; }
            placedDivider = true;
        } else if (r.type == RT_GROUP && seenList) {
            y += groupGapTop - lastGap * 0.5f;
        }
        r.y = y;
        if (r.type == RT_HEADING) { y += r.h + headGap; lastGap = (float)headGap; }
        else if (r.type == RT_META) { y += r.h + metaGap; lastGap = (float)metaGap; }
        else if (r.type == RT_GROUP) { y += r.h + groupGapBot; lastGap = (float)groupGapBot; }
        else { float rh = (r.h > checkD ? r.h : (float)checkD); y += rh + todoGap; lastGap = (float)todoGap; }
        seenContent = true;
        if (listRow) seenList = true;
    }
    y -= lastGap;
    int cardW = (int)(contentW + PADX * 2 + 0.5f);
    int cardH = (int)(y + PADBOT + 0.5f);

    int screenW = GetSystemMetrics(SM_CXSCREEN);
    if (cardW > screenW - 20) cardW = screenW - 20;

    int W = cardW + 2 * M;
    int H = cardH + 2 * M;

    // ---- 创建 DIB（供 UpdateLayeredWindow 使用）----
    BITMAPINFO bmi; ZeroMemory(&bmi, sizeof(bmi));
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = W;
    bmi.bmiHeader.biHeight = -H; // top-down
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    void* pBits = nullptr;
    HDC memDC = CreateCompatibleDC(screen);
    HBITMAP hbm = CreateDIBSection(screen, &bmi, DIB_RGB_COLORS, &pBits, NULL, 0);
    HBITMAP oldbm = (HBITMAP)SelectObject(memDC, hbm);

    // ---- 在独立的 GDI+ 位图上绘制（保证 alpha 正确）----
    Bitmap layer(W, H, PixelFormat32bppARGB);
    Graphics g(&layer);
    g.Clear(Color(0, 0, 0, 0));
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);

    // 柔和阴影：独立位图画卡片轮廓 → 高斯模糊 → 挖空卡片内部 → 叠到底层（结果按尺寸缓存）
    {
        int key[6] = { W, H, cardW, cardH, (int)(radius * 100), (int)(base * 100) };
        if (!g_shadowCache || memcmp(key, g_shadowKey, sizeof(key)) != 0) {
            delete g_shadowCache;
            g_shadowCache = new Bitmap(W, H, PixelFormat32bppARGB);
            float blurR = base * 0.95f; if (blurR < 8) blurR = 8; if (blurR > 56) blurR = 56;
            float shDy = base * 0.35f;
            Graphics sg(g_shadowCache);
            sg.Clear(Color(0, 0, 0, 0));
            sg.SetSmoothingMode(SmoothingModeAntiAlias);
            GraphicsPath sp;
            RoundRectPath(sp, (float)M, (float)M + shDy, (float)cardW, (float)cardH, radius);
            SolidBrush sb(Color(120, 0, 0, 0));
            sg.FillPath(&sb, &sp);
            Blur blur;
            BlurParams bp; bp.radius = blurR; bp.expandEdge = FALSE;
            blur.SetParameters(&bp);
            g_shadowCache->ApplyEffect(&blur, NULL);
            // 挖掉卡片正下方的阴影，避免半透明卡片中心发灰
            GraphicsPath hole;
            RoundRectPath(hole, (float)M, (float)M, (float)cardW, (float)cardH, radius);
            sg.SetCompositingMode(CompositingModeSourceCopy);
            SolidBrush clearB(Color(0, 0, 0, 0));
            sg.FillPath(&clearB, &hole);
            memcpy(g_shadowKey, key, sizeof(key));
        }
        g.DrawImage(g_shadowCache, 0, 0);
    }

    // 卡片底 + 顶部微光 + 发丝描边
    GraphicsPath cp;
    RoundRectPath(cp, (float)M, (float)M, (float)cardW, (float)cardH, radius);
    SolidBrush cardBrush(Color((BYTE)g_bgAlpha, GetRValue(g_bgColor), GetGValue(g_bgColor), GetBValue(g_bgColor)));
    g.FillPath(&cardBrush, &cp);
    {
        LinearGradientBrush sheen(PointF(0, (REAL)M), PointF(0, (REAL)(M + cardH * 0.55f)),
            Color(16, 255, 255, 255), Color(0, 255, 255, 255));
        g.FillPath(&sheen, &cp);
    }
    Pen border(Color(26, 255, 255, 255), 1.0f);
    g.DrawPath(&border, &cp);

    // 提醒中：卡片边缘呼吸光
    if (g_alertActive) {
        for (int k = 3; k >= 1; --k) {
            Pen gp(Color((BYTE)ClampByte((18.0 + 30.0 * pulse) * (4 - k) / 3.0), 255, 107, 107), (REAL)(k * 2.2f));
            g.DrawPath(&gp, &cp);
        }
        Pen bp(Color((BYTE)ClampByte(90.0 + 110.0 * pulse), 255, 128, 112), 1.4f);
        g.DrawPath(&bp, &cp);
    }

    // 颜色
    BYTE TR = GetRValue(g_textColor), TG = GetGValue(g_textColor), TB = GetBValue(g_textColor);
    Color ink(255, TR, TG, TB);
    Color checkc(200, TR, TG, TB);
    Color doneInk(150, ClampByte(TR * 0.62), ClampByte(TG * 0.62), ClampByte(TB * 0.62));
    Color doneCheck(150, ClampByte(TR * 0.58), ClampByte(TG * 0.58), ClampByte(TB * 0.58));
    Color doneFill(40, ClampByte(TR * 0.50), ClampByte(TG * 0.50), ClampByte(TB * 0.50));
    Color meta(255, 160, 167, 182);
    Color groupInk = LerpColor(meta, ink, 0.30);
    Color shadowc(80, 0, 0, 0);
    Color accentDone(255, 52, 211, 153);    // 完成：翡翠绿
    Color accentGold(255, 253, 224, 71);
    Color coral(255, 255, 107, 107);        // 到点：珊瑚红
    Color amber(255, 251, 191, 36);         // 快到点：琥珀
    Color sky(255, 125, 211, 252);          // 倒计时：天蓝
    Color violet(255, 196, 181, 253);       // 正计时：淡紫
    float sdy = base * 0.045f; if (sdy < 1) sdy = 1;
    float stroke = base * 0.058f; if (stroke < 1.2f) stroke = 1.2f;

    auto drawText = [&](const std::wstring& str, Font& f, float tx, float ty, Color c) {
        if (str.empty()) return;
        SolidBrush shb(WithAlpha(shadowc, shadowc.GetA() * c.GetA() / 255.0));
        g.DrawString(str.c_str(), (INT)str.size(), &f, PointF(tx, ty + sdy), &fmt, &shb);
        SolidBrush br(c);
        g.DrawString(str.c_str(), (INT)str.size(), &f, PointF(tx, ty), &fmt, &br);
    };
    auto toneColor = [&](int tone) -> Color {
        return tone == 2 ? coral : tone == 1 ? amber : tone == 3 ? violet : sky;
    };

    float bx = (float)(M + PADX);
    float rightX = (float)(M + cardW - PADX);
    if (dividerY >= 0) {
        LinearGradientBrush dg(PointF(bx, 0), PointF(rightX, 0), Color(34, 255, 255, 255), Color(0, 255, 255, 255));
        float dyv = M + dividerY;
        g.FillRectangle(&dg, bx, dyv, rightX - bx, 1.0f);
    }

    // ---- 提醒横幅：卡片色调的玻璃面板 + 珊瑚色描边 ----
    g_bannerButtons.clear();
    if (g_alertActive) {
        double e = EaseOutCubic(alertT / 0.38);              // 入场：下滑 + 淡入
        double A = 255.0 * e;
        float bw = rightX - bx;
        float byT = M + bannerY - (float)((1.0 - e) * base * 0.6);
        float br = base * 0.50f;
        GraphicsPath bpth;
        RoundRectPath(bpth, bx, byT, bw, bannerH, br);
        SolidBrush bfillBg(Color((BYTE)ClampByte(A * (0.10 + 0.05 * pulse)), 255, 107, 107));
        g.FillPath(&bfillBg, &bpth);
        Pen bpen(Color((BYTE)ClampByte(A * (0.45 + 0.25 * pulse)), 255, 128, 112), 1.2f);
        g.DrawPath(&bpen, &bpth);

        // 图标：细线圆环 + 指针（抖动时轻轻摇摆）
        float icx = bx + bPad + iconD / 2, icy = byT + bPad + bHeadBlock / 2;
        double wig = 0.0;
        if (g_shaking) {
            double st = duration<double>(nowSteady - g_shakeStart).count();
            wig = 16.0 * std::sin(st * 2.0 * ANIM_PI * 6.0) * (1.0 - Clamp01(st / SHAKE_SEC));
        }
        GraphicsState gs = g.Save();
        g.TranslateTransform(icx, icy);
        g.RotateTransform((REAL)wig);
        SolidBrush icBg(Color((BYTE)ClampByte(A * 0.18), 255, 107, 107));
        g.FillEllipse(&icBg, -iconD / 2, -iconD / 2, iconD, iconD);
        float cr = iconD * 0.26f, sw = (std::max)(1.3f, base * 0.065f);
        Pen wp(Color((BYTE)ClampByte(A), 255, 150, 140), sw);
        wp.SetStartCap(LineCapRound);
        wp.SetEndCap(LineCapRound);
        g.DrawEllipse(&wp, -cr, -cr, cr * 2, cr * 2);
        g.DrawLine(&wp, 0.0f, 0.0f, 0.0f, -cr * 0.58f);
        g.DrawLine(&wp, 0.0f, 0.0f, cr * 0.42f, cr * 0.24f);
        g.Restore(gs);

        float tx = bx + bPad + iconD + bPad * 0.8f;
        float ty = byT + bPad + (bHeadBlock - (bTitleH + base * 0.10f + bDetailH)) / 2;
        SolidBrush tbr(WithAlpha(ink, A));
        g.DrawString(g_alertTitle.c_str(), (INT)g_alertTitle.size(), &fBTitle, PointF(tx, ty), &fmt, &tbr);
        SolidBrush dbr(WithAlpha(meta, A * 0.95));
        g.DrawString(g_alertDetail.c_str(), (INT)g_alertDetail.size(), &fBDetail, PointF(tx, ty + bTitleH + base * 0.10f), &fmt, &dbr);

        // 按钮（右对齐；第一个为主按钮）
        float byB = byT + bannerH - bPad - btnH;
        float cx = bx + bw - bPad;
        for (int i = (int)btnSpec.size() - 1; i >= 0; --i) {
            cx -= btnW[(size_t)i];
            bool primary = (i == 0);
            GraphicsPath bpp;
            RoundRectPath(bpp, cx, byB, btnW[(size_t)i], btnH, btnH / 2);
            SolidBrush bfill(primary ? Color((BYTE)ClampByte(A * 0.92), 255, 107, 107) : Color((BYTE)ClampByte(A * 0.10), TR, TG, TB));
            g.FillPath(&bfill, &bpp);
            const std::wstring& label = btnSpec[(size_t)i].second;
            RectF lb = measure(label, fBtn);
            SolidBrush lbr(primary ? Color((BYTE)ClampByte(A), 255, 255, 255) : WithAlpha(ink, A * 0.9));
            g.DrawString(label.c_str(), (INT)label.size(), &fBtn,
                PointF(cx + (btnW[(size_t)i] - lb.Width) / 2, byB + (btnH - lb.Height) / 2), &fmt, &lbr);
            RECT rc = { (LONG)cx, (LONG)byB, (LONG)(cx + btnW[(size_t)i]), (LONG)(byB + btnH) };
            g_bannerButtons.push_back({ rc, btnSpec[(size_t)i].first });
            cx -= btnGap;
        }
    }

    // ---- 各行 ----
    g_todoHitRects.clear();
    g_rowHitRects.clear();
    g_pillHitRects.clear();
    g_groupHitRects.clear();
    std::unordered_map<std::wstring, float> rowY;
    double settleT = g_settling ? EaseOutCubic(duration<double>(nowSteady - g_settleStart).count() / SETTLE_ANIM_SEC) : 1.0;
    double animP = g_completeAnim.active ? Clamp01(duration<double>(nowSteady - g_completeAnim.start).count() / COMPLETE_ANIM_SEC) : 0.0;

    for (auto& r : rows) {
        if (r.type == RT_SPACER) continue;
        float ry = M + r.y;
        double fd = r.fade;
        if (r.type == RT_HEADING) { drawText(r.text, fHead, bx, ry, Faded(ink, fd)); continue; }
        if (r.type == RT_META) { drawText(r.text, fMeta, bx + r.depth * indentStep, ry, Faded(meta, fd)); continue; }

        // 行位置变化（完成沉底 / 折叠展开 / 隐藏）时，从旧位置平滑滑到新位置
        if (g_settling && !r.key.empty()) {
            auto it = g_settleFrom.find(r.key);
            if (it != g_settleFrom.end()) ry = (float)(M + it->second + (r.y - it->second) * settleT);
        }
        if (!r.key.empty() && !rowY.count(r.key)) rowY[r.key] = ry - M;

        float rh = (r.h > checkD ? r.h : (float)checkD);
        float cy = ry + rh / 2.0f - checkD / 2.0f;
        float ix = bx + r.depth * indentStep;   // 本行左缘（按嵌套深度缩进）
        float textX = ix + checkD + checkGap;
        float rowL = ix - base * 0.35f, rowR = rightX + base * 0.35f;
        float rowT = ry - base * 0.22f, rowHt = rh + base * 0.44f;
        float ccx = ix + checkD / 2.0f, ccy = cy + checkD / 2.0f;

        // ---- 分组标题：细线箭头 + 名称；折叠时右侧显示数量与最近的截止时间 ----
        if (r.type == RT_GROUP) {
            float cs = checkD * 0.30f;
            Pen chev(Faded(groupInk, fd), (std::max)(1.2f, stroke * 0.95f));
            chev.SetStartCap(LineCapRound);
            chev.SetEndCap(LineCapRound);
            chev.SetLineJoin(LineJoinRound);
            float gcy = ry + r.h / 2.0f;
            if (r.folded) {
                PointF pts[3] = { PointF(ccx - cs * 0.45f, gcy - cs), PointF(ccx + cs * 0.55f, gcy), PointF(ccx - cs * 0.45f, gcy + cs) };
                g.DrawLines(&chev, pts, 3);
            } else {
                PointF pts[3] = { PointF(ccx - cs, gcy - cs * 0.45f), PointF(ccx, gcy + cs * 0.55f), PointF(ccx + cs, gcy - cs * 0.45f) };
                g.DrawLines(&chev, pts, 3);
            }
            drawText(r.text, fGroup, textX, ry, Faded(groupInk, fd));
            if (!r.summary.empty()) {
                RectF sb = measure(r.summary, fMeta);
                Color sc = meta;
                if (r.nearestDue > 0 && r.nearestDue <= nowE) sc = coral;
                drawText(r.summary, fMeta, rightX - sb.Width, ry + (r.h - sb.Height) / 2.0f, Faded(sc, fd * 0.9));
            }
            RECT rc = { (LONG)rowL, (LONG)rowT, (LONG)rowR, (LONG)(rowT + rowHt) };
            g_groupHitRects.push_back({ rc, r.sourceIndex, r.key, false });
            if (r.synthetic) continue;   // 「其他」只能单击折叠 / 展开，没有右键条目菜单
            g_rowHitRects.push_back({ rc, r.sourceIndex, r.key, false });
            continue;
        }

        bool animating = r.type == RT_TODO && g_completeAnim.active && !r.completed && r.key == g_completeAnim.key;
        bool alerting = g_alertActive && !g_alertTaskKey.empty() && !r.completed && r.key == g_alertTaskKey;

        if (alerting || animating) {
            GraphicsPath hp;
            RoundRectPath(hp, rowL, rowT, rowR - rowL, rowHt, base * 0.35f);
            SolidBrush hb(alerting ? WithAlpha(coral, 22.0 + 30.0 * pulse) : WithAlpha(accentDone, 30.0 * std::sin(ANIM_PI * animP)));
            g.FillPath(&hb, &hp);
        }

        if (r.type == RT_COUNTDOWN) {
            // 独立倒计时：细线小钟代替复选框
            Color ic = Faded(r.completed ? doneCheck : toneColor(r.pillTone), fd);
            Pen ip(ic, stroke);
            ip.SetStartCap(LineCapRound);
            ip.SetEndCap(LineCapRound);
            float cr = checkD / 2.0f - stroke / 2.0f;
            g.DrawEllipse(&ip, ccx - cr, ccy - cr, cr * 2, cr * 2);
            g.DrawLine(&ip, ccx, ccy, ccx, ccy - cr * 0.55f);
            g.DrawLine(&ip, ccx, ccy, ccx + cr * 0.42f, ccy + cr * 0.20f);
            drawText(r.text, fText, textX, ry, Faded(r.completed ? doneInk : ink, fd));
        } else if (animating) {
            // 完成动画：涟漪 + 光点 + 圆形复选框弹出填充 + 对勾描绘 + 删除线划过
            double pf = EaseOutBack(animP / 0.32);
            double pt = Clamp01((animP - 0.16) / 0.30);
            double pr = Clamp01(animP / 0.80);
            double ps = EaseInOutCubic((animP - 0.28) / 0.55);
            {
                float rr = checkD * (0.55f + 1.25f * (float)EaseOutCubic(pr));
                Pen rp(WithAlpha(accentDone, 160.0 * (1.0 - pr)), (std::max)(1.0f, stroke * (float)(1.5 - pr)));
                g.DrawEllipse(&rp, ccx - rr, ccy - rr, rr * 2, rr * 2);
            }
            for (int k = 0; k < 8; ++k) {
                double ang = k * ANIM_PI / 4.0 + 0.39;
                double dist = checkD * (0.6 + 1.5 * EaseOutCubic(pr));
                float ds = (float)(checkD * 0.11 * (1.0 - pr));
                if (ds < 0.3f) continue;
                SolidBrush sb(WithAlpha(k % 2 == 0 ? accentDone : accentGold, 225.0 * (1.0 - pr)));
                float sx = ccx + (float)(std::cos(ang) * dist), sy = ccy + (float)(std::sin(ang) * dist);
                g.FillEllipse(&sb, sx - ds, sy - ds, ds * 2, ds * 2);
            }
            Pen boxPen(LerpColor(checkc, accentDone, animP / 0.2), stroke);
            float cr = checkD / 2.0f - stroke / 2.0f;
            g.DrawEllipse(&boxPen, ccx - cr, ccy - cr, cr * 2, cr * 2);
            float fs = (float)(checkD * pf);
            if (fs > 0.5f) {
                SolidBrush fb(accentDone);
                g.FillEllipse(&fb, ccx - fs / 2, ccy - fs / 2, fs, fs);
            }
            DrawTick(g, ix, cy, (float)checkD, pt, Color(255, 255, 255, 255), stroke + 0.3f);
            Color tc = LerpColor(ink, doneInk, ps);
            drawText(r.text, fText, textX, ry, tc);
            if (ps > 0.0) {
                Pen sp(tc, (std::max)(1.2f, base * 0.055f));
                float sy = ry + r.h * 0.54f;
                g.DrawLine(&sp, textX, sy, textX + r.tw * (float)ps, sy);
            }
        } else {
            float cr = checkD / 2.0f - stroke / 2.0f;
            if (r.completed) {
                SolidBrush fill(Faded(doneFill, fd));
                g.FillEllipse(&fill, ccx - checkD / 2.0f, ccy - checkD / 2.0f, (REAL)checkD, (REAL)checkD);
            }
            Pen boxPen(Faded(r.completed ? doneCheck : checkc, fd), stroke);
            g.DrawEllipse(&boxPen, ccx - cr, ccy - cr, cr * 2, cr * 2);
            if (r.completed) DrawTick(g, ix, cy, (float)checkD, 1.0, Faded(doneCheck, fd), stroke + 0.3f);
            // 刚完成的一项：滑动期间强调色逐渐褪为已完成样式
            if (r.completed && g_settling && r.key == g_justCompletedKey) {
                double a = 1.0 - settleT;
                SolidBrush fb(WithAlpha(accentDone, 255.0 * a));
                g.FillEllipse(&fb, ccx - checkD / 2.0f, ccy - checkD / 2.0f, (REAL)checkD, (REAL)checkD);
                DrawTick(g, ix, cy, (float)checkD, 1.0, Color((BYTE)ClampByte(255.0 * a), 255, 255, 255), stroke + 0.3f);
            }
            Font& todoFont = r.completed ? fTextDone : fText;
            drawText(r.text, todoFont, textX, ry, Faded(r.completed ? doneInk : ink, fd));
        }

        if (r.sourceIndex >= 0) {
            RECT rowRc = { (LONG)rowL, (LONG)rowT, (LONG)rowR, (LONG)(rowT + rowHt) };
            g_rowHitRects.push_back({ rowRc, r.sourceIndex, r.key, r.completed });
            if (r.type == RT_TODO) {
                int inflate = (int)(base * 0.20f); if (inflate < 4) inflate = 4;
                RECT hit = { (LONG)(ix - inflate), (LONG)(cy - inflate), (LONG)(ix + checkD + inflate), (LONG)(cy + checkD + inflate) };
                g_todoHitRects.push_back({ hit, r.sourceIndex, r.key, r.completed });
            }
        }

        // ---- 计时胶囊：细进度环 + 数字；只有到点 / 提醒时才有底色 ----
        if (r.pill && pillColW > 0) {
            float px = rightX - pillColW;
            float py = ry + rh / 2.0f - pillH / 2.0f;
            Color ringC = toneColor(r.pillTone);
            double fade = (r.completed ? 0.45 : (r.pillRunning ? 1.0 : 0.65)) * fd;

            if (r.pillExpired && !r.completed) {
                GraphicsPath pp;
                RoundRectPath(pp, px, py, pillColW, pillH, pillH / 2);
                SolidBrush pbr(WithAlpha(coral, (alerting ? 46.0 + 40.0 * pulse : 36.0) * fd));
                g.FillPath(&pbr, &pp);
            }

            float rcx = px + pillPadX + ringD / 2.0f, rcy = py + pillH / 2.0f;
            float rw = (std::max)(1.3f, ringD * 0.13f);
            float rd = ringD - rw;
            Pen track(Color((BYTE)ClampByte(255.0 * fade * 0.20), TR, TG, TB), rw);
            g.DrawEllipse(&track, rcx - rd / 2, rcy - rd / 2, rd, rd);
            Pen arc(WithAlpha(ringC, 255.0 * fade), rw);
            arc.SetStartCap(LineCapRound);
            arc.SetEndCap(LineCapRound);
            if (r.pillFrac >= 0.999) g.DrawEllipse(&arc, rcx - rd / 2, rcy - rd / 2, rd, rd);
            else if (r.pillFrac > 0.001) g.DrawArc(&arc, rcx - rd / 2, rcy - rd / 2, rd, rd, -90.0f, (REAL)(360.0 * r.pillFrac));
            if (!r.pillRunning) {   // 暂停：中间两道竖线
                SolidBrush pb(WithAlpha(ringC, 255.0 * fade));
                float bw2 = (std::max)(1.2f, rw * 0.75f), bh2 = ringD * 0.34f;
                g.FillRectangle(&pb, rcx - bw2 * 1.6f, rcy - bh2 / 2, bw2, bh2);
                g.FillRectangle(&pb, rcx + bw2 * 0.6f, rcy - bh2 / 2, bw2, bh2);
            }
            RectF lb = measure(r.pillLabel, fTimer);
            Color lc = (r.pillExpired && !r.completed) ? Color(255, 255, 160, 150) : Color(225, TR, TG, TB);
            SolidBrush lbr(Faded(lc, fade));
            g.DrawString(r.pillLabel.c_str(), (INT)r.pillLabel.size(), &fTimer,
                PointF(rcx + ringD / 2.0f + pillInnerGap, py + (pillH - lb.Height) / 2.0f), &fmt, &lbr);

            RECT prc = { (LONG)px, (LONG)py, (LONG)(px + pillColW), (LONG)(py + pillH) };
            TodoHitRect ph = { prc, r.sourceIndex, r.key, r.completed };
            ph.kind = r.pillPaused ? 2 : (r.pillDue ? 1 : 0);
            g_pillHitRects.push_back(ph);
        }
    }
    g_lastRowY.swap(rowY);

    // ---- 复制到 DIB 并做 alpha 预乘 ----
    BitmapData bd;
    Rect lockR(0, 0, W, H);
    if (layer.LockBits(&lockR, ImageLockModeRead, PixelFormat32bppARGB, &bd) == Ok) {
        BYTE* src = (BYTE*)bd.Scan0;
        BYTE* dst = (BYTE*)pBits;
        int dstStride = W * 4;
        for (int row = 0; row < H; row++) {
            BYTE* sp2 = src + row * bd.Stride;
            BYTE* dp2 = dst + row * dstStride;
            for (int col = 0; col < W; col++) {
                BYTE B2 = sp2[0], G2 = sp2[1], R2 = sp2[2], A2 = sp2[3];
                dp2[0] = (BYTE)(B2 * A2 / 255);
                dp2[1] = (BYTE)(G2 * A2 / 255);
                dp2[2] = (BYTE)(R2 * A2 / 255);
                dp2[3] = A2;
                sp2 += 4; dp2 += 4;
            }
        }
        layer.UnlockBits(&bd);
    }

    // ---- 推送到分层窗口 ----
    RECT wr; GetWindowRect(hwnd, &wr);

    // ★ 防止卡片落在可视区域之外导致“什么都看不到”：
    //   配置里保存的窗口坐标可能来自另一台机器/另一种显示器布局（如笔记本外接副屏，
    //   x=2959），换到分辨率更小或单显示器的机器上时就完全跑到屏幕外，两种显示模式
    //   都会看不到任何内容。这里用虚拟屏幕边界把整张 W×H 位图夹回可见范围，必要时
    //   真正移动窗口（保持拖动/点击命中与绘制位置一致），从而自愈这种离屏状态。
    {
        int vx = GetSystemMetrics(SM_XVIRTUALSCREEN);
        int vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
        int vw = GetSystemMetrics(SM_CXVIRTUALSCREEN);
        int vh = GetSystemMetrics(SM_CYVIRTUALSCREEN);
        int nx = wr.left, ny = wr.top;
        if (nx + W > vx + vw) nx = vx + vw - W;   // 不越过右/下边缘
        if (ny + H > vy + vh) ny = vy + vh - H;
        if (nx < vx) nx = vx;                      // 不越过左/上边缘
        if (ny < vy) ny = vy;
        if (nx != wr.left || ny != wr.top) {
            SetWindowPos(hwnd, NULL, nx, ny, 0, 0,
                SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            wr.left = nx; wr.top = ny;
        }
    }

    POINT ptDst = { wr.left, wr.top };
    SIZE  sz = { W, H };
    POINT ptSrc = { 0, 0 };
    // 普通卡片沿用当前悬停淡入淡出的整体不透明度，避免定时重绘把隐藏中的卡片“闪回来”
    BLENDFUNCTION bf = { AC_SRC_OVER, 0, (BYTE)g_hoverAlpha, AC_SRC_ALPHA };
    UpdateLayeredWindow(hwnd, screen, &ptDst, &sz, memDC, &ptSrc, 0, &bf, ULW_ALPHA);

    // ---- 清理 ----
    SelectObject(memDC, oldbm);
    DeleteObject(hbm);
    DeleteDC(memDC);
    ReleaseDC(NULL, screen);
    delete famText;
    delete famHead;
    delete famNum;
}

// ============================================================================
//  提醒事项同步（Windows：Google Tasks）
//  TODO.txt 的「## 提醒事项」分组 ↔ Google Tasks 中同名列表，双向同步勾选、截止时间与增删改。
//  合并算法见 SyncEngine.h（与 macOS 版一致；苹果提醒事项只能在 macOS 上同步）。
//  Google 登录：OAuth 2.0 桌面应用流程——浏览器登录，本机 127.0.0.1 回环地址接收授权码（PKCE）。
//  refresh token 用 DPAPI 加密后存在 C:\ProgramData\DesktopTip\google_token。
// ============================================================================
static const char* SYNC_RECORDS_PATH = "C:\\ProgramData\\DesktopTip\\reminders";
static const char* GOOGLE_TOKEN_PATH = "C:\\ProgramData\\DesktopTip\\google_token";

static std::atomic<bool> g_syncRunning{ false };
static bool g_syncPending = false;
static bool g_googleLoginRunning = false;
static long long g_lastSyncAt = 0;
static std::wstring g_lastSyncError;
static fs::file_time_type g_syncSeenMTime{};

static std::string SyncW2U(const std::wstring& w) { return WideToUtf8(w); }
static std::wstring SyncU2W(const std::string& s) { return MbcToWide(s, CP_UTF8); }

static std::wstring SyncCleanText(std::wstring s)
{
    for (auto& c : s) if (c == L'\t' || c == L'\r' || c == L'\n') c = L' ';
    return TrimCopy(s);
}

// ---------------------------------------------------------------- 快照文件（与 macOS 同格式）
static std::vector<rsync::Record> LoadSyncRecords()
{
    std::vector<rsync::Record> out;
    std::ifstream f(SYNC_RECORDS_PATH, std::ios::binary);
    if (!f.is_open()) return out;
    std::string bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    for (const std::wstring& line : SplitLinesW(SyncU2W(bytes))) {
        std::vector<std::wstring> p;
        size_t st = 0;
        for (int k = 0; k < 5; ++k) {
            size_t t = line.find(L'\t', st);
            if (t == std::wstring::npos) break;
            p.push_back(line.substr(st, t - st)); st = t + 1;
        }
        if (p.size() != 5) continue;     // 旧版（单一列表）记录直接丢弃，按标题重新对应
        rsync::Record r;
        r.done = p[0] == L"1";
        r.due = _wtoi64(p[1].c_str());
        r.id[rsync::APPLE] = p[2];
        r.id[rsync::GOOGLE] = p[3];
        r.list = p[4];
        r.text = line.substr(st);
        out.push_back(r);
    }
    return out;
}

static void SaveSyncRecords(const std::vector<rsync::Record>& rs)
{
    std::wstring s;
    for (const auto& r : rs)
        s += std::wstring(r.done ? L"1" : L"0") + L"\t" + std::to_wstring(r.due) + L"\t" + r.id[0] + L"\t" + r.id[1] + L"\t" +
             SyncCleanText(r.list) + L"\t" + SyncCleanText(r.text) + L"\n";
    std::ofstream f(SYNC_RECORDS_PATH, std::ios::binary | std::ios::trunc);
    std::string b = SyncW2U(s);
    f.write(b.data(), (std::streamsize)b.size());
}

// ---------------------------------------------------------------- refresh token（DPAPI 加密）
static std::string LoadGoogleToken()
{
    std::ifstream f(GOOGLE_TOKEN_PATH, std::ios::binary);
    if (!f.is_open()) return "";
    std::string enc((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (enc.empty()) return "";
    DATA_BLOB in{ (DWORD)enc.size(), (BYTE*)enc.data() }, out{};
    if (!CryptUnprotectData(&in, NULL, NULL, NULL, NULL, 0, &out)) return "";
    std::string s((const char*)out.pbData, out.cbData);
    LocalFree(out.pbData);
    return s;
}

static void SaveGoogleToken(const std::string& tok)
{
    if (tok.empty()) { std::error_code ec; fs::remove(GOOGLE_TOKEN_PATH, ec); return; }
    DATA_BLOB in{ (DWORD)tok.size(), (BYTE*)tok.data() }, out{};
    if (!CryptProtectData(&in, L"DesktopTip Google", NULL, NULL, NULL, 0, &out)) return;
    std::ofstream f(GOOGLE_TOKEN_PATH, std::ios::binary | std::ios::trunc);
    f.write((const char*)out.pbData, out.cbData);
    LocalFree(out.pbData);
}

static bool GoogleSignedIn() { return !LoadGoogleToken().empty(); }
static bool SyncEnabled() { return g_syncGoogle && GoogleSignedIn(); }

// ---------------------------------------------------------------- 极简 JSON
struct JVal {
    enum T { NUL, BOOL, NUM, STR, ARR, OBJ } t = NUL;
    bool b = false; double n = 0; std::string s;
    std::vector<JVal> a;                 // 数组元素
    std::vector<std::string> keys;       // 对象：keys[i] ↔ a[i]
    const JVal* get(const char* k) const { if (t != OBJ) return nullptr; for (size_t i = 0; i < keys.size(); ++i) if (keys[i] == k) return &a[i]; return nullptr; }
    std::string str(const char* k) const { const JVal* v = get(k); return (v && v->t == STR) ? v->s : std::string(); }
};

static void JSkip(const std::string& s, size_t& i) { while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\r' || s[i] == '\n')) ++i; }

static void JAppendUtf8(std::string& out, unsigned cp)
{
    if (cp < 0x80) out += (char)cp;
    else if (cp < 0x800) { out += (char)(0xC0 | (cp >> 6)); out += (char)(0x80 | (cp & 0x3F)); }
    else if (cp < 0x10000) { out += (char)(0xE0 | (cp >> 12)); out += (char)(0x80 | ((cp >> 6) & 0x3F)); out += (char)(0x80 | (cp & 0x3F)); }
    else { out += (char)(0xF0 | (cp >> 18)); out += (char)(0x80 | ((cp >> 12) & 0x3F)); out += (char)(0x80 | ((cp >> 6) & 0x3F)); out += (char)(0x80 | (cp & 0x3F)); }
}

static bool JParse(const std::string& s, size_t& i, JVal& v, int depth = 0)
{
    if (depth > 64) return false;
    JSkip(s, i);
    if (i >= s.size()) return false;
    char c = s[i];
    if (c == '{') {
        v.t = JVal::OBJ; ++i; JSkip(s, i);
        if (i < s.size() && s[i] == '}') { ++i; return true; }
        while (true) {
            JVal k; if (!JParse(s, i, k, depth + 1) || k.t != JVal::STR) return false;
            JSkip(s, i); if (i >= s.size() || s[i] != ':') return false; ++i;
            JVal val; if (!JParse(s, i, val, depth + 1)) return false;
            v.keys.push_back(k.s); v.a.push_back(std::move(val));
            JSkip(s, i); if (i >= s.size()) return false;
            if (s[i] == ',') { ++i; continue; }
            if (s[i] == '}') { ++i; return true; }
            return false;
        }
    }
    if (c == '[') {
        v.t = JVal::ARR; ++i; JSkip(s, i);
        if (i < s.size() && s[i] == ']') { ++i; return true; }
        while (true) {
            JVal val; if (!JParse(s, i, val, depth + 1)) return false;
            v.a.push_back(std::move(val));
            JSkip(s, i); if (i >= s.size()) return false;
            if (s[i] == ',') { ++i; continue; }
            if (s[i] == ']') { ++i; return true; }
            return false;
        }
    }
    if (c == '"') {
        v.t = JVal::STR; ++i;
        while (i < s.size() && s[i] != '"') {
            if (s[i] != '\\') { v.s += s[i++]; continue; }
            if (++i >= s.size()) return false;
            char e = s[i++];
            switch (e) {
            case 'n': v.s += '\n'; break; case 't': v.s += '\t'; break; case 'r': v.s += '\r'; break;
            case 'b': v.s += '\b'; break; case 'f': v.s += '\f'; break;
            case 'u': {
                auto hex4 = [&](unsigned& out) -> bool {
                    if (i + 4 > s.size()) return false;
                    out = 0;
                    for (int k = 0; k < 4; ++k) {
                        char h = s[i + k];
                        int d = (h >= '0' && h <= '9') ? h - '0' : (h >= 'a' && h <= 'f') ? h - 'a' + 10 : (h >= 'A' && h <= 'F') ? h - 'A' + 10 : -1;
                        if (d < 0) return false;
                        out = out * 16 + (unsigned)d;
                    }
                    i += 4; return true;
                };
                unsigned cp; if (!hex4(cp)) return false;
                if (cp >= 0xD800 && cp < 0xDC00 && i + 6 <= s.size() && s[i] == '\\' && s[i + 1] == 'u') {
                    i += 2; unsigned lo; if (!hex4(lo)) return false;
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                }
                JAppendUtf8(v.s, cp);
                break;
            }
            default: v.s += e;
            }
        }
        if (i >= s.size()) return false;
        ++i; return true;
    }
    if (s.compare(i, 4, "true") == 0) { v.t = JVal::BOOL; v.b = true; i += 4; return true; }
    if (s.compare(i, 5, "false") == 0) { v.t = JVal::BOOL; i += 5; return true; }
    if (s.compare(i, 4, "null") == 0) { v.t = JVal::NUL; i += 4; return true; }
    size_t st = i;
    while (i < s.size() && (isdigit((unsigned char)s[i]) || s[i] == '-' || s[i] == '+' || s[i] == '.' || s[i] == 'e' || s[i] == 'E')) ++i;
    if (st == i) return false;
    v.t = JVal::NUM; v.n = atof(s.substr(st, i - st).c_str());
    return true;
}

static JVal JParseAll(const std::string& s) { JVal v; size_t i = 0; if (!JParse(s, i, v)) v = JVal(); return v; }

static std::string JQuote(const std::string& s)
{
    std::string o = "\"";
    for (unsigned char c : s) {
        if (c == '"') o += "\\\""; else if (c == '\\') o += "\\\\";
        else if (c < 0x20) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); o += b; }
        else o += (char)c;
    }
    return o + "\"";
}

static std::string UrlEncode(const std::string& s)
{
    std::string o; char b[4];
    for (unsigned char c : s) {
        if (isalnum(c) || c == '-' || c == '.' || c == '_' || c == '~') o += (char)c;
        else { snprintf(b, sizeof b, "%%%02X", c); o += b; }
    }
    return o;
}

// ---------------------------------------------------------------- HTTPS（WinHTTP）
struct HttpResult { int status = 0; std::string body; std::wstring error; };

static HttpResult HttpsRequest(const wchar_t* method, const wchar_t* host, const std::string& pathUtf8,
                               const std::wstring& headers, const std::string& body)
{
    HttpResult r;
    HINTERNET ses = WinHttpOpen(L"DesktopTip/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!ses) ses = WinHttpOpen(L"DesktopTip/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!ses) { r.error = L"无法初始化网络"; return r; }
    WinHttpSetTimeouts(ses, 15000, 15000, 30000, 30000);
    HINTERNET con = WinHttpConnect(ses, host, INTERNET_DEFAULT_HTTPS_PORT, 0);
    std::wstring path = SyncU2W(pathUtf8);
    HINTERNET req = con ? WinHttpOpenRequest(con, method, path.c_str(), NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE) : NULL;
    if (req && WinHttpSendRequest(req, headers.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : headers.c_str(), (DWORD)-1L,
                                  body.empty() ? WINHTTP_NO_REQUEST_DATA : (LPVOID)body.data(), (DWORD)body.size(), (DWORD)body.size(), 0)
        && WinHttpReceiveResponse(req, NULL)) {
        DWORD code = 0, sz = sizeof(code);
        WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &code, &sz, WINHTTP_NO_HEADER_INDEX);
        r.status = (int)code;
        DWORD avail = 0;
        while (WinHttpQueryDataAvailable(req, &avail) && avail > 0) {
            std::string chunk(avail, '\0');
            DWORD got = 0;
            if (!WinHttpReadData(req, &chunk[0], avail, &got) || got == 0) break;
            r.body.append(chunk.data(), got);
        }
    } else {
        r.error = L"网络请求失败（错误 " + std::to_wstring(GetLastError()) + L"）";
    }
    if (req) WinHttpCloseHandle(req);
    if (con) WinHttpCloseHandle(con);
    WinHttpCloseHandle(ses);
    return r;
}

// ---------------------------------------------------------------- Google OAuth + Tasks
struct SyncFail { std::wstring msg; };

struct GoogleClient {
    std::string clientId, clientSecret, access;
    long long accessExpiry = 0;

    void EnsureToken() {
        if (!access.empty() && NowEpoch() < accessExpiry) return;
        std::string rt = LoadGoogleToken();
        if (rt.empty()) throw SyncFail{ L"尚未登录 Google" };
        std::string body = "refresh_token=" + UrlEncode(rt) + "&client_id=" + UrlEncode(clientId) +
                           "&client_secret=" + UrlEncode(clientSecret) + "&grant_type=refresh_token";
        HttpResult r = HttpsRequest(L"POST", L"oauth2.googleapis.com", "/token", L"Content-Type: application/x-www-form-urlencoded\r\n", body);
        JVal j = JParseAll(r.body);
        std::string err = j.str("error");
        if (err == "invalid_grant") { SaveGoogleToken(""); throw SyncFail{ L"Google 授权已过期，请重新登录" }; }
        if (!err.empty()) throw SyncFail{ L"Google 令牌刷新失败：" + SyncU2W(err) };
        access = j.str("access_token");
        if (access.empty()) throw SyncFail{ r.error.empty() ? L"Google 令牌刷新失败（HTTP " + std::to_wstring(r.status) + L"）" : r.error };
        const JVal* ex = j.get("expires_in");
        accessExpiry = NowEpoch() + (ex ? (long long)ex->n : 0) - 60;
    }

    JVal Call(const wchar_t* method, const std::string& path, const std::string& body = "") {
        EnsureToken();
        std::wstring h = L"Authorization: Bearer " + SyncU2W(access) + L"\r\n";
        if (!body.empty()) h += L"Content-Type: application/json; charset=utf-8\r\n";
        HttpResult r = HttpsRequest(method, L"tasks.googleapis.com", "/tasks/v1/" + path, h, body);
        if (r.status >= 200 && r.status < 300) return r.body.empty() ? JVal() : JParseAll(r.body);
        JVal j = JParseAll(r.body);
        const JVal* e = j.get("error");
        std::string m = e ? e->str("message") : "";
        throw SyncFail{ L"Google Tasks 请求失败：" + (!m.empty() ? SyncU2W(m) : !r.error.empty() ? r.error : L"HTTP " + std::to_wstring(r.status)) };
    }

    // 全部任务列表：名称 → id（同名取第一个）
    std::unordered_map<std::wstring, std::string> Lists() {
        std::unordered_map<std::wstring, std::string> out;
        std::string token;
        do {
            JVal j = Call(L"GET", "users/@me/lists?maxResults=100" + (token.empty() ? "" : "&pageToken=" + UrlEncode(token)));
            if (const JVal* items = j.get("items"))
                for (const JVal& it : items->a) {
                    std::wstring t = SyncCleanText(SyncU2W(it.str("title")));
                    if (!it.str("id").empty() && !out.count(t)) out[t] = it.str("id");
                }
            token = j.str("nextPageToken");
        } while (!token.empty());
        return out;
    }

    std::string CreateList(const std::wstring& name) {
        JVal j = Call(L"POST", "users/@me/lists", "{\"title\":" + JQuote(SyncW2U(name)) + "}");
        if (j.str("id").empty()) throw SyncFail{ L"无法创建 Google 任务列表" };
        return j.str("id");
    }

    static long long DueFromGoogle(const std::string& s) {
        long long e = 0;
        if (s.size() >= 10 && ParseDueText(SyncU2W(s.substr(0, 10)), e)) return e;   // 只有日期：当天 23:59:59
        return 0;
    }
    static std::string DueToGoogle(long long due) {
        if (due == 0) return "null";
        std::tm t = LocalTm(due);
        char b[40]; snprintf(b, sizeof b, "\"%04d-%02d-%02dT00:00:00.000Z\"", t.tm_year + 1900, t.tm_mon + 1, t.tm_mday);
        return b;
    }

    std::vector<rsync::RemoteItem> Tasks(const std::string& list) {
        std::vector<rsync::RemoteItem> out;
        std::string token;
        do {
            JVal j = Call(L"GET", "lists/" + UrlEncode(list) + "/tasks?maxResults=100&showCompleted=true&showHidden=true" +
                                  (token.empty() ? "" : "&pageToken=" + UrlEncode(token)));
            if (const JVal* items = j.get("items")) for (const JVal& it : items->a) {
                const JVal* del = it.get("deleted");
                if (del && del->b) continue;
                if (!it.str("parent").empty()) continue;      // 子任务不参与
                rsync::RemoteItem r;
                r.id = SyncU2W(it.str("id"));
                r.title = SyncCleanText(SyncU2W(it.str("title")));
                if (r.id.empty() || r.title.empty()) continue;
                r.done = it.str("status") == "completed";
                r.due = DueFromGoogle(it.str("due"));
                out.push_back(r);
            }
            token = j.str("nextPageToken");
        } while (!token.empty());
        return out;
    }

    static std::string Body(const rsync::Values& v) {
        std::string b = "{\"title\":" + JQuote(SyncW2U(v.title)) + ",\"status\":\"" + (v.done ? "completed" : "needsAction") +
                        "\",\"due\":" + DueToGoogle(v.due);
        if (!v.done) b += ",\"completed\":null";
        return b + "}";
    }
    std::wstring Add(const std::string& list, const rsync::Values& v) { return SyncU2W(Call(L"POST", "lists/" + UrlEncode(list) + "/tasks", Body(v)).str("id")); }
    void Update(const std::string& list, const std::wstring& id, const rsync::Values& v) { Call(L"PATCH", "lists/" + UrlEncode(list) + "/tasks/" + UrlEncode(SyncW2U(id)), Body(v)); }
    void Delete(const std::string& list, const std::wstring& id) { Call(L"DELETE", "lists/" + UrlEncode(list) + "/tasks/" + UrlEncode(SyncW2U(id))); }
};

static std::string Base64Url(const unsigned char* p, size_t n)
{
    static const char* T = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    std::string o;
    for (size_t i = 0; i < n; i += 3) {
        unsigned v = p[i] << 16 | (i + 1 < n ? p[i + 1] << 8 : 0) | (i + 2 < n ? p[i + 2] : 0);
        o += T[(v >> 18) & 63]; o += T[(v >> 12) & 63];
        if (i + 1 < n) o += T[(v >> 6) & 63];
        if (i + 2 < n) o += T[v & 63];
    }
    return o;
}

static bool Sha256(const std::string& in, unsigned char out[32])
{
    BCRYPT_ALG_HANDLE alg = NULL; BCRYPT_HASH_HANDLE h = NULL;
    bool ok = BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, NULL, 0) == 0
           && BCryptCreateHash(alg, &h, NULL, 0, NULL, 0, 0) == 0
           && BCryptHashData(h, (PUCHAR)in.data(), (ULONG)in.size(), 0) == 0
           && BCryptFinishHash(h, out, 32, 0) == 0;
    if (h) BCryptDestroyHash(h);
    if (alg) BCryptCloseAlgorithmProvider(alg, 0);
    return ok;
}

static std::string QueryParam(const std::string& query, const std::string& key)
{
    size_t st = 0;
    while (st <= query.size()) {
        size_t amp = query.find('&', st); if (amp == std::string::npos) amp = query.size();
        std::string kv = query.substr(st, amp - st);
        size_t eq = kv.find('=');
        if (eq != std::string::npos && kv.substr(0, eq) == key) {
            std::string v = kv.substr(eq + 1), o;
            for (size_t i = 0; i < v.size(); ++i) {
                if (v[i] == '+') o += ' ';
                else if (v[i] == '%' && i + 2 < v.size()) { o += (char)strtol(v.substr(i + 1, 2).c_str(), nullptr, 16); i += 2; }
                else o += v[i];
            }
            return o;
        }
        st = amp + 1;
    }
    return "";
}

// 在后台线程调用：打开浏览器登录，等待回调，换取并保存 refresh token
static void GoogleLogin(const std::string& clientId, const std::string& clientSecret)
{
    unsigned char rnd[32], hash[32];
    if (BCryptGenRandom(NULL, rnd, sizeof rnd, BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) throw SyncFail{ L"无法生成随机数" };
    std::string verifier = Base64Url(rnd, sizeof rnd);
    if (!Sha256(verifier, hash)) throw SyncFail{ L"无法计算校验值" };
    std::string challenge = Base64Url(hash, sizeof hash);
    BCryptGenRandom(NULL, rnd, 16, BCRYPT_USE_SYSTEM_PREFERRED_RNG);
    std::string state = Base64Url(rnd, 16);

    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) throw SyncFail{ L"无法初始化网络" };
    struct WsaGuard { SOCKET s = INVALID_SOCKET; ~WsaGuard() { if (s != INVALID_SOCKET) closesocket(s); WSACleanup(); } } g;
    g.s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    sockaddr_in addr{}; addr.sin_family = AF_INET; addr.sin_port = 0; addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    int alen = sizeof addr;
    if (g.s == INVALID_SOCKET || ::bind(g.s, (sockaddr*)&addr, sizeof addr) != 0 || ::listen(g.s, 1) != 0 ||
        getsockname(g.s, (sockaddr*)&addr, &alen) != 0) throw SyncFail{ L"无法监听本机端口" };
    std::string redirect = "http://127.0.0.1:" + std::to_string(ntohs(addr.sin_port));

    std::string url = "https://accounts.google.com/o/oauth2/v2/auth?client_id=" + UrlEncode(clientId) +
        "&redirect_uri=" + UrlEncode(redirect) + "&response_type=code&scope=" + UrlEncode("https://www.googleapis.com/auth/tasks") +
        "&access_type=offline&prompt=consent&code_challenge=" + challenge + "&code_challenge_method=S256&state=" + state;
    ShellExecuteW(NULL, L"open", SyncU2W(url).c_str(), NULL, NULL, SW_SHOWNORMAL);

    std::string code, err;
    ULONGLONG deadline = GetTickCount64() + 300000;
    while (code.empty() && err.empty()) {
        ULONGLONG now = GetTickCount64();
        if (now >= deadline) throw SyncFail{ L"等待浏览器登录超时" };
        fd_set fds; FD_ZERO(&fds); FD_SET(g.s, &fds);
        timeval tv{ (long)((deadline - now) / 1000), 0 };
        if (select(0, &fds, NULL, NULL, &tv) <= 0) throw SyncFail{ L"等待浏览器登录超时" };
        SOCKET c = accept(g.s, NULL, NULL);
        if (c == INVALID_SOCKET) continue;
        char buf[8192]; int n = recv(c, buf, sizeof buf - 1, 0);
        std::string req = n > 0 ? std::string(buf, n) : "";
        std::string msg = "已收到，可以关闭此页面并回到 DesktopTip。";
        if (req.rfind("GET ", 0) == 0) {
            size_t sp = req.find(' ', 4);
            std::string path = req.substr(4, sp == std::string::npos ? std::string::npos : sp - 4);
            size_t q = path.find('?');
            std::string query = q == std::string::npos ? "" : path.substr(q + 1);
            if (!QueryParam(query, "error").empty()) { err = QueryParam(query, "error"); msg = "授权未完成：" + err; }
            else if (QueryParam(query, "state") == state && !QueryParam(query, "code").empty()) code = QueryParam(query, "code");
        }
        std::string html = "<!DOCTYPE html><meta charset=utf-8><title>DesktopTip</title><body style='font:16px \"Microsoft YaHei UI\",sans-serif;padding:40px'><p>" + msg + "</p>";
        std::string resp = "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nConnection: close\r\nContent-Length: " +
                           std::to_string(html.size()) + "\r\n\r\n" + html;
        send(c, resp.data(), (int)resp.size(), 0);
        closesocket(c);
    }
    if (!err.empty()) throw SyncFail{ L"Google 授权未完成（" + SyncU2W(err) + L"）" };

    std::string body = "code=" + UrlEncode(code) + "&client_id=" + UrlEncode(clientId) + "&client_secret=" + UrlEncode(clientSecret) +
                       "&redirect_uri=" + UrlEncode(redirect) + "&grant_type=authorization_code&code_verifier=" + verifier;
    HttpResult r = HttpsRequest(L"POST", L"oauth2.googleapis.com", "/token", L"Content-Type: application/x-www-form-urlencoded\r\n", body);
    JVal j = JParseAll(r.body);
    std::string rt = j.str("refresh_token");
    if (rt.empty()) {
        std::string d = j.str("error_description");
        throw SyncFail{ L"换取令牌失败：" + (!d.empty() ? SyncU2W(d) : !r.error.empty() ? r.error : L"HTTP " + std::to_wstring(r.status)) };
    }
    SaveGoogleToken(rt);
}

// ---------------------------------------------------------------- TODO 文件中的同步分组
// 每个一级分组（## 名称）对应一个同名列表；不在分组里的待办对应默认列表
struct SyncBucket { std::wstring name; std::vector<rsync::LocalItem> items; int insertAt = 0; };

// 按出现顺序返回各分组；insertAt = 从手机新建的条目插入的位置（该分组最后一条待办之后）
static std::vector<SyncBucket> ScanSyncBuckets(const std::vector<std::wstring>& lines, const std::wstring& defaultList)
{
    std::vector<SyncBucket> bs;
    std::unordered_map<std::wstring, int> index;
    auto bucket = [&](const std::wstring& name, int insertAt) -> int {
        auto f = index.find(name);
        if (f != index.end()) return f->second;
        SyncBucket b; b.name = name; b.insertAt = insertAt;
        bs.push_back(b); index[name] = (int)bs.size() - 1;
        return (int)bs.size() - 1;
    };
    bool inGroup = false;
    std::wstring current;
    int firstGroupLine = -1;
    for (int i = 0; i < (int)lines.size(); ++i) {
        LineInfo L = ParseLine(lines[i]);
        if (L.kind == LK_HEADING) inGroup = false;
        else if (L.kind == LK_GROUP_END) { if (L.level <= 1) inGroup = false; }
        else if (L.kind == LK_GROUP) {
            if (L.level <= 1) {
                current = SyncCleanText(L.text); inGroup = true;
                if (firstGroupLine < 0) firstGroupLine = i;
                bucket(current, i + 1);
            }
        } else if (L.kind == LK_TODO) {
            std::wstring t = TrimCopy(L.text);
            if (t.empty() || t.find(L"{{") != std::wstring::npos) continue;
            int k = bucket(inGroup ? current : defaultList, i);
            rsync::LocalItem it; it.line = i; it.text = t; it.done = L.ok; it.due = L.hasDue ? L.due : 0;
            bs[k].items.push_back(it);
            bs[k].insertAt = i + 1;
        }
    }
    if (!index.count(defaultList)) {
        // 没有未分组的待办：新条目放在第一个分组之前（没有分组就放到文件末尾）
        int pos = firstGroupLine >= 0 ? firstGroupLine : (int)lines.size();
        while (pos > 0 && TrimCopy(lines[pos - 1]).empty()) --pos;
        bucket(defaultList, pos);
    }
    return bs;
}

static void FillSyncLine(LineInfo& L, const rsync::Values& v)
{
    L.text = SyncCleanText(v.title); L.ok = v.done;
    if (v.due > 0) { L.hasDue = true; L.due = v.due; }
    else { L.hasDue = false; L.cd = false; }   // 远端清掉了截止日期：开始时间与周期提醒保留
}

// OP_ADD 的 line 字段是插入位置
static std::vector<std::wstring> ApplySyncLocalOps(const std::vector<std::wstring>& lines, const std::vector<rsync::LocalOp>& ops)
{
    std::unordered_map<int, rsync::Values> updates;
    std::unordered_map<int, std::vector<std::wstring>> adds;
    std::vector<bool> del(lines.size(), false);
    for (const auto& op : ops) {
        if (op.kind == rsync::OP_UPDATE) updates[op.line] = op.v;
        else if (op.kind == rsync::OP_DELETE) { if (op.line >= 0 && op.line < (int)lines.size()) del[op.line] = true; }
        else { LineInfo L; L.kind = LK_TODO; L.lead = L"- "; FillSyncLine(L, op.v); adds[op.line].push_back(FormatLine(L)); }
    }
    std::vector<std::wstring> out;
    for (int i = 0; i <= (int)lines.size(); ++i) {
        auto a = adds.find(i);
        if (a != adds.end()) out.insert(out.end(), a->second.begin(), a->second.end());
        if (i == (int)lines.size() || del[i]) continue;
        auto u = updates.find(i);
        if (u != updates.end()) { LineInfo L = ParseLine(lines[i]); FillSyncLine(L, u->second); out.push_back(FormatLine(L)); }
        else out.push_back(lines[i]);
    }
    return out;
}

static long long SyncDayKey(long long e) { std::tm t = LocalTm(e); return (t.tm_year + 1900) * 10000LL + (t.tm_mon + 1) * 100 + t.tm_mday; }
static long long SyncWithDay(long long dayFrom, long long timeFrom)
{
    std::tm d = LocalTm(dayFrom), t = LocalTm(timeFrom);
    return LocalEpoch(d.tm_year + 1900, d.tm_mon + 1, d.tm_mday, t.tm_hour, t.tm_min, t.tm_sec);
}

// ---------------------------------------------------------------- 一次完整的同步（后台线程）
struct SyncJob { std::string todoPath, clientId, clientSecret; std::wstring list; };

static std::wstring RunSync(const SyncJob& job, bool& retry)
{
    retry = false;
    std::vector<std::wstring> errors;
    auto joined = [&]() { std::wstring s; for (auto& e : errors) { if (!s.empty()) s += L"；"; s += e; } return s; };

    std::string original;
    {
        std::ifstream f(job.todoPath, std::ios::binary);
        if (!f.is_open()) return L"读不到 TODO 文件";
        original.assign((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    }
    std::vector<std::wstring> lines = SplitLinesW(DecodeAutoToUtf16(original));
    std::vector<SyncBucket> buckets = ScanSyncBuckets(lines, job.list);
    std::vector<rsync::Record> all = LoadSyncRecords();

    GoogleClient gc; gc.clientId = job.clientId; gc.clientSecret = job.clientSecret;
    std::unordered_map<std::wstring, std::string> lists;
    try { lists = gc.Lists(); } catch (const SyncFail& e) { errors.push_back(e.msg); return joined(); }

    auto inBuckets = [&](const std::wstring& n) { for (auto& b : buckets) if (b.name == n) return true; return false; };
    std::vector<rsync::Record> newRecords;
    for (auto& r : all) if (!inBuckets(r.list)) newRecords.push_back(r);   // 分组已不存在的记录原样保留
    std::vector<rsync::LocalOp> localOps;
    bool opFailed = false;   // 有远端操作失败时不保存快照，下一轮重新合并

    for (const SyncBucket& b : buckets) {
        rsync::Input in;
        in.local = b.items;
        for (auto& r : all) if (r.list == b.name) in.records.push_back(r);
        std::string listId;
        try {
            auto f = lists.find(b.name);
            if (f != lists.end()) listId = f->second;
            else if (!b.items.empty()) { listId = gc.CreateList(b.name); lists[b.name] = listId; }
            if (!listId.empty()) { in.remote[rsync::GOOGLE] = gc.Tasks(listId); in.sideOn[rsync::GOOGLE] = true; }
        } catch (const SyncFail& e) { errors.push_back(e.msg); }
        if (!in.sideOn[rsync::GOOGLE]) { newRecords.insert(newRecords.end(), in.records.begin(), in.records.end()); continue; }

        rsync::Plan plan = rsync::PlanSync(in, SyncDayKey, SyncWithDay);
        try {
            for (const auto& op : plan.remote[rsync::GOOGLE]) {
                if (op.kind == rsync::OP_ADD) plan.records[op.record].id[rsync::GOOGLE] = gc.Add(listId, op.v);
                else if (op.kind == rsync::OP_UPDATE) gc.Update(listId, op.id, op.v);
                else gc.Delete(listId, op.id);
            }
        } catch (const SyncFail& e) { errors.push_back(e.msg); opFailed = true; }
        for (auto r : plan.records) { r.list = b.name; newRecords.push_back(r); }
        for (auto op : plan.local) { if (op.kind == rsync::OP_ADD) op.line = b.insertAt; localOps.push_back(op); }
    }

    if (!localOps.empty()) {
        std::vector<std::wstring> out = ApplySyncLocalOps(lines, localOps);
        std::lock_guard<std::mutex> lk(g_syncFileMutex);
        std::ifstream f(job.todoPath, std::ios::binary);
        std::string now((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        f.close();
        if (now != original) { retry = true; return joined(); }    // 期间文件被改过：下一轮重新合并
        std::ofstream o(job.todoPath, std::ios::binary | std::ios::trunc);
        if (!o.is_open()) { retry = true; return joined(); }
        for (size_t i = 0; i < out.size(); ++i) {
            std::string bb = WideToUtf8(out[i]);
            o.write(bb.data(), (std::streamsize)bb.size());
            if (i + 1 < out.size()) o.write("\n", 1);
        }
    }
    if (!opFailed) SaveSyncRecords(newRecords);
    return joined();
}

static void SyncNow(HWND hwnd)
{
    if (!SyncEnabled()) return;
    if (g_syncRunning) { g_syncPending = true; return; }
    g_syncRunning = true;
    SyncJob job{ TODO_PATH, g_googleClientId, g_googleClientSecret, g_syncList };
    std::thread([hwnd, job]() {
        bool retry = false;
        std::wstring err = RunSync(job, retry);
        PostMessageW(hwnd, WM_SYNC_DONE, retry ? 1 : 0, (LPARAM)new std::wstring(err));
    }).detach();
}

static void SyncSoon(HWND hwnd, UINT ms = 3000)
{
    if (SyncEnabled()) SetTimer(hwnd, TIMER_SYNC_SOON, ms, nullptr);
}

static void SyncReschedule(HWND hwnd)
{
    SetTimer(hwnd, TIMER_SYNC, (UINT)(std::max)(1, g_syncEvery) * 60000u, nullptr);
}

// TODO 文件被外部改动（编辑器保存 / 网盘同步）时，稍后同步一次
static void SyncCheckFileChanged(HWND hwnd)
{
    std::error_code ec;
    auto t = fs::last_write_time(TODO_PATH, ec);
    if (ec) return;
    if (g_syncSeenMTime != fs::file_time_type{} && t != g_syncSeenMTime) SyncSoon(hwnd);
    g_syncSeenMTime = t;
}

static void GoogleLoginAsync(HWND hwnd)
{
    if (g_googleLoginRunning) return;
    g_googleLoginRunning = true;
    std::string id = g_googleClientId, secret = g_googleClientSecret;
    std::thread([hwnd, id, secret]() {
        std::wstring err;
        try { GoogleLogin(id, secret); } catch (const SyncFail& e) { err = e.msg; }
        PostMessageW(hwnd, WM_GOOGLE_LOGIN_DONE, 0, (LPARAM)new std::wstring(err));
    }).detach();
}

static void GoogleSignOut()
{
    std::string rt = LoadGoogleToken();
    SaveGoogleToken("");
    auto rs = LoadSyncRecords();
    for (auto& r : rs) r.id[rsync::GOOGLE].clear();    // 下次登录（可能换了账号）时按标题重新对应
    SaveSyncRecords(rs);
    if (!rt.empty()) std::thread([rt]() {
        HttpsRequest(L"POST", L"oauth2.googleapis.com", "/revoke", L"Content-Type: application/x-www-form-urlencoded\r\n", "token=" + UrlEncode(rt));
    }).detach();
}

static std::wstring SyncStatusText()
{
    if (g_googleLoginRunning) return L"正在等待浏览器登录…";
    if (g_syncRunning) return L"正在同步…";
    if (!g_lastSyncError.empty()) {
        std::wstring e = g_lastSyncError;
        if (e.size() > 40) e = e.substr(0, 40) + L"…";
        return L"⚠ " + e;
    }
    if (g_lastSyncAt) {
        std::tm t = LocalTm(g_lastSyncAt);
        wchar_t b[40]; swprintf(b, 40, L"上次同步：%02d:%02d", t.tm_hour, t.tm_min);
        return b;
    }
    return SyncEnabled() ? L"尚未同步" : L"未开启同步";
}

// ---------------------------------------------------------------- 同步设置对话框
#define IDC_SYNC_EDIT_FIRST 3001   // 3001..3006
#define IDC_SYNC_SAVE 3010
#define IDC_SYNC_SAVE_LOGIN 3011

struct SyncDlgState {
    double k = 1; HFONT font = NULL, fontBold = NULL, fontSmall = NULL;
    HWND edits[6] = {};
    std::wstring vals[6];
    int result = 0;   // 0 取消，1 保存，2 保存并登录
};

static LRESULT CALLBACK SyncDialogProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    SyncDlgState* s = (SyncDlgState*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg) {
    case WM_CREATE: {
        s = (SyncDlgState*)((CREATESTRUCTW*)lParam)->lpCreateParams;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)s);
        HINSTANCE hi = GetModuleHandle(NULL);
        double k = s->k;
        auto X = [k](int v) { return (int)(v * k + 0.5); };
        auto mk = [&](DWORD ex, const wchar_t* cls, const wchar_t* text, DWORD style, int x, int y, int w, int h, int id, HFONT f) {
            HWND c = CreateWindowExW(ex, cls, text, WS_CHILD | WS_VISIBLE | style, X(x), X(y), X(w), X(h), hwnd, (HMENU)(INT_PTR)id, hi, NULL);
            SendMessageW(c, WM_SETFONT, (WPARAM)f, TRUE);
            return c;
        };
        const int W = 440, P = 22;
        int y = 16;
        mk(0, L"STATIC", L"同步设置", 0, P, y, W - 2 * P, 24, 0, s->fontBold);
        y += 28;
        mk(0, L"STATIC", L"Google Tasks：TODO 中每个一级分组（## 名称）对应同名列表，不在分组里的待办对应下面的默认列表；需要你自己的 Google OAuth 客户端（桌面应用类型），步骤见 README。网页看板：整个 TODO 文件与服务器上的看板页面双向同步，令牌在服务器数据目录的 token 文件里。",
           SS_NOPREFIX, P, y, W - 2 * P, 58, 0, s->fontSmall);
        y += 64;
        static const wchar_t* labels[6] = { L"未分组待办对应的列表名", L"自动同步间隔（分钟）", L"Google OAuth 客户端 ID", L"Google OAuth 客户端密钥", L"网页看板地址", L"网页看板令牌" };
        for (int i = 0; i < 6; ++i) {
            mk(0, L"STATIC", labels[i], 0, P, y, W - 2 * P, 20, 0, s->font);
            y += 22;
            s->edits[i] = mk(WS_EX_CLIENTEDGE, L"EDIT", s->vals[i].c_str(), WS_TABSTOP | ES_AUTOHSCROLL | ((i == 3 || i == 5) ? ES_PASSWORD : 0),
                             P, y, W - 2 * P, 28, IDC_SYNC_EDIT_FIRST + i, s->font);
            y += 38;
        }
        y += 6;
        mk(0, L"BUTTON", L"保存", WS_TABSTOP | BS_DEFPUSHBUTTON, P, y, 90, 32, IDC_SYNC_SAVE, s->font);
        mk(0, L"BUTTON", L"保存并登录 Google", WS_TABSTOP, P + 100, y, 170, 32, IDC_SYNC_SAVE_LOGIN, s->font);
        mk(0, L"BUTTON", L"取消", WS_TABSTOP, W - P - 90, y, 90, 32, IDCANCEL, s->font);
        SetFocus(s->edits[0]);
        return 0;
    }
    case WM_CTLCOLORSTATIC:
        SetBkColor((HDC)wParam, RGB(255, 255, 255));
        return (LRESULT)GetStockObject(WHITE_BRUSH);
    case WM_COMMAND: {
        int id = LOWORD(wParam);
        if (id == IDC_SYNC_SAVE || id == IDOK || id == IDC_SYNC_SAVE_LOGIN) {
            for (int i = 0; i < 6; ++i) {
                wchar_t buf[1024] = { 0 };
                GetWindowTextW(s->edits[i], buf, 1024);
                s->vals[i] = TrimCopy(buf);
            }
            s->result = id == IDC_SYNC_SAVE_LOGIN ? 2 : 1;
            DestroyWindow(hwnd);
            return 0;
        }
        if (id == IDCANCEL) { DestroyWindow(hwnd); return 0; }
        break;
    }
    case WM_CLOSE: DestroyWindow(hwnd); return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

// 返回 0 取消，1 保存，2 保存并登录
static int ShowSyncSettings(HWND owner)
{
    static bool registered = false;
    if (!registered) {
        WNDCLASSW wc = { 0 };
        wc.lpfnWndProc = SyncDialogProc;
        wc.hInstance = GetModuleHandle(NULL);
        wc.lpszClassName = L"DesktopTipSyncDialog";
        wc.hCursor = LoadCursor(NULL, IDC_ARROW);
        wc.hbrBackground = (HBRUSH)GetStockObject(WHITE_BRUSH);
        wc.hIcon = LoadIcon(GetModuleHandle(NULL), MAKEINTRESOURCE(IDI_DESKTOPTIP));
        RegisterClassW(&wc);
        registered = true;
    }
    SyncDlgState st;
    HDC sdc = GetDC(NULL);
    st.k = (std::max)(1.0, GetDeviceCaps(sdc, LOGPIXELSY) / 96.0);
    ReleaseDC(NULL, sdc);
    st.font = CreateFontW(-(int)(14 * st.k), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Microsoft YaHei UI");
    st.fontBold = CreateFontW(-(int)(17 * st.k), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Microsoft YaHei UI");
    st.fontSmall = CreateFontW(-(int)(12.5 * st.k), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Microsoft YaHei UI");
    st.vals[0] = g_syncList;
    st.vals[1] = std::to_wstring(g_syncEvery);
    st.vals[2] = SyncU2W(g_googleClientId);
    st.vals[3] = SyncU2W(g_googleClientSecret);
    st.vals[4] = SyncU2W(g_boardUrl);
    st.vals[5] = SyncU2W(g_boardToken);

    int clientH = 16 + 28 + 64 + 6 * 60 + 6 + 32 + 20;
    RECT rc = { 0, 0, (LONG)(440 * st.k), (LONG)(clientH * st.k) };
    DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
    DWORD ex = WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_DLGMODALFRAME;
    AdjustWindowRectEx(&rc, style, FALSE, ex);
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    RECT wa;
    SystemParametersInfo(SPI_GETWORKAREA, 0, &wa, 0);
    HWND dlg = CreateWindowExW(ex, L"DesktopTipSyncDialog", L"同步设置", style,
        wa.left + ((wa.right - wa.left) - w) / 2, wa.top + ((wa.bottom - wa.top) - h) / 2, w, h, owner, NULL, GetModuleHandle(NULL), &st);
    if (dlg) {
        ShowWindow(dlg, SW_SHOW);
        SetForegroundWindow(dlg);
        if (owner) EnableWindow(owner, FALSE);
        MSG msg; BOOL gm = TRUE;
        while (IsWindow(dlg) && (gm = GetMessageW(&msg, NULL, 0, 0)) > 0) {
            if (!IsDialogMessageW(dlg, &msg)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
        }
        if (owner) EnableWindow(owner, TRUE);
        if (gm == 0) PostQuitMessage((int)msg.wParam);
    }
    DeleteObject(st.font); DeleteObject(st.fontBold); DeleteObject(st.fontSmall);
    if (st.result) {
        if (!st.vals[0].empty()) g_syncList = st.vals[0];
        int every = _wtoi(st.vals[1].c_str());
        if (every > 0) g_syncEvery = (std::min)(1440, every);
        g_googleClientId = SyncW2U(st.vals[2]);
        g_googleClientSecret = SyncW2U(st.vals[3]);
        std::string url = SyncW2U(st.vals[4]);
        while (!url.empty() && url.back() == '/') url.pop_back();
        if (!url.empty()) g_boardUrl = url;
        g_boardToken = SyncW2U(st.vals[5]);
    }
    return st.result;
}

static void StartGoogleSignIn(HWND hwnd)
{
    if (g_googleClientId.empty() || g_googleClientSecret.empty()) {
        int r = ShowSyncSettings(hwnd);
        if (!r) return;
        confWrite();
        SyncReschedule(hwnd);
        if (g_googleClientId.empty() || g_googleClientSecret.empty()) {
            MessageBoxW(hwnd, L"请先填写 Google OAuth 客户端 ID 和密钥。", L"DesktopTip", MB_OK | MB_ICONINFORMATION);
            return;
        }
    }
    GoogleLoginAsync(hwnd);
}

// ---------------------------------------------------------------- 网页看板同步
// 整个 TODO 文件与服务器双向同步：本地保存上次同步后的全文（base）与版本号；
// 本地有改动就连同 base 的版本号一起提交，服务器做三方合并后返回最新全文，本地再写回。
static const char* BOARD_STATE_PATH = "C:\\ProgramData\\DesktopTip\\board";
static std::atomic<bool> g_boardRunning{ false };
static bool g_boardPending = false;
static long long g_boardLastAt = 0;
static std::wstring g_boardError;
static fs::file_time_type g_boardSeenMTime{};

static bool BoardEnabled() { return g_boardSync && !g_boardToken.empty() && !g_boardUrl.empty(); }

static std::string BoardNormalize(const std::string& bytes)
{
    std::string u = WideToUtf8(DecodeAutoToUtf16(bytes));
    std::string o; o.reserve(u.size());
    for (size_t i = 0; i < u.size(); ++i) {
        if (u[i] == '\r') { o += '\n'; if (i + 1 < u.size() && u[i + 1] == '\n') ++i; }
        else o += u[i];
    }
    return o;
}

static void LoadBoardState(long long& rev, std::string& base)
{
    rev = 0; base.clear();
    std::ifstream f(BOARD_STATE_PATH, std::ios::binary);
    if (!f.is_open()) return;
    std::string all((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    size_t nl = all.find('\n');
    if (nl == std::string::npos) return;
    rev = atoll(all.substr(0, nl).c_str());
    base = all.substr(nl + 1);
}

static void SaveBoardState(long long rev, const std::string& base)
{
    std::error_code ec;
    fs::create_directories(TIMERS_DIR, ec);
    std::ofstream f(BOARD_STATE_PATH, std::ios::binary | std::ios::trunc);
    if (!f.is_open()) return;
    std::string head = std::to_string(rev) + "\n";
    f.write(head.data(), (std::streamsize)head.size());
    f.write(base.data(), (std::streamsize)base.size());
}

// https://host[/前缀] → host 与前缀
static bool SplitBoardUrl(const std::string& url, std::wstring& host, std::string& prefix)
{
    std::string u = url;
    if (u.compare(0, 8, "https://") != 0) return false;
    u = u.substr(8);
    size_t sl = u.find('/');
    host = SyncU2W(sl == std::string::npos ? u : u.substr(0, sl));
    prefix = sl == std::string::npos ? "" : u.substr(sl);
    while (!prefix.empty() && prefix.back() == '/') prefix.pop_back();
    return !host.empty();
}

struct BoardJob { std::string todoPath, url, token; };

// 单向：取看板当前版本，与本机不同就以它为基准提交本机全文（基准 = 最新版，服务器不会合并，直接采用）。从不改写本地文件
static std::wstring RunBoardMirror(const BoardJob& job)
{
    std::wstring host; std::string prefix;
    if (!SplitBoardUrl(job.url, host, prefix)) return L"网页看板地址应以 https:// 开头";
    std::string local, deadlines;
    {
        std::ifstream f(job.todoPath, std::ios::binary);
        if (!f.is_open()) return L"读不到 TODO 文件";
        local = BoardNormalize(std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>()));
    }
    if (local.find_first_not_of(" \t\n") == std::string::npos) return L"TODO 文件是空的，已跳过同步";
    {
        std::ifstream f(DUES_PATH, std::ios::binary);
        if (f.is_open()) deadlines.assign((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    }
    std::wstring h = L"Authorization: Bearer " + SyncU2W(job.token) + L"\r\nContent-Type: application/json; charset=utf-8\r\n";
    long long rev = 0; std::string remote; bool fetched = false;
    for (int i = 0; i < 4 && (!fetched || remote != local); ++i) {   // 第一次只取当前全文；期间又有人提交就以新版本为基准再来
        std::string body = "{\"base_rev\":" + std::to_string(rev) + ",\"device\":\"windows\",\"mirror\":true,\"text\":" +
                           (fetched ? JQuote(local) : std::string("null")) + ",\"deadlines\":" + JQuote(WideToUtf8(DecodeAutoToUtf16(deadlines))) + "}";
        HttpResult r = HttpsRequest(L"POST", host.c_str(), prefix + "/api/sync", h, body);
        if (r.status == 401) return L"网页看板令牌无效";
        if (r.status < 200 || r.status >= 300) return !r.error.empty() ? r.error : L"网页看板请求失败（HTTP " + std::to_wstring(r.status) + L"）";
        JVal j = JParseAll(r.body);
        const JVal* jr = j.get("rev");
        const JVal* jt = j.get("text");
        if (!jr || !jt || jt->t != JVal::STR) return L"网页看板返回的内容无法识别";
        rev = (long long)jr->n; remote = jt->s; fetched = true;
    }
    if (remote != local) return L"网页看板暂时无法与本机一致，稍后重试";
    SaveBoardState(rev, local);
    return L"";
}

// 后台线程执行；返回错误说明（空 = 成功）。wrote = 是否改写了本地文件
static std::wstring RunBoardSync(const BoardJob& job, bool& retry, bool& wrote)
{
    retry = false; wrote = false;
    std::wstring host; std::string prefix;
    if (!SplitBoardUrl(job.url, host, prefix)) return L"网页看板地址应以 https:// 开头";
    std::string original;
    {
        std::ifstream f(job.todoPath, std::ios::binary);
        if (!f.is_open()) return L"读不到 TODO 文件";
        original.assign((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    }
    std::string local = BoardNormalize(original);
    long long rev = 0; std::string base;
    LoadBoardState(rev, base);
    bool changed = (rev == 0) || local != base;
    std::string deadlines;
    {
        std::ifstream f(DUES_PATH, std::ios::binary);
        if (f.is_open()) deadlines.assign((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    }
    std::string body = "{\"base_rev\":" + std::to_string(rev) + ",\"device\":\"windows\",\"mirror\":false,\"text\":" +
                       (changed ? JQuote(local) : std::string("null")) + ",\"deadlines\":" + JQuote(WideToUtf8(DecodeAutoToUtf16(deadlines))) + "}";
    std::wstring h = L"Authorization: Bearer " + SyncU2W(job.token) + L"\r\nContent-Type: application/json; charset=utf-8\r\n";
    HttpResult r = HttpsRequest(L"POST", host.c_str(), prefix + "/api/sync", h, body);
    if (r.status == 401) return L"网页看板令牌无效";
    if (r.status < 200 || r.status >= 300) return !r.error.empty() ? r.error : L"网页看板请求失败（HTTP " + std::to_wstring(r.status) + L"）";
    JVal j = JParseAll(r.body);
    const JVal* jr = j.get("rev");
    const JVal* jt = j.get("text");
    if (!jr || !jt || jt->t != JVal::STR) return L"网页看板返回的内容无法识别";
    long long newRev = (long long)jr->n;
    const std::string& remote = jt->s;
    if (remote != local) {
        std::lock_guard<std::mutex> lk(g_syncFileMutex);
        std::ifstream f(job.todoPath, std::ios::binary);
        std::string now((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        f.close();
        if (BoardNormalize(now) != local) { retry = true; return L""; }   // 期间文件又被改过：下一轮再合并
        std::ofstream o(job.todoPath, std::ios::binary | std::ios::trunc);
        if (!o.is_open()) { retry = true; return L"无法写入 TODO 文件"; }
        o.write(remote.data(), (std::streamsize)remote.size());
        wrote = true;
    }
    SaveBoardState(newRev, remote);
    return L"";
}

static void BoardSyncNow(HWND hwnd)
{
    if (!BoardEnabled()) return;
    if (g_boardRunning) { g_boardPending = true; return; }
    g_boardRunning = true;
    BoardJob job{ TODO_PATH, g_boardUrl, g_boardToken };
    bool oneWay = g_syncOneWay;
    std::thread([hwnd, job, oneWay]() {
        bool retry = false, wrote = false;
        std::wstring err = oneWay ? RunBoardMirror(job) : RunBoardSync(job, retry, wrote);
        PostMessageW(hwnd, WM_BOARD_DONE, (retry ? 1 : 0) | (wrote ? 2 : 0), (LPARAM)new std::wstring(err));
    }).detach();
}

static void BoardSoon(HWND hwnd, UINT ms = 2000)
{
    if (BoardEnabled()) SetTimer(hwnd, TIMER_BOARD_SOON, ms, nullptr);
}

static void BoardReschedule(HWND hwnd)
{
    SetTimer(hwnd, TIMER_BOARD, 60000, nullptr);   // 每分钟拉取一次网页上的改动
}

static void BoardCheckFileChanged(HWND hwnd)
{
    std::error_code ec;
    auto t = fs::last_write_time(TODO_PATH, ec);
    if (ec) return;
    if (g_boardSeenMTime != fs::file_time_type{} && t != g_boardSeenMTime) BoardSoon(hwnd);
    g_boardSeenMTime = t;
}

static std::wstring BoardStatusText()
{
    if (!g_boardSync) return L"网页看板：未开启";
    if (g_boardToken.empty()) return L"网页看板：请在同步设置中填写令牌";
    if (g_boardRunning) return L"网页看板：正在同步…";
    if (!g_boardError.empty()) {
        std::wstring e = g_boardError;
        if (e.size() > 36) e = e.substr(0, 36) + L"…";
        return L"⚠ " + e;
    }
    if (g_boardLastAt) {
        std::tm t = LocalTm(g_boardLastAt);
        wchar_t b[48]; swprintf(b, 48, L"网页看板：上次同步 %02d:%02d", t.tm_hour, t.tm_min);
        return b;
    }
    return L"网页看板：尚未同步";
}

static bool HandleBoardMessage(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (message == WM_BOARD_DONE) {
        std::unique_ptr<std::wstring> err((std::wstring*)lParam);
        g_boardRunning = false;
        g_boardError = *err;
        if (err->empty()) g_boardLastAt = NowEpoch();
        std::error_code ec;
        g_boardSeenMTime = fs::last_write_time(TODO_PATH, ec);   // 自己写的改动不再触发
        if (wParam & 2) { RenderTip(hwnd); SyncSoon(hwnd); }     // 网页上的改动：刷新卡片，并转给提醒事项同步
        if ((wParam & 1) || g_boardPending) { g_boardPending = false; BoardSoon(hwnd, 1500); }
        return true;
    }
    if (message == WM_TIMER && wParam == TIMER_BOARD_SOON) { KillTimer(hwnd, TIMER_BOARD_SOON); BoardSyncNow(hwnd); return true; }
    if (message == WM_TIMER && wParam == TIMER_BOARD) { BoardSyncNow(hwnd); return true; }
    return false;
}

// WM_COMMAND 中的同步菜单项；处理了返回 true
static bool HandleSyncCommand(HWND hwnd, int id)
{
    switch (id) {
    case ID_SYNC_NOW: SyncNow(hwnd); BoardSyncNow(hwnd); return true;
    case ID_BOARD_TOGGLE:
        if (g_boardSync) { g_boardSync = false; confWrite(); return true; }
        g_boardSync = true;
        if (g_boardToken.empty()) {
            int r = ShowSyncSettings(hwnd);
            if (!r || g_boardToken.empty()) { g_boardSync = false; confWrite(); return true; }
        }
        confWrite();
        BoardSyncNow(hwnd);
        return true;
    case ID_SYNC_ONEWAY:
        g_syncOneWay = !g_syncOneWay; confWrite();
        BoardSyncNow(hwnd);
        return true;
    case ID_BOARD_OPEN:
        ShellExecuteW(NULL, L"open", SyncU2W(g_boardUrl + "/").c_str(), NULL, NULL, SW_SHOWNORMAL);
        return true;
    case ID_SYNC_GOOGLE:
        if (g_syncGoogle && GoogleSignedIn()) { g_syncGoogle = false; confWrite(); return true; }
        g_syncGoogle = true; confWrite();
        if (GoogleSignedIn()) SyncNow(hwnd); else StartGoogleSignIn(hwnd);
        return true;
    case ID_SYNC_LOGIN: StartGoogleSignIn(hwnd); return true;
    case ID_SYNC_LOGOUT: GoogleSignOut(); g_syncGoogle = false; confWrite(); return true;
    case ID_SYNC_SETTINGS: {
        int r = ShowSyncSettings(hwnd);
        if (!r) return true;
        confWrite();
        SyncReschedule(hwnd);
        BoardSyncNow(hwnd);
        if (r == 2) StartGoogleSignIn(hwnd); else SyncNow(hwnd);
        return true;
    }
    }
    return false;
}

static void AppendSyncMenu(HMENU hMenu)
{
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING | MF_GRAYED, 0, SyncStatusText().c_str());
    AppendMenuW(m, MF_STRING | MF_GRAYED, 0, BoardStatusText().c_str());
    AppendMenuW(m, MF_STRING | (((SyncEnabled() && !g_syncRunning) || BoardEnabled()) ? 0 : MF_GRAYED), ID_SYNC_NOW, L"立即同步");
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING | ((g_syncGoogle && GoogleSignedIn()) ? MF_CHECKED : 0), ID_SYNC_GOOGLE, L"同步 Google Tasks");
    if (GoogleSignedIn()) AppendMenuW(m, MF_STRING, ID_SYNC_LOGOUT, L"退出 Google 登录");
    else AppendMenuW(m, MF_STRING | (g_googleLoginRunning ? MF_GRAYED : 0), ID_SYNC_LOGIN, L"登录 Google…");
    AppendMenuW(m, MF_STRING | MF_GRAYED, 0, L"苹果提醒事项：请在 macOS 版中同步");
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING | (g_boardSync ? MF_CHECKED : 0), ID_BOARD_TOGGLE, L"同步到网页看板");
    AppendMenuW(m, MF_STRING | (g_syncOneWay ? MF_CHECKED : 0), ID_SYNC_ONEWAY, L"看板单向同步（以本机为准）");
    AppendMenuW(m, MF_STRING, ID_BOARD_OPEN, L"打开网页看板");
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, ID_SYNC_SETTINGS, L"同步设置…");
    AppendMenuW(hMenu, MF_POPUP, (UINT_PTR)m, L"同步");
}

// 窗口消息：同步 / 登录完成；处理了返回 true
static bool HandleSyncMessage(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (message == WM_SYNC_DONE) {
        std::unique_ptr<std::wstring> err((std::wstring*)lParam);
        g_syncRunning = false;
        g_lastSyncError = *err;
        if (err->empty()) g_lastSyncAt = NowEpoch();
        std::error_code ec;
        g_syncSeenMTime = fs::last_write_time(TODO_PATH, ec);   // 自己写的改动不再触发同步
        RenderTip(hwnd);
        if (wParam || g_syncPending) { g_syncPending = false; SyncSoon(hwnd, 1500); }
        return true;
    }
    if (message == WM_GOOGLE_LOGIN_DONE) {
        std::unique_ptr<std::wstring> err((std::wstring*)lParam);
        g_googleLoginRunning = false;
        if (!err->empty()) { MessageBoxW(hwnd, err->c_str(), L"Google 登录失败", MB_OK | MB_ICONWARNING); return true; }
        g_syncGoogle = true; confWrite();
        SyncNow(hwnd);
        return true;
    }
    if (message == WM_TIMER && wParam == TIMER_SYNC_SOON) { KillTimer(hwnd, TIMER_SYNC_SOON); SyncNow(hwnd); return true; }
    if (message == WM_TIMER && wParam == TIMER_SYNC) { SyncNow(hwnd); return true; }
    return false;
}

LRESULT CALLBACK WndProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (HandleSyncMessage(hWnd, message, wParam, lParam)) return 0;
    if (HandleBoardMessage(hWnd, message, wParam, lParam)) return 0;
    switch (message)
    {
    case WM_CREATE:
    {
        // Create a custom font:
        // Example: Create a 24-point Arial font.
        // Height = -MulDiv(pointSize, GetDeviceCaps(hdc, LOGPIXELSY), 72)
        // For simplicity, assume a fixed size, say 24 points.
        HDC hdc = GetDC(hWnd);
        ReleaseDC(hWnd, hdc);
        SetTimer(hWnd, TIMER_REFRESH, 60000, nullptr);
        SetTimer(hWnd, TIMER_REMINDER_CHECK, 1000, nullptr);
        SyncReschedule(hWnd);
        SetTimer(hWnd, TIMER_SYNC_SOON, 3000, nullptr);   // 启动后同步一次
        BoardReschedule(hWnd);
        SetTimer(hWnd, TIMER_BOARD_SOON, 2500, nullptr);  // 启动后与网页看板同步一次
        return 0;
    }
    case WM_WINDOWPOSCHANGING:
    {
        // 阻止“显示桌面 / Win+D”把窗口隐藏——剥掉 SWP_HIDEWINDOW 即可常驻桌面/置顶。
        // 但在 SetParent 重挂父子关系期间(g_reparenting)绝不能剥：那会打断系统的
        // 隐藏→重挂→显示流程，使 SetParent 静默失败、卡片无法附着到桌面。
        WINDOWPOS* wp = (WINDOWPOS*)lParam;
        if (wp && !g_reparenting) wp->flags &= ~SWP_HIDEWINDOW;
        break;   // 交给 DefWindowProc 按修改后的 WINDOWPOS 继续处理
    }
    case WM_SYSCOMMAND:
        if ((wParam & 0xFFF0) == SC_MINIMIZE) return 0;   // 不允许被最小化
        break;
    case WM_SHOWWINDOW:
        if (lParam == SW_PARENTCLOSING) return 0;          // 不随其它窗口一起被隐藏
        break;
    case WM_LBUTTONDOWN:
    {
        POINT p = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
        if (!g_restoringAlert) {
            for (const auto& b : g_bannerButtons) {                 // 提醒横幅按钮
                if (PtInRect(&b.rc, p)) { HandleBannerAction(hWnd, b.action); return 0; }
            }
            for (const auto& h : g_pillHitRects) {                  // 计时胶囊
                if (!PtInRect(&h.rc, p)) continue;
                if (h.kind == 2) {                                   // 暂停中的周期提醒 / 倒计时：继续
                    ResumeItem(h.sourceIndex, h.key);
                } else if (h.kind == 1) {                            // 截止时间：该项在「剩余时间 / 截止日期」之间切换
                    ToggleItemDueDisplay(h.sourceIndex, h.key);
                } else {                                             // 正计时：暂停 / 继续
                    ToggleTaskTimerPause(h.key);
                }
                RenderTip(hWnd);
                return 0;
            }
            for (const auto& h : g_todoHitRects) {                  // 复选框：完成动画
                if (PtInRect(&h.rc, p)) { TodoHitRect copy = h; BeginToggle(hWnd, copy); return 0; }
            }
            for (const auto& h : g_groupHitRects) {                 // 分组标题：折叠 / 展开
                if (PtInRect(&h.rc, p)) {
                    SnapshotRowsForSettle();
                    if (h.key == KEY_OTHER_GROUP) { g_otherFolded = !g_otherFolded; confWrite(); }
                    else if (h.key == KEY_TIMER_GROUP) { g_timerFolded = !g_timerFolded; confWrite(); }
                    else ToggleGroupFold(h.sourceIndex, h.key);
                    SetAnimTimer(hWnd);
                    RenderTip(hWnd);
                    return 0;
                }
            }
        }

        // 开始拖动：记录光标相对窗口左上角的偏移（屏幕坐标）
        POINT cur; GetCursorPos(&cur);
        RECT wr; GetWindowRect(hWnd, &wr);
        g_dragOffset.x = cur.x - wr.left;
        g_dragOffset.y = cur.y - wr.top;
        g_dragging = true;
        SetCapture(hWnd);
        return 0;
    }
    case WM_MOUSEMOVE:
    {
        if (g_dragging && (wParam & MK_LBUTTON)) {
            POINT cur; GetCursorPos(&cur);
            int nx = cur.x - g_dragOffset.x;
            int ny = cur.y - g_dragOffset.y;
            HWND parent = GetParent(hWnd);
            LONG_PTR st = GetWindowLongPtr(hWnd, GWL_STYLE);
            if ((st & WS_CHILD) && parent) {
                POINT p = { nx, ny };
                ScreenToClient(parent, &p);   // 子窗口：换算为父窗口客户区坐标
                SetWindowPos(hWnd, NULL, p.x, p.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            } else {
                SetWindowPos(hWnd, NULL, nx, ny, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            }
        }
        return 0;
    }
    case WM_RBUTTONUP:
    case WM_CONTEXTMENU:
    {
        ShowContextMenu(hWnd, true);
        return 0;
    }
    case WM_LBUTTONUP:
    {
        if (g_dragging) {
            g_dragging = false;
            ReleaseCapture();
            confWrite();  // 保存新位置
        }
        return 0;
    }
    case WM_MOVE:
    {
        if (!g_dragging && !g_alertActive && !g_restoringAlert) confWrite();   // 拖动中不反复写盘，松开时(WM_LBUTTONUP)统一保存
        break;
    }
    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        BeginPaint(hWnd, &ps);
        EndPaint(hWnd, &ps);
        RenderTip(hWnd);
        return 0;
    }
    case WM_DESTROY:
        if (g_hFont) { DeleteObject(g_hFont); g_hFont = NULL; }
        KillTimer(hWnd, TIMER_REFRESH);
        KillTimer(hWnd, TIMER_REMINDER_CHECK);
        KillTimer(hWnd, TIMER_ANIM);
        KillTimer(hWnd, TIMER_HOVER_HIDE);
        PostQuitMessage(0);
        return 0;
    case WM_TASKBAR:
        if (lParam == WM_RBUTTONUP) {
            // 用户右键点击托盘图标，显示菜单
            ShowContextMenu(hWnd);
        }
        break;
    case WM_COMMAND:
        if (HandleSyncCommand(hWnd, LOWORD(wParam))) break;
        if (LOWORD(wParam) == ID_TRAY_EXIT) {
            // 用户选择退出，退出程序
            PostMessage(hWnd, WM_CLOSE, 0, 0);
        }
        if (LOWORD(wParam) == ID_SETTINGS) {
            ShowSettingsPanel(hWnd);   // 打开滑动条设置面板
        }
        if (LOWORD(wParam) == ID_FONT_SELECT) {
            ChooseFontFamily(hWnd);
        }
        if (LOWORD(wParam) == ID_MODE_DESKTOP) {
            g_displayMode = 0;          // 附着桌面
            g_peekActive = false;
            confWrite();
            ApplyDisplayMode(hWnd, 0);
        }
        if (LOWORD(wParam) == ID_MODE_SMART) {
            g_displayMode = 2;          // 智能浮现
            g_peekActive = false;
            g_lastGlance = NowEpoch();
            confWrite();
            ApplyDisplayMode(hWnd, 2);
            UpdatePeek(hWnd);
        }
        if (LOWORD(wParam) >= ID_SURFACE_LEAD_FIRST && LOWORD(wParam) < ID_SURFACE_LEAD_FIRST + 5) {
            g_surfaceLeadSec = kSurfaceLeadOpts[LOWORD(wParam) - ID_SURFACE_LEAD_FIRST];
            confWrite();
            UpdatePeek(hWnd);
            RenderTip(hWnd);
        }
        if (LOWORD(wParam) == ID_SURFACE_LEAD_CUSTOM) {
            long long v = 0;
            if (PromptSpanInput(hWnd, L"临近截止时浮现", L"截止前多久浮现？例如 45秒、2分钟、1小时（纯数字按分钟）",
                    g_surfaceLeadSec > 0 ? g_surfaceLeadSec : 600, v)) {
                g_surfaceLeadSec = (int)(std::min)(v, 30LL * 86400);
                confWrite();
                UpdatePeek(hWnd);
                RenderTip(hWnd);
            }
        }
        if (LOWORD(wParam) >= ID_SURFACE_EVERY_FIRST && LOWORD(wParam) < ID_SURFACE_EVERY_FIRST + 4) {
            g_surfaceEverySec = kSurfaceEveryOpts[LOWORD(wParam) - ID_SURFACE_EVERY_FIRST];
            g_lastGlance = NowEpoch();
            confWrite();
        }
        if (LOWORD(wParam) == ID_SURFACE_EVERY_CUSTOM) {
            long long v = 0;
            if (PromptSpanInput(hWnd, L"定时轻浮现", L"每隔多久轻浮现一次？例如 20分钟、1小时30分（纯数字按分钟，至少 1 分钟）",
                    g_surfaceEverySec > 0 ? g_surfaceEverySec : 2700, v)) {
                g_surfaceEverySec = (int)(std::min)((std::max)(v, 60LL), 30LL * 86400);
                g_lastGlance = NowEpoch();
                confWrite();
            }
        }
        if (LOWORD(wParam) == ID_MODE_TOPMOST) {
            g_displayMode = 1;          // 始终置顶
            g_peekActive = false;
            confWrite();
            ApplyDisplayMode(hWnd, 1);
        }
        if (LOWORD(wParam) == ID_HOVER_HIDE) {
            g_hoverHideEnabled = !g_hoverHideEnabled;
            confWrite();
            UpdateHoverHideTimer(hWnd);
        }
        if (LOWORD(wParam) >= ID_HOVER_DELAY_FIRST &&
            LOWORD(wParam) < ID_HOVER_DELAY_FIRST + (int)(sizeof(kHoverDelayPresetsMs) / sizeof(kHoverDelayPresetsMs[0]))) {
            g_hoverHideDelayMs = kHoverDelayPresetsMs[LOWORD(wParam) - ID_HOVER_DELAY_FIRST];
            g_hoverStartTick = 0;
            confWrite();
        }
        if (LOWORD(wParam) == ID_NEW_COUNTDOWN) {
            PromptNewCountdown(hWnd);
            RenderTip(hWnd);
        }
        if (LOWORD(wParam) == ID_SHOW_HIDDEN) {
            SnapshotRowsForSettle();
            g_showHidden = !g_showHidden;
            confWrite();
            SetAnimTimer(hWnd);
            RenderTip(hWnd);
        }
        if (LOWORD(wParam) == ID_SINK_DONE) {
            g_sinkCompleted = !g_sinkCompleted;
            confWrite();
            RenderTip(hWnd);
        }
        if (LOWORD(wParam) >= ID_COMPLETE_ACTION_FIRST && LOWORD(wParam) < ID_COMPLETE_ACTION_FIRST + 3) {
            g_completeAction = LOWORD(wParam) - ID_COMPLETE_ACTION_FIRST;
            confWrite();
            RenderTip(hWnd);
        }
        if (LOWORD(wParam) == ID_REMINDER_CANCEL) {
            if (g_alertActive) {
                DismissDueItem(g_alertTaskKey);
                StopCardAlert(hWnd);
            }
        }
        if (LOWORD(wParam) >= ID_TASK_CD_FIRST && LOWORD(wParam) <= ID_ITEM_LAST) {
            HandleItemCommand(hWnd, LOWORD(wParam));
        }
        if (LOWORD(wParam) == ID_FONTSIZE_INCREASE) {
            fontHeight+=5;
            confWrite();  // 保存配置
            RenderTip(hWnd); // 清除整个窗口并重绘
        }
        if (LOWORD(wParam) == ID_FONTSIZE_DECREASE) {
            fontHeight-= 5;
            confWrite();  // 保存配置
            if (fontHeight < 0)
                fontHeight = 0;
            RenderTip(hWnd); // 清除整个窗口并重绘
        }
        if (LOWORD(wParam) == ID_SPACING_INCREASE) {
            lineHeight+= 5;
            confWrite();  // 保存配置
            RenderTip(hWnd); // 清除整个窗口并重绘
        }
        if (LOWORD(wParam) == ID_SPACING_DECREASE) {
            lineHeight-= 5;
            confWrite();  // 保存配置
            if (lineHeight < 0)
                lineHeight = 0;
            RenderTip(hWnd); // 清除整个窗口并重绘
        }
        if (LOWORD(wParam) == ID_TEXT_COLOR) {
            ChooseTextColor(hWnd);
            RenderTip(hWnd); // 清除整个窗口并重绘
        }
        if (LOWORD(wParam) == ID_BG_COLOR) {
            ChooseCardColor(hWnd);
            RenderTip(hWnd);
        }
        if (LOWORD(wParam) == ID_OPACITY_INCREASE) {
            g_bgAlpha += 20; if (g_bgAlpha > 255) g_bgAlpha = 255;
            confWrite();
            RenderTip(hWnd);
        }
        if (LOWORD(wParam) == ID_OPACITY_DECREASE) {
            g_bgAlpha -= 20; if (g_bgAlpha < 0) g_bgAlpha = 0;
            confWrite();
            RenderTip(hWnd);
        }
        if (LOWORD(wParam) == ID_TODO_CHANGE) {
            TODO_PATH = OpenFileDialog();
            confWrite();
            RenderTip(hWnd); // 清除整个窗口并重绘
        }
        if (LOWORD(wParam) == ID_TRAY_REFRESH) {
            // 强制刷新窗口内容
            RenderTip(hWnd); // 清除整个窗口并重绘
        }
        if (LOWORD(wParam) == ID_TRAY_EDIT) {

            // Prepare SHELLEXECUTEINFO to open Notepad.exe
            SHELLEXECUTEINFO sei = { 0 };
            sei.cbSize = sizeof(sei);
            sei.fMask = SEE_MASK_NOCLOSEPROCESS;
            sei.lpVerb = "open";
            sei.lpFile = "notepad.exe";               // explicitly Notepad
            sei.lpParameters = TODO_PATH.c_str();         // your config path
            sei.nShow = SW_SHOWNORMAL;

            if (ShellExecuteEx(&sei) && sei.hProcess)
            {
                // Wait until Notepad exits (user closed the editor)
                WaitForSingleObject(sei.hProcess, INFINITE);
                CloseHandle(sei.hProcess);

                // === YOUR POST-EDIT LOGIC HERE ===
                // e.g., reload the config, reapply settings, log a message, etc.
                RenderTip(hWnd); // 清除整个窗口并重绘
            }
        }
        break;
    case WM_LBUTTONDBLCLK:
    {
        int mx = GET_X_LPARAM(lParam);
        int my = GET_Y_LPARAM(lParam);
        if (HitTestTodoCheckbox(mx, my) >= 0) return 0;
        {
            POINT p = { mx, my };
            for (const auto& h : g_pillHitRects) if (PtInRect(&h.rc, p)) return 0;
            for (const auto& h : g_groupHitRects) if (PtInRect(&h.rc, p)) return 0;
            for (const auto& b : g_bannerButtons) if (PtInRect(&b.rc, p)) return 0;
        }
        if ((wParam & MK_CONTROL) && SinkPeek(hWnd)) return 0;   // 轻浮层上 Ctrl 双击：沉到最下面

        // Prepare SHELLEXECUTEINFO to open Notepad.exe
        SHELLEXECUTEINFO sei = { 0 };
        sei.cbSize = sizeof(sei);
        sei.fMask = SEE_MASK_NOCLOSEPROCESS;
        sei.lpVerb = "open";
        sei.lpFile = "notepad.exe";               // explicitly Notepad
        sei.lpParameters = TODO_PATH.c_str();         // your config path
        sei.nShow = SW_SHOWNORMAL;

        if (ShellExecuteEx(&sei) && sei.hProcess)
        {
            // Wait until Notepad exits (user closed the editor)
            WaitForSingleObject(sei.hProcess, INFINITE);
            CloseHandle(sei.hProcess);

            // === YOUR POST-EDIT LOGIC HERE ===
            // e.g., reload the config, reapply settings, log a message, etc.
            RenderTip(hWnd); // 清除整个窗口并重绘
        }
        break;
    }
    case WM_NCLBUTTONDBLCLK:
    {
        // Prepare SHELLEXECUTEINFO to open Notepad.exe
        SHELLEXECUTEINFO sei = { 0 };
        sei.cbSize = sizeof(sei);
        sei.fMask = SEE_MASK_NOCLOSEPROCESS;
        sei.lpVerb = "open";
        sei.lpFile = "notepad.exe";               // explicitly Notepad
        sei.lpParameters = TODO_PATH.c_str();         // your config path
        sei.nShow = SW_SHOWNORMAL;

        if (ShellExecuteEx(&sei) && sei.hProcess)
        {
            // Wait until Notepad exits (user closed the editor)
            WaitForSingleObject(sei.hProcess, INFINITE);
            CloseHandle(sei.hProcess);

            // === YOUR POST-EDIT LOGIC HERE ===
            // e.g., reload the config, reapply settings, log a message, etc.
            RenderTip(hWnd); // 清除整个窗口并重绘
        }
        break;
    }
    case WM_REMINDER_STOP:
        StopCardAlert(hWnd);
        return 0;
    case WM_TIMER:
        if (wParam == TIMER_REFRESH) {
            if (g_displayMode == 1 || g_peekActive) {
                // 周期性重新置顶：防止个别全屏/置顶程序抢走最上层
                SetWindowPos(hWnd, HWND_TOPMOST, 0, 0, 0, 0,
                    SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            }
            RenderTip(hWnd);
            SyncCheckFileChanged(hWnd);
            BoardCheckFileChanged(hWnd);
        }
        if (wParam == TIMER_REMINDER_CHECK) {
            ExpireAlertOffer(hWnd);
            CheckDeadlines(hWnd);
            if (!g_animTimerOn && (AnyTaskTimerRunning() || g_hasDuePill)) RenderTip(hWnd);   // 每秒刷新计时显示
        }
        if (wParam == TIMER_ANIM) {
            TickAnimations(hWnd);
        }
        if (wParam == TIMER_HOVER_HIDE) {
            TickHoverHide(hWnd);
        }
        break;
    }

    return DefWindowProc(hWnd, message, wParam, lParam);
}

// 枚举顶层窗口，定位真正承载桌面图标的 WorkerW：
// 含有 SHELLDLL_DefView 的那个窗口，其紧邻的 WorkerW 兄弟即壁纸绘制层，可稳定附着。
BOOL CALLBACK FindWorkerWProc(HWND topHandle, LPARAM lParam) {
    HWND defView = FindWindowExA(topHandle, NULL, "SHELLDLL_DefView", NULL);
    if (defView != NULL) {
        HWND worker = FindWindowExA(NULL, topHandle, "WorkerW", NULL);
        if (worker != NULL) {
            *(HWND*)lParam = worker;
            return FALSE;   // 找到即停止
        }
    }
    return TRUE;            // 继续枚举
}

// 兜底（沿用 DesktopTip_backup.cpp 的做法）：找 Progman 下的 WorkerW 子窗口。
// 在“壁纸由 Progman/DWM 合成、没有独立顶层壁纸 WorkerW”的机器(本机/部分 RDP/显卡环境)上，
// 这是唯一能拿到的桌面层句柄。把卡片设为它的“拥有者窗口(owned popup)”即可常驻桌面。
static BOOL CALLBACK FindChildWorkerProc(HWND hwnd, LPARAM lParam) {
    char cls[64] = { 0 };
    GetClassNameA(hwnd, cls, sizeof(cls));
    if (strcmp(cls, "WorkerW") == 0) { *(HWND*)lParam = hwnd; return FALSE; }
    return TRUE;
}
static HWND FindChildWorkerW() {
    HWND progman = FindWindowA("Progman", NULL);
    if (!progman) return NULL;
    SendMessageTimeout(progman, 0x052C, 0, 0, SMTO_NORMAL, 1000, NULL);
    HWND child = NULL;
    EnumChildWindows(progman, FindChildWorkerProc, (LPARAM)&child);
    return child ? child : progman;   // 连子 WorkerW 都没有时退而用 Progman 自身
}


// 应用显示模式：
//   mode 0 = 附着桌面（默认）：把卡片绑定到 WorkerW(桌面壁纸层)，像挂件一样常驻桌面、
//            免疫 Win+D / “显示桌面”。
//   mode 1 = 始终置顶：解除桌面绑定，作为独立顶层窗口浮在所有窗口最上层。
//
// 桌面绑定使用 owned-popup：卡片始终保持 WS_POPUP 顶层窗口，不加 WS_CHILD，
// 通过 GWLP_HWNDPARENT 指向 Progman 的子 WorkerW（没有则退到 Progman）。
// 这样卡片仍按 UpdateLayeredWindow 正常逐像素透明绘制，又因“被桌面层拥有”而随桌面常驻、
// 免疫 Win+D。实测本机上 SetParent 成子级会被合成到壁纸之下，或出现层级行为异常。
void ApplyDisplayMode(HWND hwnd, int mode) {
    LONG_PTR ex = GetWindowLongPtr(hwnd, GWL_EXSTYLE);
    ex |= (WS_EX_TOOLWINDOW | WS_EX_LAYERED | WS_EX_NOACTIVATE); // 保持 工具/分层/不激活

    LONG_PTR style = GetWindowLongPtr(hwnd, GWL_STYLE);
    style &= ~WS_CHILD;
    style |= WS_POPUP;
    SetWindowLongPtr(hwnd, GWL_STYLE, style);

    // 每次切换/重新选择显示模式时，都先彻底解除旧的父子/owner 关系，
    // 再重新寻找当前有效的桌面 parent 并贴合，避免睡眠恢复、切屏后沿用失效句柄。
    if (GetParent(hwnd) != NULL) {
        g_reparenting = true;
        SetParent(hwnd, NULL);
        g_reparenting = false;
    }
    SetWindowLongPtr(hwnd, GWLP_HWNDPARENT, 0);

    if (mode == 2 && g_peekActive) {
        // —— 智能浮现：正处于轻浮层 ——
        RaiseForAlert(hwnd);
    } else if (mode == 1) {
        // —— 始终置顶 ——
        ex |= WS_EX_TOPMOST;
        SetWindowLongPtr(hwnd, GWL_EXSTYLE, ex);
        SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0,
            SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_FRAMECHANGED | SWP_SHOWWINDOW);
    } else {
        // —— 附着桌面（默认）——
        ex &= ~WS_EX_TOPMOST;
        SetWindowLongPtr(hwnd, GWL_EXSTYLE, ex);

        // 直接使用稳定的 owned-popup 桌面层绑定。SetParent 到现代 WorkerW 在部分
        // Explorer/DPI/壁纸合成环境里会“父窗口校验成功但 Win+D/层级行为异常”。
        if (GetParent(hwnd) != NULL) {
            g_reparenting = true;
            SetParent(hwnd, NULL);
            g_reparenting = false;
        }
        HWND deskLayer = FindChildWorkerW();          // Progman 的子 WorkerW（实在没有则 Progman）
        SetWindowLongPtr(hwnd, GWLP_HWNDPARENT, (LONG_PTR)deskLayer);
        SetWindowPos(hwnd, HWND_BOTTOM, 0, 0, 0, 0,    // 压到底层，被前台窗口正常覆盖；owner 使其仍在壁纸之上
            SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_FRAMECHANGED | SWP_SHOWWINDOW);
    }
    RenderTip(hwnd);   // 绑定/层级变化后重绘（UpdateLayeredWindow 会按屏幕坐标重新定位）
    UpdateHoverHideTimer(hwnd);   // 「始终置顶」+ 设置开启，或智能浮现的轻浮层时启用
}

// 探测“现代独立壁纸层 WorkerW”：即 0x052C 之后由 Explorer 创建、与承载 SHELLDLL_DefView 的
// 窗口相邻、位于桌面图标之下的那个 WorkerW。当前附着桌面逻辑不再把卡片 SetParent 到这里，
// 但保留该探测，便于后续诊断 Explorer 桌面层结构。
void FindWorkerW() {
    g_hWorkerW = NULL;

    // 让 Explorer 创建用于承载壁纸的 WorkerW（Win10/11 关键消息）
    HWND progman = FindWindowA("Progman", NULL);
    if (progman) {
        SendMessageTimeout(progman, 0x052C, 0, 0, SMTO_NORMAL, 1000, NULL);
    }

    // 枚举顶层窗口，找到承载 SHELLDLL_DefView 的窗口及其相邻 WorkerW 兄弟（真正的壁纸层）。
    EnumWindows(FindWorkerWProc, (LPARAM)&g_hWorkerW);
}

void MoveWindowToTopRight(HWND hWnd) {
    // 获取屏幕的分辨率
    RECT rectScreen;
    SystemParametersInfo(SPI_GETWORKAREA, 0, &rectScreen, 0);

    // 获取窗口的宽度和高度
    RECT rectWindow;
    GetWindowRect(hWnd, &rectWindow);
    int windowWidth = rectWindow.right - rectWindow.left;
    int windowHeight = rectWindow.bottom - rectWindow.top;

    // 计算窗口的新位置
    int posX = rectScreen.right - windowWidth; // 屏幕右边缘减去窗口宽度
    int posY = rectScreen.top;                // 屏幕顶部

    // 设置窗口的位置
    SetWindowPos(hWnd, HWND_TOP, posX, posY, 0, 0, SWP_NOSIZE | SWP_SHOWWINDOW);
}

// 读取配置文件：返回存储的 TODO 路径，若无效或不存在则返回空字符串
std::string readConfig()
{
    std::ifstream fin(CONFIG_PATH);
    if (!fin.is_open()) return "";
    std::string path;
    std::getline(fin, path);
    std::getline(fin, path);
    if (path.empty() || !std::filesystem::exists(path)) return "";
    return path;
}

// 打开文件夹选择对话框，返回用户选中的路径；若取消则返回空字符串
std::string browseForFolder()
{
    BROWSEINFO bi = { 0 };
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    LPITEMIDLIST pidl = SHBrowseForFolder(&bi);
    if (!pidl) return "";
    char folder[MAX_PATH];
    SHGetPathFromIDListA(pidl, folder);
    CoTaskMemFree(pidl);
    return folder;
}

#include <windows.h>
#include <commdlg.h>
// 文件选择函数
std::string OpenFileDialog() {
    // 初始化结构体
    OPENFILENAME ofn;       // 文件对话框结构体
    char szFile[260] = { 0 }; // 缓冲区，用于存储文件路径

    ZeroMemory(&ofn, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = NULL;  // 无所有者窗口
    ofn.lpstrFile = szFile;
    ofn.nMaxFile = sizeof(szFile);
    ofn.lpstrFilter = "TODO List File\0*.TXT\0";
    ofn.nFilterIndex = 1;  // 默认使用第一个过滤器
    ofn.lpstrFileTitle = NULL;
    ofn.nMaxFileTitle = 0;
    ofn.lpstrInitialDir = NULL; // 初始目录（NULL表示当前目录）
    ofn.Flags = OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST;

    // 打开文件选择对话框
    if (GetOpenFileName(&ofn)) {
        return std::string(ofn.lpstrFile);
    }
    else {
        return ""; // 用户取消对话框时返回空字符串
    }
}

void confCreate() {
    // 检查并创建 basePath
    if (!fs::exists(BASE_PATH))
        fs::create_directories(BASE_PATH);
    // 检查并创建 config 文件
    if (!fs::exists(CONFIG_PATH)) {
        //std::filesystem::path homeDir = std::getenv("OneDrive");
        TODO_PATH = string("TODO.txt");
        std::ofstream ofs(CONFIG_PATH);
        fontHeight = MulDiv(18, GetDeviceCaps(GetDC(hWnd), LOGPIXELSY), 72);
        lineHeight = (int)(fontHeight * 1.5);
        ofs << "Window_X: " << 0 << std::endl;
        ofs << "Window_Y: " << 0 << std::endl;
        ofs << "TODO_path: " << TODO_PATH << std::endl;
        ofs << "FontHeight: " << fontHeight << std::endl;
        ofs << "LineHeight: " << lineHeight << std::endl;

        // 保存默认文本颜色
        ofs << "TextColor_R: " << (int)GetRValue(g_textColor) << std::endl;
        ofs << "TextColor_G: " << (int)GetGValue(g_textColor) << std::endl;
        ofs << "TextColor_B: " << (int)GetBValue(g_textColor) << std::endl;
        ofs << "BgAlpha: " << g_bgAlpha << std::endl;
        ofs << "BgColor_R: " << (int)GetRValue(g_bgColor) << std::endl;
        ofs << "BgColor_G: " << (int)GetGValue(g_bgColor) << std::endl;
        ofs << "BgColor_B: " << (int)GetBValue(g_bgColor) << std::endl;
        ofs << "FontFamily: " << WideToUtf8(g_fontFamily) << std::endl;
        ofs << "DisplayMode: " << g_displayMode << std::endl;
        ofs << "CountdownRepeat: " << (g_countdownRepeatEnabled ? 1 : 0) << std::endl;
        ofs << "HoverHide: " << (g_hoverHideEnabled ? 1 : 0) << std::endl;
        ofs << "HoverHideDelay: " << g_hoverHideDelayMs << std::endl;
        ofs << "SurfaceLead: " << (g_surfaceLeadSec + 59) / 60 << std::endl;     // 旧版本读的分钟值
        ofs << "SurfaceEvery: " << (g_surfaceEverySec + 59) / 60 << std::endl;
        ofs << "SurfaceLeadSec: " << g_surfaceLeadSec << std::endl;
        ofs << "SurfaceEverySec: " << g_surfaceEverySec << std::endl;
    ofs << "ShowHidden: " << (g_showHidden ? 1 : 0) << std::endl;
    ofs << "SinkCompleted: " << (g_sinkCompleted ? 1 : 0) << std::endl;
    ofs << "DueInputMode: " << g_dueInputMode << std::endl;
    ofs << "OtherFolded: " << (g_otherFolded ? 1 : 0) << std::endl;
    ofs << "TimerFolded: " << (g_timerFolded ? 1 : 0) << std::endl;
    }
}

void readFromFile(int& x, int& y) {
    std::ifstream ifs(CONFIG_PATH);
    std::string line;

    // 默认颜色分量值（如果配置文件中没有）
    int r = GetRValue(g_textColor);
    int g = GetGValue(g_textColor);
    int b = GetBValue(g_textColor);
    int ba = g_bgAlpha;
    int br = GetRValue(g_bgColor);
    int bgc = GetGValue(g_bgColor);
    int bb = GetBValue(g_bgColor);

    bool leadSecSeen = false, everySecSeen = false;
    while (std::getline(ifs, line)) {
        if (line.find("Window_X:") == 0) {
            x = std::stoi(line.substr(line.find(":") + 2));
        }
        else if (line.find("Window_Y:") == 0) {
            y = std::stoi(line.substr(line.find(":") + 2));
        }
        else if (line.find("TODO_path:") == 0) {
            TODO_PATH = line.substr(line.find(":") + 2); // +2 to skip ": "
        }
        else if (line.find("FontHeight:") == 0) {
            fontHeight = std::stoi(line.substr(line.find(":") + 2));
        }
        else if (line.find("LineHeight:") == 0) {
            lineHeight = std::stoi(line.substr(line.find(":") + 2));
        }
        else if (line.find("TextColor_R:") == 0) {
            r = std::stoi(line.substr(line.find(":") + 2));
        }
        else if (line.find("TextColor_G:") == 0) {
            g = std::stoi(line.substr(line.find(":") + 2));
        }
        else if (line.find("TextColor_B:") == 0) {
            b = std::stoi(line.substr(line.find(":") + 2));
        }
        else if (line.find("BgAlpha:") == 0) {
            ba = std::stoi(line.substr(line.find(":") + 2));
        }
        else if (line.find("BgColor_R:") == 0) {
            br = std::stoi(line.substr(line.find(":") + 2));
        }
        else if (line.find("BgColor_G:") == 0) {
            bgc = std::stoi(line.substr(line.find(":") + 2));
        }
        else if (line.find("BgColor_B:") == 0) {
            bb = std::stoi(line.substr(line.find(":") + 2));
        }
        else if (line.find("FontFamily:") == 0) {
            g_fontFamily = DecodeAutoToUtf16(line.substr(line.find(":") + 2));
            if (g_fontFamily.empty()) g_fontFamily = L"Microsoft YaHei UI";
        }
        else if (line.find("DisplayMode:") == 0) {
            g_displayMode = std::stoi(line.substr(line.find(":") + 2));
        }
        else if (line.find("CountdownRepeat:") == 0) {
            g_countdownRepeatEnabled = (std::stoi(line.substr(line.find(":") + 2)) != 0);
        }
        else if (line.find("SurfaceLead:") == 0) {      // 旧键（分钟）；有 SurfaceLeadSec 时以它为准
            try { if (!leadSecSeen) g_surfaceLeadSec = (std::max)(1, std::stoi(line.substr(line.find(":") + 1))) * 60; } catch (...) {}
        }
        else if (line.find("SurfaceEvery:") == 0) {
            try { if (!everySecSeen) g_surfaceEverySec = (std::max)(0, std::stoi(line.substr(line.find(":") + 1))) * 60; } catch (...) {}
        }
        else if (line.find("SurfaceLeadSec:") == 0) {
            try { g_surfaceLeadSec = (std::max)(0, std::stoi(line.substr(line.find(":") + 1))); leadSecSeen = true; } catch (...) {}
        }
        else if (line.find("SurfaceEverySec:") == 0) {
            try { g_surfaceEverySec = (std::max)(0, std::stoi(line.substr(line.find(":") + 1))); everySecSeen = true; } catch (...) {}
        }
        else if (line.find("CompleteAction:") == 0) {
            int v = std::atoi(line.substr(line.find(":") + 1).c_str());
            g_completeAction = (v >= 0 && v <= 2) ? v : 0;
        }
        else if (line.find("HoverHideDelay:") == 0) {
            try { g_hoverHideDelayMs = (std::max)(0, (std::min)(60000, std::stoi(line.substr(line.find(":") + 1)))); } catch (...) {}
        }
        else if (line.find("HoverHide:") == 0) {
            g_hoverHideEnabled = (std::stoi(line.substr(line.find(":") + 2)) != 0);
        }
        else if (line.find("TimerFolded:") == 0) {
            g_timerFolded = (std::atoi(line.substr(line.find(":") + 1).c_str()) != 0);
        }
        else if (line.find("OtherFolded:") == 0) {
            g_otherFolded = (std::atoi(line.substr(line.find(":") + 1).c_str()) != 0);
        }
        else if (line.find("ShowHidden:") == 0) {
            g_showHidden = (std::atoi(line.substr(line.find(":") + 1).c_str()) != 0);
        }
        else if (line.find("SinkCompleted:") == 0) {
            g_sinkCompleted = (std::atoi(line.substr(line.find(":") + 1).c_str()) != 0);
        }
        // DueDisplay（旧的全局「剩余 / 截止时刻」开关）已改为每项的 _DATE 标记，忽略
        else if (line.find("DueInputMode:") == 0) {
            g_dueInputMode = (std::atoi(line.substr(line.find(":") + 1).c_str()) == 0) ? 0 : 1;
        }
        else if (line.find("SyncGoogle:") == 0) {
            g_syncGoogle = (std::atoi(line.substr(line.find(":") + 1).c_str()) != 0);
        }
        else if (line.find("SyncList:") == 0) {
            std::wstring v = TrimCopy(DecodeAutoToUtf16(line.substr(line.find(":") + 1)));
            if (!v.empty()) g_syncList = v;
        }
        else if (line.find("SyncEvery:") == 0) {
            int v = std::atoi(line.substr(line.find(":") + 1).c_str());
            if (v > 0) g_syncEvery = (std::min)(1440, v);
        }
        else if (line.find("SyncOneWay:") == 0) {
            g_syncOneWay = (std::atoi(line.substr(line.find(":") + 1).c_str()) != 0);
        }
        else if (line.find("BoardSync:") == 0) {
            g_boardSync = (std::atoi(line.substr(line.find(":") + 1).c_str()) != 0);
        }
        else if (line.find("BoardURL:") == 0 || line.find("BoardToken:") == 0) {
            std::string v = line.substr(line.find(":") + 1);
            while (!v.empty() && (v.front() == ' ' || v.front() == '\t')) v.erase(v.begin());
            while (!v.empty() && (v.back() == ' ' || v.back() == '\r' || v.back() == '\t')) v.pop_back();
            if (line[5] == 'U') { if (!v.empty()) g_boardUrl = v; } else g_boardToken = v;
        }
        else if (line.find("GoogleClientId:") == 0 || line.find("GoogleClientSecret:") == 0) {
            std::string v = line.substr(line.find(":") + 1);
            while (!v.empty() && (v.front() == ' ' || v.front() == '\t')) v.erase(v.begin());
            while (!v.empty() && (v.back() == ' ' || v.back() == '\r' || v.back() == '\t')) v.pop_back();
            (line[6] == 'C' && line[12] == 'I' ? g_googleClientId : g_googleClientSecret) = v;
        }
    }

    // 重建颜色值
    g_textColor = RGB(r, g, b);
    g_bgColor = RGB(br, bgc, bb);
    g_bgAlpha = (ba < 0) ? 0 : (ba > 255 ? 255 : ba);

    if (!fs::exists(TODO_PATH)){
        std::string localTodo = (std::filesystem::current_path() / "TODO.txt").string();
        // 2. 若无有效配置，则检查当前目录是否有 TODO.txt
        // 在 readFromFile 函数中 localTodo 检查后添加如下代码：
        if (std::filesystem::exists(localTodo)) {
            TODO_PATH = localTodo;
        } else {
            // 新增：如果 localTodo 不存在，则创建并写入初始内容
            std::ofstream todoFile(localTodo);
            if (todoFile.is_open()) {
                // 行角色：# 大字标题(时钟)  > 灰字次要(日期/页脚)  - 圆点待办  空行=间隔
                // 行角色：# 大字标题(时钟)  > 灰字次要(日期/页脚)  ## 分组  - 待办  ! 独立倒计时  空行=间隔
                todoFile << "# {{TIME}}\n";
                todoFile << "> {{DATE}}  {{WEEK}}\n";
                todoFile << "## 工作\n";
                todoFile << "- 项目：撰写结题报告\n";
                todoFile << "- 论文：提升论文质量\n";
                todoFile << "## 生活 _FOLD\n";
                todoFile << "- 买菜\n";
                todoFile << "##\n";
                todoFile << "> 本周剩 {{DAYS_LEFT_WEEK}} · 本月剩 {{DAYS_LEFT_MONTH}} · 本年剩 {{DAYS_LEFT_YEAR}} 天\n";
                todoFile.close();
            }
            
        }
        TODO_PATH = localTodo;
        confWrite();
    }
}

int APIENTRY _tWinMain(HINSTANCE hInstance,
    HINSTANCE hPrevInstance,
    LPTSTR    lpCmdLine,
    int       nCmdShow)
{
    // DPI 识别：尽量与 Explorer（壁纸层 Progman/WorkerW 的属主，Win10/11 上为 Per-Monitor-V2）
    // 保持一致。否则附着桌面相关的坐标/层级操作容易在多屏或缩放变化后表现异常。
    // 旧代码这里调用 SetProcessDPIAware()（= System 识别），正是造成与 Explorer 不一致的根因。
    // 注意：本调用必须在创建任何窗口/获取任何 DC 之前执行；用动态加载以兼容旧系统并安全回退。
    {
        BOOL dpiOk = FALSE;
        HMODULE hUser32 = GetModuleHandleW(L"user32.dll");
        if (hUser32) {
            typedef BOOL(WINAPI* PFN_SetCtx)(HANDLE);
            PFN_SetCtx pSetCtx = (PFN_SetCtx)GetProcAddress(hUser32, "SetProcessDpiAwarenessContext");
            if (pSetCtx) dpiOk = pSetCtx((HANDLE)-4); // DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2
        }
        if (!dpiOk) {
            // 回退到 Win8.1+ 的 Shcore!SetProcessDpiAwareness(PROCESS_PER_MONITOR_DPI_AWARE)
            HMODULE hShcore = LoadLibraryW(L"Shcore.dll");
            if (hShcore) {
                typedef HRESULT(WINAPI* PFN_SetAw)(int);
                PFN_SetAw pSetAw = (PFN_SetAw)GetProcAddress(hShcore, "SetProcessDpiAwareness");
                if (pSetAw) pSetAw(2); // PROCESS_PER_MONITOR_DPI_AWARE
            }
        }
    }
    hInst = hInstance;
    INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_BAR_CLASSES | ICC_STANDARD_CLASSES | ICC_DATE_CLASSES | ICC_UPDOWN_CLASS };
    InitCommonControlsEx(&icc); // 启用滑动条等通用控件
    Gdiplus::GdiplusStartupInput gdiInput;
    ULONG_PTR gdiToken = 0;
    Gdiplus::GdiplusStartup(&gdiToken, &gdiInput, NULL);

    confCreate();
    //readFromFile(xx, yy, path);

    // 注册窗口类
    WNDCLASS wc = { 0 };
    wc.style = CS_DBLCLKS;   // 启用双击消息（双击卡片编辑 TODO）
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    wc.lpszClassName = _T("DesktopFixedTextClass");
    wc.hbrBackground = NULL; // 不使用背景画刷

    RegisterClass(&wc);

    // 创建窗口样式：无边框、工具窗口、无任务栏按钮、无 Alt+Tab 显示
    // WS_POPUP：无边框
    // WS_VISIBLE：可见
    // WS_EX_TOOLWINDOW：不会在 Alt+Tab 中显示
    // WS_EX_NOACTIVATE：不激活窗口
    // 不使用 WS_EX_APPWINDOW，这样不会在任务栏显示
    DWORD dwStyle = WS_POPUP | WS_VISIBLE;
    DWORD dwExStyle = WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED;

    // 指定窗口大小与位置（例如在屏幕中央）
    // 这里假设窗口大小为 300x100，在屏幕中央显示
    RECT desktopRect;
    GetClientRect(GetDesktopWindow(), &desktopRect);
    RECT rectScreen;
    SystemParametersInfo(SPI_GETWORKAREA, 0, &rectScreen, 0);
    int width = rectScreen.right- rectScreen.left;
    int height = rectScreen.bottom- rectScreen.top;
    int x = (desktopRect.right - width) / 2;
    int y = (desktopRect.bottom - height) / 2;

    readFromFile(x, y);

    width = 64; height = 64; // 占位尺寸，首次渲染由卡片实际尺寸决定
    FindWorkerW();
    
    hWnd = CreateWindowEx(
        dwExStyle,
        wc.lpszClassName,
        NULL,
        dwStyle,
        x, y, width, height,
        NULL,            // 顶层窗口：分层渲染(UpdateLayeredWindow)必须是顶层，不能挂为子窗口
        NULL,
        hInstance,
        NULL);

    if (!hWnd)
        return 0;

    AddTrayIcon(hWnd);

    RenderTip(hWnd); // 首次绘制

    // 应用已保存的显示模式（附着桌面 / 始终置顶）
    ApplyDisplayMode(hWnd, g_displayMode);

    // 消息循环
    MSG msg;
    while (GetMessage(&msg, NULL, 0, 0))
    {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }

    Gdiplus::GdiplusShutdown(gdiToken);
    return (int)msg.wParam;
}

//
//  函数: MyRegisterClass()
//
//  目标: 注册窗口类。
//
ATOM MyRegisterClass(HINSTANCE hInstance)
{
    WNDCLASSEXW wcex;

    wcex.cbSize = sizeof(WNDCLASSEX);

    wcex.style          = CS_HREDRAW | CS_VREDRAW | CS_DBLCLKS;
    wcex.lpfnWndProc    = WndProc;
    wcex.cbClsExtra     = 0;
    wcex.cbWndExtra     = 0;
    wcex.hInstance      = hInstance;
    wcex.hIcon          = LoadIcon(hInstance, MAKEINTRESOURCE(IDI_DESKTOPTIP));
    wcex.hCursor        = LoadCursor(nullptr, IDC_ARROW);
    wcex.hbrBackground  = (HBRUSH)(COLOR_WINDOW+1);
    wcex.lpszMenuName   = MAKEINTRESOURCEW(IDC_DESKTOPTIP);
    wcex.lpszClassName  = szWindowClass;
    wcex.hIconSm        = LoadIcon(wcex.hInstance, MAKEINTRESOURCE(IDI_SMALL));

    return RegisterClassExW(&wcex);
}

//
//   函数: InitInstance(HINSTANCE, int)
//
//   目标: 保存实例句柄并创建主窗口
//
//   注释:
//
//        在此函数中，我们在全局变量中保存实例句柄并
//        创建和显示主程序窗口。
//
BOOL InitInstance(HINSTANCE hInstance, int nCmdShow)
{
   hInst = hInstance; // 将实例句柄存储在全局变量中

   HWND hWnd = CreateWindowW(szWindowClass, szTitle, WS_OVERLAPPEDWINDOW,
      CW_USEDEFAULT, 0, CW_USEDEFAULT, 0, nullptr, nullptr, hInstance, nullptr);

   if (!hWnd)
   {
      return FALSE;
   }

   ShowWindow(hWnd, nCmdShow);
   UpdateWindow(hWnd);

   return TRUE;
}

// “关于”框的消息处理程序。
INT_PTR CALLBACK About(HWND hDlg, UINT message, WPARAM wParam, LPARAM lParam)
{
    UNREFERENCED_PARAMETER(lParam);
    switch (message)
    {
    case WM_INITDIALOG:
        return (INT_PTR)TRUE;

    case WM_COMMAND:
        if (LOWORD(wParam) == IDOK || LOWORD(wParam) == IDCANCEL)
        {
            EndDialog(hDlg, LOWORD(wParam));
            return (INT_PTR)TRUE;
        }
        break;
    }
    return (INT_PTR)FALSE;
}
