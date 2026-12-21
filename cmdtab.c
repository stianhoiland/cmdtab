#include <math.h>

#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#define _CRTDBG_MAP_ALLOC
#define COBJMACROS

//#undef _DEBUG

#define NOGDICAPMASKS
#define NOMENUS
#define NOICONS
#define NOKEYSTATES
#define OEMRESOURCE
#define NOATOM
#define NOCLIPBOARD
#define NOCOLOR
#define NOKERNEL
#define NONLS
#define NOMEMMGR
#define NOMETAFILE
#define NOMINMAX
#define NOOPENFILE
#define NOSCROLL
#define NOSERVICE
#define NOSOUND
#define NOCOMM
#define NOKANJI
#define NOHELP
#define NOPROFILER
#define NODEFERWINDOWPOS
#define NOMCX

#include <windows.h>
#include <crtdbg.h>
#include <shellapi.h> // Only used by StringFileName for PathFindFileNameW?
#include <shlwapi.h>
#include <dwmapi.h>
#include <pathcch.h>
#include <strsafe.h>
#include <initguid.h>
#include <commoncontrols.h>
#include <mmsystem.h> // PlaySound
#include <shellscalingapi.h> // GetDpiForMonitor

#ifdef _MSC_VER
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "shlwapi.lib") // Only used by StringFileName for PathFindFileNameW?
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "pathcch.lib")
#pragma comment(lib, "version.lib")
#pragma comment(lib, "winmm.lib") // PlaySound
#pragma comment(lib, "shcore.lib") // GetDpiForMonitor
#pragma comment(linker, "/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='amd64' publicKeyToken='6595b64144ccf1df' language='*'\"")
#endif

//==============================================================================
// Utility belt
//==============================================================================

#define countof(a) (ptrdiff_t)(sizeof(a)/sizeof(*a))
#define string(str) {str,countof(str)-1}

#define false 0
#define true 1

typedef unsigned char        u8;
typedef wchar_t             u16; // "Microsoft implements wchar_t as a two-byte unsigned value."
typedef unsigned int        u32;
typedef unsigned long long  u64;
typedef signed short        i16;
typedef signed int          i32;
typedef signed long long    i64;
typedef float               f32;
typedef signed int         bool;
typedef size_t               uz;
typedef ptrdiff_t            iz;
typedef void *           handle;
typedef struct string    string;

struct string {
	u16 text[MAX_PATH];
	i16 length; // < 0 indicates error
};

static string UWPAppHostExe      = string(L"ApplicationFrameHost.exe");
static string UWPAppHostClass    = string(L"ApplicationFrameWindow");
static string UWPCoreWindowClass = string(L"Windows.UI.Core.CoreWindow");
static string UWPAppsPath        = string(L"C:\\Program Files\\WindowsApps");

static i16 StringLength(u16 *s1, i16 max)
{
	// Wrangle HRESULT and size_t -> i16 (i16 max = 0x7FFF, u16 max = 0xFFFF)
	uz length;
	if (SUCCEEDED(StringCchLengthW(s1, max, &length))) {
		return length;
	} else {
		return -1;
	}
}

static bool StringsAreEqual(string *s1, string *s2)
{
	// Reverse compare strings
	// Compare in reverse since this function is mostly used to compare file
	// paths, which are often unique yet have long identical prefixes
	if (s1->length != s2->length) {
		return false;
	}
	for (int i = s1->length - 1; i >= 0; i--) {
		if (s1->text[i] != s2->text[i]) {
			return false;
		}
	}
	return true;
}

static bool StringEndsWith(string *s1, string *s2)
{
	return s1->length >= s2->length && !memcmp(s1->text + s1->length - s2->length, s2->text, s2->length);
}

static string StringFileName(string *filepath, bool extension)
{
	// aka. basename
	string name = {0};
	u16 *filename = PathFindFileNameW(filepath->text);
	bool ok = SUCCEEDED(StringCchCopyNW(name.text, countof(name.text)-1, filename, filepath->length - (filename - filepath->text)));
	if (!extension) {
		ok = ok && SUCCEEDED(PathCchRemoveExtension(name.text, countof(name.text)));
	}
	name.length = StringLength(name.text, countof(name.text));
	if (name.length <= 0 || !ok) {
		name.length = -1;
	}
	return name;
}

static i64 StartMeasuring(void)
{
	i64 start;
	QueryPerformanceCounter((LARGE_INTEGER *)&start);
	return start;
}

static i64 FinishMeasuring(i64 start)
{
	i64 end, frequency;
	QueryPerformanceCounter((LARGE_INTEGER *)&end);
	QueryPerformanceFrequency((LARGE_INTEGER *)&frequency);
	return ((end - start) * 1000) / frequency;
}

static void Print(u16 *fmt, ...)
{
	u16 buffer[2048], *end;
	va_list args;
	va_start(args, fmt);
	StringCchVPrintfExW(buffer, countof(buffer)-1, &end, NULL, 0, fmt, args);
	va_end(args);
	#ifdef _MSC_VER
	  OutputDebugStringW(buffer);
	#else
	  WriteConsoleW(GetStdHandle(STD_OUTPUT_HANDLE), buffer, end - buffer, NULL, NULL);
	#endif
}

static void Log(u16 *fmt, ...)
{
	#ifdef _DEBUG
	u16 buffer[2048], *end;
	va_list args;
	va_start(args, fmt);
	StringCchVPrintfExW(buffer, countof(buffer)-1, &end, NULL, 0, fmt, args);
	va_end(args);
	#ifdef _MSC_VER
	  OutputDebugStringW(buffer);
	#else
	  WriteConsoleW(GetStdHandle(STD_OUTPUT_HANDLE), buffer, end - buffer, NULL, NULL);
	#endif
	#endif
}

static void Error(handle hwnd, u16 *fmt, ...)
{
	u16 buffer[2048], *end;
	va_list args;
	va_start(args, fmt);
	StringCchVPrintfExW(buffer, countof(buffer)-1, &end, NULL, 0, fmt, args);
	va_end(args);
	#ifdef _MSC_VER
	  OutputDebugStringW(buffer);
	#else
	  WriteConsoleW(GetStdHandle(STD_OUTPUT_HANDLE), buffer, end - buffer, NULL, NULL);
	#endif
	SetForegroundWindow(GetLastActivePopup(hwnd));
	MessageBoxW(hwnd, buffer, L"cmdtab", MB_OK | MB_ICONERROR | MB_TASKMODAL);
}

static bool Ask(handle hwnd, u16 *fmt, ...)
{
	u16 buffer[2048];
	va_list args;
	va_start(args, fmt);
	StringCchVPrintfW(buffer, countof(buffer)-1, fmt, args);
	va_end(args);
	SetForegroundWindow(GetLastActivePopup(hwnd));
	return MessageBoxW(hwnd, buffer, L"cmdtab", MB_YESNO | MB_ICONQUESTION | MB_TASKMODAL) == IDYES;
}

static string GetWindowClass(handle hwnd)
{
	string class = {0};
	class.length = (i16)GetClassNameW(hwnd, class.text, countof(class.text));
	if (class.length <= 0) {
		class.length = -1;
	}
	return class;
}

static BOOL CALLBACK _GetCoreWindow(HWND child, LPARAM lparam)
{
	// EnumChildProc used by GetCoreWindow
	// Set inout 'lparam' to hosted core window
	string class = GetWindowClass(child);
	if (StringsAreEqual(&class, &UWPCoreWindowClass)) {
		*(handle *)lparam = child;
		return false;
	} else {
		return true; // Return true to continue EnumChildWindows
	}
}

static handle GetCoreWindow(handle hwnd)
{
	string class = GetWindowClass(hwnd);
	if (StringsAreEqual(&class, &UWPAppHostClass)) {
		handle hwnd2 = hwnd;
		EnumChildWindows(hwnd, _GetCoreWindow, (LPARAM)&hwnd2); // _GetCoreWindow sets 'hwnd2' to hosted core window, if any
		return hwnd2;
	} else {
		return hwnd;
	}
}

static handle GetAppHost(handle hwnd)
{
	string class = GetWindowClass(hwnd);
	if (StringsAreEqual(&class, &UWPCoreWindowClass)) {
		return GetAncestor(hwnd, GA_PARENT); // TODO Test
	} else {
		return hwnd;
	}
}

static bool IsAltTabWindow(handle hwnd)
{
	if (!IsWindowVisible(hwnd)) {
		return false;
	}
	int cloaked = 0;
	DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloaked, sizeof cloaked);
	if (cloaked) {
		return false;
	}
	if (GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_APPWINDOW) {
		return true;
	}
	if (GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_NOACTIVATE ||
		GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) {
		return false;
	}
	return true;
}

static string GetExePath(handle hwnd)
{
	string path = {0};
	ULONG pid;
	GetWindowThreadProcessId(hwnd, &pid);
	handle process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, false, pid);
	if (!process || process == INVALID_HANDLE_VALUE) {
		Log(L"WARNING couldn't open process with pid: %u\n", pid);
		return path;
	}
	ULONG length = countof(path.text);
	BOOL ok = QueryFullProcessImageNameW(process, 0, path.text, &length);
	CloseHandle(process);
	if (ok) {
		path.length = length;
	} else {
		Log(L"WARNING couldn't get exe path for process with pid: %u\n", pid);
	}
	if (path.length <= 0) {
		path.length = -1;
	}
	return path;
}

static string GetWindowTitle(handle hwnd)
{
	string title = {0};
	title.length = GetWindowTextW(hwnd, title.text, countof(title.text));
	if (title.length <= 0) {
		title.length = -1;
	}
	return title;
}

static void LogWindow(handle hwnd)
{
	if (hwnd) {
		#ifdef _DEBUG
		string filepath = GetExePath(hwnd);
		if (filepath.length <= 0) return;
		string filename = StringFileName(&filepath, false);
		string class = GetWindowClass(hwnd);
		string title = GetWindowTitle(hwnd);
		u16 *wsShowState        = (GetWindowLongPtrW(hwnd, GWL_STYLE) & WS_MINIMIZE) ? L" (minimized) " :
                                  (GetWindowLongPtrW(hwnd, GWL_STYLE) & WS_MAXIMIZE) ? L" (maximized) " : L" ";
		u16 *wsChild            = (GetWindowLongPtrW(hwnd, GWL_STYLE) & WS_CHILD) ? L"child" : L"parent";
		u16 *wsVisible          = (GetWindowLongPtrW(hwnd, GWL_STYLE) & WS_VISIBLE) ? L", visible" : L", hidden";
		u16 *exAppWindow        = (GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_APPWINDOW) ? L", appwindow" : L"";
		u16 *exNoActivate       = (GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_NOACTIVATE) ? L", noactivate" : L"";
		u16 *exToolWindow       = (GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) ? L", toolwindow" : L"";
		u16 *exTopMost          = (GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST) ? L", topmost" : L"";
		u16 *wsDisabled         = (GetWindowLongPtrW(hwnd, GWL_STYLE) & WS_DISABLED) ? L", disabled" : L", enabled";
		u16 *wsPopup            = (GetWindowLongPtrW(hwnd, GWL_STYLE) & WS_POPUP) ? L", popup" : L"";
		u16 *wsOverlapped       = (GetWindowLongPtrW(hwnd, GWL_STYLE) & WS_OVERLAPPED) ? L", tiled/overlapped" : L"";
		u16 *wsDlgFrame         = (GetWindowLongPtrW(hwnd, GWL_STYLE) & WS_DLGFRAME) ? L", dlgframe" : L"";
		u16 *exDlgModalFrame    = (GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_DLGMODALFRAME) ? L", dlgmodalframe" : L"";
		u16 *exLayered          = (GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_LAYERED) ? L", layered" : L"";
		u16 *exComposited       = (GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_COMPOSITED) ? L", composited" : L"";
		u16 *exPaletteWindow    = (GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_PALETTEWINDOW) ? L", palettewindow" : L"";
		u16 *exOverlappedWindow = (GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_OVERLAPPEDWINDOW) ? L", exoverlappedwindow" : L"";
		Log(L"%p { %s, %s }%s\"%.32s\"", hwnd, filename.text, class.text, wsShowState, title.text);
		Log(L" (%s%s%s%s%s%s%s%s%s%s%s%s%s%s%s)\n",
			wsChild, wsVisible, exAppWindow, exNoActivate, exToolWindow, exTopMost,
			wsDisabled, wsPopup, wsOverlapped, wsDlgFrame, exDlgModalFrame, exLayered, exComposited, exPaletteWindow, exOverlappedWindow);
		#else
		Log(L"%p\n", hwnd);
		#endif
	} else {
		Log(L"NULL hwnd\n");
	}
}

static string GetAppName(string *filepath)
{
	// Query version info for pretty application name. See cmdtab's own cmdtab.rc file for an idea of the data that is queried

	string name = {0};

	struct {
		void *data;
		u32 size;
	} versionInfo;

	if (!(versionInfo.size = GetFileVersionInfoSizeW(filepath->text, NULL))) {
		goto abort;
	}
	if (!(versionInfo.data = HeapAlloc(GetProcessHeap(), 0, versionInfo.size))) {
		goto abort;
	}
	if (!GetFileVersionInfoW(filepath->text, 0, versionInfo.size, versionInfo.data)) {
		goto free;
	}

	struct {
		u16 language;
		u16 codepage;
	} *translation;

	if (!VerQueryValueW(versionInfo.data, L"\\VarFileInfo\\Translation", (void *)&translation, NULL)) {
		goto free;
	}

	u16 key[MAX_PATH];

	struct {
		u16 *text;
		u32 length;
	} value;

	// Prefer the pretty application name in the "FileDescription" field
	StringCchPrintfW(key, countof(key), L"\\StringFileInfo\\%04x%04x\\FileDescription", translation[0].language, translation[0].codepage);

	if (VerQueryValueW(versionInfo.data, key, (void *)&value.text, &value.length) && StringLength(value.text, value.length) > 0) {
		goto success;
	}

	// Fall back to "ProductName" if "FileDescription" is empty. Example: Github Desktop
	StringCchPrintfW(key, countof(key), L"\\StringFileInfo\\%04x%04x\\ProductName", translation[0].language, translation[0].codepage);

	if (VerQueryValueW(versionInfo.data, key, (void *)&value.text, &value.length) && StringLength(value.text, value.length) > 0) {
		goto success;
	}

	// Fall back to base filename if "ProductName" is empty
	name = StringFileName(filepath, false);
	goto free;

	success:
		if (SUCCEEDED(StringCchCopyNW(name.text, countof(name.text)-1, value.text, value.length))) {
			name.length = value.length < countof(name.text) ? value.length : countof(name.text);
		} else {
			name.length = -1;
		}
	free:
		HeapFree(GetProcessHeap(), 0, versionInfo.data);
	abort:
		return name;
}

static handle GetAppIcon(string *filepath)
{
	//IsImmersiveProcess();
	//GetApplicationUserModelId(); // appmodel.h

	// From Raymond Chen: https://stackoverflow.com/a/12429114/659310
	//
	// Requires the following:
	//
	// #define COBJMACROS
	// #include "commoncontrols.h"
	//
	// SHGetFileInfoW docs:
	//   "You should call this function from a background thread. Failure to do
	//    so could cause the UI to stop responding." (docs)
	//   "If SHGetFileInfo returns an icon handle in the hIcon member of the
	//    SHFILEINFO structure pointed to by psfi, you are responsible for
	//    freeing it with DestroyIcon when you no longer need it." (docs)
	//   "You must initialize Component Object Model (COM) with CoInitialize or
	//    OleInitialize prior to calling SHGetFileInfo." (docs)
	//
	// NOTE: Can also check out SHDefExtractIcon
	//       https://devblogs.microsoft.com/oldnewthing/20140501-00/?p=1103

	//if (FAILED(CoInitialize(NULL))) {
	//	return NULL;
	//}
	IImageList *list = {0};
	if (FAILED(SHGetImageList(SHIL_JUMBO, &IID_IImageList, (void **)&list))) {
		return NULL;
	}
	SHFILEINFOW info = {0};
	if (!SHGetFileInfoW(filepath->text, 0, &info, sizeof info, SHGFI_SYSICONINDEX)) { // 2nd arg: -1, 0 or FILE_ATTRIBUTE_NORMAL
		Print(L"suspicious SHGetFileInfoW return"); // SHGetFileInfoW has special return with SHGFI_SYSICONINDEX flag, which I think should never fail (docs unclear?)
		#ifdef _DEBUG
		__debugbreak();
		#endif
		IImageList_Release(list);
		return NULL;
	}
	HICON icon = {0};
	IImageList_GetIcon(list, info.iIcon, ILD_TRANSPARENT, &icon);
	IImageList_Release(list);
	return icon; // Caller is responsible for calling DestroyIcon
}

static bool IsDarkModeEnabled(void)
{
	ULONG value;
	ULONG size = sizeof value;
	if (!RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", L"AppsUseLightTheme", RRF_RT_DWORD, NULL, &value, &size)) {
		return !value; // 'value' is true for light mode
	} else {
		return true; // Default to dark mode
	}
}

static u32 GetAccentColor(void)
{
	ULONG value;
	ULONG size = sizeof value;
	if (!RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\DWM\\", L"AccentColor", RRF_RT_DWORD, NULL, &value, &size)) {
		return value;
	} else {
		//       AABBGGRR
		return 0xFFFFC24C; // Default to aqua color, sampled from Windows 11 Alt-Tab
	}
}

static void SetAutorun(bool enabled, u16 *keyname, u16 *args)
{
	string filepath;
	string target;
	filepath.length = GetModuleFileNameW(NULL, filepath.text, countof(filepath.text)-1); // Get filepath of current module
	if (filepath.length <= 0) {
		filepath.length = -1;
	}
	StringCchPrintfW(target.text, countof(target.text)-1, L"\"%s\" %s", filepath.text, args);
	target.length = StringLength(target.text, countof(target.text));
	if (target.length <= 0) {
		target.length = -1;
	}
	HKEY regkey;
	i32 success; // BUG Not checking 'success' below
	if (enabled) {
		success = RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, NULL, 0, KEY_SET_VALUE, NULL, &regkey, NULL);
		success = RegSetValueExW(regkey, keyname, 0, REG_SZ, (UCHAR *)target.text, target.length * sizeof *target.text); // TODO Oof, that's a nasty cast
		success = RegCloseKey(regkey);
	} else {
		success = RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, KEY_ALL_ACCESS, &regkey);
		success = RegDeleteValueW(regkey, keyname);
		success = RegCloseKey(regkey);
	}
	(void)success;
}

static int GetRegKey(u16 *keyname) {
	ULONG value;
	ULONG size = sizeof value;
	if (!RegGetValueW(HKEY_CURRENT_USER, L"Software\\stianhoiland\\cmdtab\\", keyname, RRF_RT_DWORD, NULL, &value, &size)) {
		return value;
	} else {
		return -1;
	}
}

static void SetRegKey(u16 *keyname, int value) {
	HKEY regkey;
	i32 success; // BUG Not checking 'success' below
	success = RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\stianhoiland\\cmdtab\\", 0, NULL, 0, KEY_SET_VALUE, NULL, &regkey, NULL);
	success = RegSetValueExW(regkey, keyname, 0, REG_DWORD, (VOID *)&value, 4);
	success = RegCloseKey(regkey);
	(void)success;
}

static bool IsKeyDown(u32 key)
{
	return (bool)(GetAsyncKeyState(key) & 0x8000);
}

static bool ReportWindowHandle(handle hwnd, handle target)
{
	// Tell user the executable name and class so they can add it to the blacklist
	string class = GetWindowClass(target);
	string path = GetExePath(target);
	string name = StringFileName(&path, false);

	u16 buffer[2048];
	StringCchPrintfW(buffer, countof(buffer)-1, L"Add to blacklist?\n\nName:\t%s\nClass:\t%s\n\nPress Ctrl+C to copy this message.\n\nNote: Blacklist not working yet, it does nothing, TODO!", name.text, class.text);
	SetForegroundWindow(GetLastActivePopup(hwnd));
	return MessageBoxW(hwnd, buffer, L"cmdtab", MB_OK | MB_ICONASTERISK | MB_TASKMODAL) == IDYES;
}

static void ReceiveLastInputEvent(void)
{
	// Oh my, the fucking rabbit hole...
	//
	// This is a hack (one of many flavors) to bypass the restrictions on setting the foreground window
	// https://github.com/microsoft/PowerToys/blob/7d0304fd06939d9f552e75be9c830db22f8ff9e2/src/modules/fancyzones/FancyZonesLib/util.cpp#L376
	//
	// There's also all kinds of issues with stuck Alt-key that I've had to
	// figure out. See SendModKeysUp and KeyboardHookProcedure for more info.
	SendInput(1, &(INPUT){.type = INPUT_MOUSE}, sizeof(INPUT));
}

static void ShowWindowX(handle hwnd) // ShowWindow already taken
{
	if (GetForegroundWindow() != hwnd) {
		if (IsIconic(hwnd)) {
			ShowWindow(hwnd, SW_RESTORE);
		} else {
			ShowWindow(hwnd, SW_SHOWNA);
		}
		if (SetForegroundWindow(GetLastActivePopup(GetAppHost(hwnd)))) {
			Log(L"switch to ");
			LogWindow(hwnd);
		} else {
			Log(L"ERROR couldn't switch to:");
			LogWindow(hwnd);
			PlaySound(L"SystemHand", NULL, SND_ASYNC);
			//HideSwitcher(); // need forward decl
		}
	} else {
		Log(L"switch to: already foreground\n");
	}
}

static void HideWindow(handle hwnd)
{
	// WARNING Can't use this because we filter out hidden windows
	ShowWindow(hwnd, SW_HIDE); // Yes, call ShowWindow to hide window...
}

static void MinimizeWindow(handle hwnd)
{
	Log(L"minimize window ");
	LogWindow(hwnd);
	PostMessageW(hwnd, WM_SYSCOMMAND, SC_MINIMIZE, 0);
}

static void CloseWindowX(handle hwnd) // CloseWindow already taken
{
	Log(L"close window ");
	LogWindow(hwnd);
	PostMessageW(hwnd, WM_CLOSE, 0, 0);
}

static void TerminateWindowProcess(handle hwnd)
{
	ULONG pid;
	GetWindowThreadProcessId(hwnd, &pid);
	handle process = OpenProcess(PROCESS_TERMINATE, false, pid); // NOTE See GetProcessHandleFromHwnd
	if (!process || process == INVALID_HANDLE_VALUE || !TerminateProcess(process, 0)) {
		Log(L"ERROR couldn't terminate process with pid: %u\n", pid);
	}
	if (process) CloseHandle(process);
}

static u32 GetDpiForMouseMonitor(void)
{
	POINT mousePos = {0};
	GetCursorPos(&mousePos);
	HMONITOR mouseMonitor = MonitorFromPoint(mousePos, MONITOR_DEFAULTTONEAREST);
	UINT dpiX, dpiY;
	GetDpiForMonitor(mouseMonitor, 0, &dpiX, &dpiY);
	return (u32)dpiX;
}

static void AttachDebugConsole(wchar_t *title)
{
	FILE *out;
	FILE *err;
	AllocConsole();
	freopen_s(&out, "CONOUT$", "w", stdout);
	freopen_s(&err, "CONOUT$", "w", stderr);
	SetConsoleTitle(title ? title : L"");
}

//==============================================================================
// cmdtab impl
//==============================================================================

// Settings
struct ini {
	// Hotkeys
	struct { u32 mod, key, enabled; } hotkeyForApps;
	struct { u32 mod, key, enabled; } hotkeyForWindows;
	// Behavior
	bool groupByApp;
	bool fastSwitchingForApps;
	bool fastSwitchingForWindows;
	bool showSwitcherForApps;
	bool showSwitcherForWindows;
	bool wrapbump;
	// Appearance
	bool darkmode;
	u32 switcherHorzMargin;
	u32 switcherVertMargin;
	u32 iconSize;
	u32 iconHorzMargin;
	u32 fontSize;
	// Blacklist
	struct identifier {
		u16 *filename;          // Filename without file extension, ex. "explorer". Can be NULL
		u16 *windowClass;       // Window class name. Can be NULL
	} blacklist[32];
};

struct app {
	string path;                // Full path of app executable
	string title;               // Product description/name from ver. info, or filename without extension as fallback
	handle icon;                // Big app icon
	handle windows[64];         // App windows that can be switched to
	iz windowsCount;            // Number of elements in 'windows' array
};

struct gui {
	f32 drawScale; // DPI scale of the monitor where the cursor is, which is where the switcher will be displayed
	RECT drawRect; // Size of the scaled off-screen bitmap
	u32 switcherHorzMargin;
	u32 switcherVertMargin;
	u32 iconSize;
	u32 iconHorzMargin;
	u32 selOutline;
	u32 selRadius;
	u32 selHorzOff;
	u32 selVertOff;
};

static handle      Mutex;           // Singleton mutex to prevent running more than one cmdtab instance
static struct ini  Config;          // cmdtab settings
static handle      HistoryHooks[2]; // Hook handles for WinEvent window activation hooks
static handle      History[128];    // Window handles from window activation events (MRU). Deduplicated, so prior activations are moved to the front
static iz          HistoryCount;    // Number of elements in 'History' array
static handle      KeyboardHook;    // Handle for low-level keyboard hook
static u8          Keyboard[32];    // 256 bits to track key repeat for low-level keyboard hook
static struct app  Apps[128];       // Apps to be displayed in switcher
static iz          AppsCount;       // Number of elements in 'Apps' array
static struct app *SelectedApp;     // Pointer to one of the elements in 'Apps' array. The app for the 'SelectedWindow'
static handle     *SelectedWindow;  // Currently selected window in switcher. Non-NULL indicates switcher is active
// GUI
static handle      Switcher;        // Handle for main window (aka. switcher)
static handle      DrawingContext;  // Drawing context for double-buffered drawing of switcher window
static handle      DrawingBitmap;   // Off-screen bitmap used for double-buffered drawing of switcher
static u32        *DrawingPixels;   // The bitmap's pixels (premultiplied, top-down)
static i32         DrawingW, DrawingH; // Size of the bitmap in pixels
static u32         IconGeneration;  // Goes up whenever the app list (and its icons) is rebuilt
static struct gui  DrawingDims;     // Scaled dimensions of GUI elements. Updated on resize
static HBRUSH      DrawingBg;       // Window background
static HBRUSH      SelectionBg;     // Selection background
static HPEN        SelectionOutline;// Selection rectangle pen
static HPEN        MouseOutline;    // Mouseover rectangle pen
static HPEN        NoneOutline;     // Pen with window background color
static i32         MouseX, MouseY;  // Mouse position, for highlighting and clicking app icons in switcher
static bool        MouseDown;       // Is left mouse button down?
static struct app *MouseApp;        // Pointer to one of the elements in 'Apps' array. The app under MouseX,MouseY


//================
// Initialization
//================

static LRESULT CALLBACK SwitcherWindowProcedure(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam);
static VOID    CALLBACK EventHookProcedure(HWINEVENTHOOK hook, ULONG event, HWND hwnd, LONG objectid, LONG childid, ULONG threadid, ULONG timestamp);
static LRESULT CALLBACK KeyboardHookProcedure(INT code, WPARAM wparam, LPARAM lparam);

static void InitConfig(void)
{
	// Default cmdtab settings
	Config = (struct ini){
		// Hotkeys
		.hotkeyForApps =    { 0x38, 0x0F, true }, // Alt-Tab in scancodes, must be updated during runtime, see InitConfig
		.hotkeyForWindows = { 0x38, 0x29, true }, // Alt-Tilde/Backquote in scancodes, must be updated during runtime, see InitConfig
		// Behavior
		.groupByApp              = true,
		.fastSwitchingForApps    = false,
		.fastSwitchingForWindows = true,
		.showSwitcherForApps     = true,
		.showSwitcherForWindows  = false,
		.wrapbump                = true,
		// Appearance
		.darkmode                = false,
		.switcherHorzMargin      = 24,
		.switcherVertMargin      = 38,
		.iconSize                = 128, // Same as the largest macOS switcher icons
		.iconHorzMargin          = 12,
		.fontSize                = 16,
		// Blacklist
		.blacklist = {
			{ NULL,                       L"ApplicationFrameWindow" },
			{ L"SearchHost",              L"Windows.UI.Core.CoreWindow" },
			{ L"StartMenuExperienceHost", L"Windows.UI.Core.CoreWindow" },
		},
	};
	// Initialize runtime-dependent settings, like those dependent on user's current kbd layout
	// The default key2 is scan code 0x29 (hex) / 41 (decimal)
	// This is the key that is physically below Esc, left of 1 and above Tab
	Config.hotkeyForApps.mod = MapVirtualKeyW(Config.hotkeyForApps.mod, MAPVK_VSC_TO_VK_EX);
	Config.hotkeyForApps.key = MapVirtualKeyW(Config.hotkeyForApps.key, MAPVK_VSC_TO_VK_EX);
	Config.hotkeyForWindows.mod = MapVirtualKeyW(Config.hotkeyForWindows.mod, MAPVK_VSC_TO_VK_EX);
	Config.hotkeyForWindows.key = MapVirtualKeyW(Config.hotkeyForWindows.key, MAPVK_VSC_TO_VK_EX);

	Config.groupByApp = GetRegKey(L"groupByApp");

	Config.darkmode = IsDarkModeEnabled();
	Log(L"darkmode %s\n", Config.darkmode ? L"YES" : L"NO");
}

static bool HasDebugLaunchArgument(u16 *args)
{
	return !!wcsstr(args, L"--debug");
}

static bool HasAutorunLaunchArgument(u16 *args)
{
	return !!wcsstr(args, L"--autorun");
}

static void AskAutorun(void)
{
	#ifndef _DEBUG // Can't be bothered to be asked about this every single debug run
	SetAutorun(Ask(Switcher, L"Start cmdtab automatically?\nRelaunch cmdtab.exe to change your mind."), L"cmdtab", L"--autorun");
	#endif
}

static bool AlreadyRunning(void)
{
	Mutex = CreateMutexW(NULL, true, L"cmdtabMutex");
	return GetLastError() == ERROR_ALREADY_EXISTS;
}

static void QuitSecondInstance(void)
{
	MessageBoxW(NULL, L"cmdtab is already running.", L"cmdtab", MB_OK | MB_ICONINFORMATION | MB_TASKMODAL);
	ExitProcess(0);
}

static void InitWindowActivationTracking(void)
{
	// Install event hooks for foreground window changes. Raymond Chen: https://devblogs.microsoft.com/oldnewthing/20130930-00/?p=3083
	HistoryHooks[0] = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, NULL, EventHookProcedure, 0, 0, WINEVENT_OUTOFCONTEXT);
	HistoryHooks[1] = SetWinEventHook(EVENT_OBJECT_UNCLOAKED, EVENT_OBJECT_UNCLOAKED, NULL, EventHookProcedure, 0, 0, WINEVENT_OUTOFCONTEXT);
}

static void InitKeyboardHook(void)
{
	// Install keyboard hook
	KeyboardHook = SetWindowsHookExW(WH_KEYBOARD_LL, KeyboardHookProcedure, NULL, 0);
}

static void InitSwitcherWindow(handle instance)
{
	// Create switcher window
	WNDCLASSEXW wcex = {0};
	wcex.cbSize = sizeof wcex;
	wcex.lpfnWndProc = SwitcherWindowProcedure;
	wcex.hInstance = instance;
	wcex.hCursor = LoadCursorW(NULL, IDC_ARROW);
	wcex.lpszClassName = L"cmdtabSwitcher";
	// TOOLWINDOW so the switcher itself does not appear as an Alt-Tab window (see IsAltTabWindow)
	Switcher = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_LAYERED /* Per-pixel transparency */, MAKEINTATOM(RegisterClassExW(&wcex)), NULL, 0, 0, 0, 0, 0, NULL, NULL, instance, NULL);
	// Clear all window styles for very plain window
	SetWindowLongW(Switcher, GWL_STYLE, 0);
	// Rounded window corners
	// The rounded shape is drawn by cmdtab itself (see DrawPanel), so Windows must not round or frame it
	DWM_WINDOW_CORNER_PREFERENCE corners = DWMWCP_DONOTROUND;
	DwmSetWindowAttribute(Switcher, DWMWA_WINDOW_CORNER_PREFERENCE, &corners, sizeof corners);
}

static int RunCmdTab(handle instance, u16 *args)
{
	if (HasDebugLaunchArgument(args)) {
		AttachDebugConsole(L"cmdtab Debug Output");
	}

	Print(L"ARGS: %s\n", args);

	if (!HasAutorunLaunchArgument(args)) {
		AskAutorun();
	}
	if (AlreadyRunning()) {
		QuitSecondInstance();
	}

	// Initialize runtime-dependent settings, for example dependent on user's current kbd layout
	InitConfig();

	//
	i32 _ = CoInitialize(NULL);

	InitSwitcherWindow(instance);
	InitWindowActivationTracking();
	InitKeyboardHook();

	// Run message loop
	for (MSG msg; GetMessageW(&msg, Switcher, 0, 0) > 0;) DispatchMessageW(&msg); // Not handling -1 errors. Whatever

	// Uninstall keyboard & event hooks
	UnhookWindowsHookEx(KeyboardHook);
	UnhookWinEvent(HistoryHooks[1]);
	UnhookWinEvent(HistoryHooks[0]);

	//
	CoUninitialize();

	if (Mutex) ReleaseMutex(Mutex);

	Log(L"cmdtab quit\n");
	bool hasLeaks = _CrtDumpMemoryLeaks();
	Log(L"leaks? %s\n", hasLeaks ? L"YES" : L"No leaks.");
	if (hasLeaks) {
		Error(NULL, L"There were memory leaks.");
	}
	return hasLeaks;
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPWSTR lpCmdLine, int nShowCmd)
{
	return RunCmdTab(hInstance, lpCmdLine);
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nShowCmd)
{
	return RunCmdTab(hInstance, GetCommandLineW());
}

//=============
// Application
//=============

static void PrintApps(void)
{
	int windowsCount = 0;
	for (int i = 0; i < AppsCount; i++) {
		Log(L"%i ", i);
		struct app *app = &Apps[i];
		LogWindow(app->windows[0]);
		windowsCount += app->windowsCount;
		for (int j = 1; j < app->windowsCount; j++) {
			Log(L"  %i ", j);
			LogWindow(app->windows[j]);
		}
	}
	Log(L"%i apps %i windows, %i history:\n", AppsCount, windowsCount, HistoryCount);
	// And print History
	for (int i = 0; i < HistoryCount; i++) {
		Log(L"%i ", i);
		LogWindow(History[i]);
	}
}

static bool WindowIsBlacklisted(string *filename, string *windowClass)
{
	#define wcseq(str1, str2) (wcscmp(str1, str2) == 0)

	// Iterate blacklist. I allow three kinds of entries in the black list:
	// 1) {name,class} both name and class are specified and both must match
	// 2) {name,NULL}  only name is specified and must match
	// 3) {NULL,class} only class is specified and must match
	// 4) {NULL,NULL}  terminates array

	for (iz i = 0; i < countof(Config.blacklist); i++) {
		struct identifier ignored = Config.blacklist[i];
		if (ignored.filename && ignored.windowClass) {
			if (wcseq(ignored.filename, filename->text) &&
				wcseq(ignored.windowClass, windowClass->text)) {
				return true;
			}
		} else if (ignored.filename && !ignored.windowClass && wcseq(ignored.filename, filename->text)) {
			return true;
		} else if (!ignored.filename && ignored.windowClass && wcseq(ignored.windowClass, windowClass->text)) {
			return true;
		} else if (!ignored.filename && !ignored.windowClass) {
			break;
		}
	}
	return false;
}

static void AddToHistory(handle hwnd) {
	// Get hosted window in case of UWP host
	hwnd = GetCoreWindow(hwnd);
	// Already added and first?
	if (History[0] == hwnd) {
		Log(L"(already first in history) ");
		Log(L"activate window %s", GetAppHost(hwnd) != hwnd ? L"(uwp) " : L"");
		LogWindow(hwnd);
		return;
	}
	// Find 'hwnd' in previous history, shift other hwnds down to position of 'hwnd', and put 'hwnd' first
	for (int i = 1; i < HistoryCount; i++) {
		if (History[i] == hwnd) {
			memmove(&History[1], &History[0], sizeof History[0] * i);
			History[0] = hwnd;
			return;
		}
	}

	// 'hwnd' is not already tracked in activation history; so validate and add it

	// Basic checks for eligibility in Alt-Tab
	if (!IsAltTabWindow(hwnd)) {
		Log(L"(ignored) ");
		Log(L"activate window %s", GetAppHost(hwnd) != hwnd ? L"(uwp) " : L"");
		LogWindow(hwnd);
		return;
	}
	// Get module filepath, abort if failed (most likely access denied)
	string filepath = GetExePath(hwnd);
	if (filepath.length <= 0) {
		return; // Don't have to print error, since GetExePath already does that
	}
	// Check window against user-defined blacklist
	string filename = StringFileName(&filepath, false);
	string class = GetWindowClass(hwnd);
	if (WindowIsBlacklisted(&filename, &class)) {
		Log(L"(blacklisted) ");
		Log(L"activate window %s", GetAppHost(hwnd) != hwnd ? L"(uwp) " : L"");
		LogWindow(hwnd);
		return;
	}

	// 'hwnd' is valid and should be added to activation history

	// Shift all hwnds down one position and put 'hwnd' first
	if (HistoryCount < countof(History)) {
		HistoryCount++;
	}
	memmove(&History[1], &History[0], sizeof History[0] * HistoryCount);
	History[0] = hwnd;
	Log(L"activate window %s", GetAppHost(hwnd) != hwnd ? L"(uwp) " : L"");
	LogWindow(hwnd);
}

static void AddToApps(handle hwnd)
{
	// 1. Get hosted window in case of UWP host
	hwnd = GetCoreWindow(hwnd);
	// 2. Basic checks for eligibility in Alt-Tab
	if (!IsAltTabWindow(hwnd)) {
		// These prints are very spammy since looots of windows are ignored
		//Log(L"(ignored) ");
		//Log(L"add window %s", GetAppHost(hwnd) != hwnd ? L"(uwp) " : L"");
		//LogWindow(hwnd);
		return;
	}
	// 3. Get module filepath, abort if failed (most likely access denied)
	string filepath = GetExePath(hwnd);
	if (filepath.length <= 0) {
		return; // Don't have to print error, since GetExePath already does that
	}
	// 4. Check window against user-defined blacklist
	string filename = StringFileName(&filepath, false);
	string class = GetWindowClass(hwnd);
	if (WindowIsBlacklisted(&filename, &class)) {
		Log(L"(blacklisted) ");
		Log(L"add window %s", GetAppHost(hwnd) != hwnd ? L"(uwp) " : L"");
		LogWindow(hwnd);
		return;
	}
	// 5. Find existing app with same module filepath
	struct app *app = NULL;
	for (int i = 0; i < AppsCount; i++) {
		if (StringsAreEqual(&filepath, &Apps[i].path)) {
			app = &Apps[i];
			break;
		}
	}
	// 6. If needed, create new app entry
	if (app && !Config.groupByApp) {
		if (AppsCount >= countof(Apps)) {
			Error(Switcher, L"ERROR reached max. apps\n");
			return;
		}
		// This app is already listed, but we're not grouping by app so create
		// additional entries for each app window and *copy the existing app info*
		// (except title ofc)
		struct app *window = &Apps[AppsCount++];
		if (window->icon) DestroyIcon(window->icon);
		window->path = app->path;
		window->title = GetWindowTitle(hwnd);
		window->icon = app->icon; // TODO Does this lead to double free app->icon?
		window->windowsCount = 0;
		//
		app = window;
	} else if (!app) {
		if (AppsCount >= countof(Apps)) {
			Error(Switcher, L"ERROR reached max. apps\n");
			return;
		}
		string title = Config.groupByApp ? GetAppName(&filepath) : GetWindowTitle(hwnd); // TODO Fall back to app name for empty window titles
		// This app is not previously added, so create new app entry for it
		// Since I reset by truncating (setting AppsCount to 0), make sure to overwrite all struct fields when reusing array slots
		app = &Apps[AppsCount++];
		if (app->icon) DestroyIcon(app->icon); // In fact, I have to do a little lazy cleanup
		app->path = filepath;
		app->title = title;
		app->icon = GetAppIcon(&filepath);
		app->windowsCount = 0; // Same truncation trick here (but hwnds are not structs, so no fields to overwrite)
	}
	if (app->windowsCount >= countof(app->windows)) {
		Error(Switcher, L"ERROR reached max. windows for app\n");
		return;
	}
	// 7. Add window to app's window list (even if only 1 per entry in case of !Config.groupByApp)
	app->windows[app->windowsCount++] = hwnd;
	//
	Log(L"add window %s", GetAppHost(hwnd) != hwnd ? L"(uwp) " : L"");
	LogWindow(hwnd);
}

static void ActivateWindow(handle hwnd)
{
	// Find existing app and window
	struct app *app = NULL;
	handle *window = NULL;
	for (int i = 0; i < AppsCount; i++) {
		app = &Apps[i];
		for (int j = 0; j < app->windowsCount; j++) {
			if (app->windows[j] == hwnd) {
				window = &app->windows[j];
				break;
			}
		}
		if (window) break;
	}
	// Put window first in app's window list and app first in app list
	if (window) {
		if (window > &app->windows[0]) { // Don't shift if already first
			// Shift other windows down to position of 'window' and put 'window' first
			memmove(&app->windows[1], &app->windows[0], sizeof app->windows[0] * (window - app->windows)); // i.e. index of 'window'
			app->windows[0] = hwnd;
		}
		if (app > &Apps[0]) { // Don't shift if already first
			// Shift other apps down to position of 'app' and put 'app' first
			struct app temp = *app; // This is a 1.6kb copy
			memmove(&Apps[1], &Apps[0], sizeof Apps[0] * (app - Apps)); // i.e. index of 'app'
			Apps[0] = temp;
		}
	}
}

static BOOL CALLBACK _AddToApps(HWND hwnd, LPARAM lparam)
{
	// EnumWindowsProc used by UpdateApps to call AddToApps with every top-level window enumerated by EnumWindows
	(*((int *)lparam))++; // Increment window counter arg
	AddToApps(hwnd);
	return true; // Return true to continue EnumWindows
}

static void UpdateApps(void)
{
	// Rebuild the whole window list and measure how long it takes
	i64 start = StartMeasuring();
	int windowsCount = 0;
	AppsCount = 0;
	IconGeneration++; // Icon handles are about to be replaced
	// Add all running windows on the system to the Apps array, filtering unwanted
	// windows and grouping them by app
	// EnumWindows enumerates windows by Z-order, not activation order
	EnumWindows(_AddToApps, (LPARAM)&windowsCount); // _AddToApps calls AddToApps with every top-level window enumerated by EnumWindows
	// Now run all added windows through our own History record, sorting them
	// by the order we've observed them to be activated
	// First time this function is called we may not have observed any window
	// activations yet, but we know that the foreground window is the most
	// recently activated window
	AddToHistory(GetForegroundWindow()); // "Activate" foreground window to record it in window activation history
	for (int i = HistoryCount-1; i >= 0; i--) {
		ActivateWindow(History[i]);
	}
	Print(L"UpdateApps (%i windows) %llims elapsed\n", windowsCount, FinishMeasuring(start));
	PrintApps();
}

static void SelectFirstApp(void)
{
	// Contrary to 0da13fd's commit message, this function is not split into
	// *App and *Window variants like the SelectNext* functions below are
	/*dbg*/ handle *oldWindow = SelectedWindow;
	if (AppsCount > 0) {
		SelectedApp = &Apps[0];
		SelectedWindow = &Apps[0].windows[0];
	} else {
		SelectedApp = NULL;
		SelectedWindow = NULL;
		Log(L"nothing to select\n");
	}
	/*dbg*/
	if (oldWindow != SelectedWindow) {
		Log(L"select first ");
		LogWindow(*SelectedWindow);
	}
}

static void SelectNextApp(bool reverse, bool wrap)
{
	//assert(SelectedApp && SelectedWindow);
	/*dbg*/ handle *oldWindow = SelectedWindow;
	struct app *firstApp = &Apps[0];
	struct app  *lastApp = &Apps[AppsCount-1];
	if (reverse) {
		if (SelectedApp > firstApp) {
			SelectedApp--;
		} else if (wrap) {
			SelectedApp = lastApp;
		}
	} else {
		if (SelectedApp < lastApp) {
			SelectedApp++;
		} else if (wrap) {
			SelectedApp = firstApp;
		}
	}
	SelectedWindow = &SelectedApp->windows[0];
	/*dbg*/
	if (oldWindow != SelectedWindow) {
		Log(L"select app ");
		LogWindow(*SelectedWindow);
	}
}

static void SelectSameApp(bool reverse, bool wrap)
{
	struct app *firstApp = &Apps[0];
	struct app  *lastApp = &Apps[AppsCount-1];
	if (reverse) {
		for (struct app *app = SelectedApp-1; app >= firstApp; app--) {
			if (StringsAreEqual(&app->path, &SelectedApp->path)) {
				SelectedApp = app;
				SelectedWindow = &SelectedApp->windows[0];
				return;
			}
		}
		if (!wrap) return;
		for (struct app *app = lastApp; app > SelectedApp; app--) {
			if (StringsAreEqual(&app->path, &SelectedApp->path)) {
				SelectedApp = app;
				SelectedWindow = &SelectedApp->windows[0];
				return;
			}
		}
	} else {
		for (struct app *app = SelectedApp+1; app <= lastApp; app++) {
			if (StringsAreEqual(&app->path, &SelectedApp->path)) {
				SelectedApp = app;
				SelectedWindow = &SelectedApp->windows[0];
				return;
			}
		}
		if (!wrap) return;
		for (struct app *app = firstApp; app < SelectedApp; app++) {
			if (StringsAreEqual(&app->path, &SelectedApp->path)) {
				SelectedApp = app;
				SelectedWindow = &SelectedApp->windows[0];
				return;
			}
		}
	}
}

static void SelectNextWindow(bool reverse, bool wrap)
{
	if (!Config.groupByApp) {
		SelectSameApp(reverse, wrap);
		return;
	}

	//assert(SelectedApp && SelectedWindow);
	/*dbg*/ handle *oldWindow = SelectedWindow;
	handle *firstWindow = &SelectedApp->windows[0];
	handle  *lastWindow = &SelectedApp->windows[SelectedApp->windowsCount-1];
	if (reverse) {
		if (SelectedWindow > firstWindow) {
			SelectedWindow--;
		} else if (wrap) {
			SelectedWindow = lastWindow;
		}
	} else {
		if (SelectedWindow < lastWindow) {
			SelectedWindow++;
		} else if (wrap) {
			SelectedWindow = firstWindow;
		}
	}
	/*dbg*/
	if (oldWindow != SelectedWindow) {
		Log(L"select window ");
		LogWindow(*SelectedWindow);
	}
}

static void ResizeSwitcher(void)
{
	// Get DPI of monitor where the mouse pointer is
	f32 scale = GetDpiForMouseMonitor() / 96.0;

	u32 iconSize           = scale * Config.iconSize;
	u32 iconHorzMargin     = scale * Config.iconHorzMargin;
	u32 switcherHorzMargin = scale * Config.switcherHorzMargin;
	u32 switcherVertMargin = scale * Config.switcherVertMargin;

	// Use the monitor where the mouse pointer is currently placed (#5)
	POINT mousePos = {0};
	MONITORINFO mi = {.cbSize = sizeof mi};
	GetCursorPos(&mousePos);
	GetMonitorInfoW(MonitorFromPoint(mousePos, MONITOR_DEFAULTTONEAREST), &mi);

	// Shrink the icons when the row would not fit on the monitor, as the Mac does
	if (AppsCount > 0) {
		i32 available = (i32)((mi.rcMonitor.right - mi.rcMonitor.left) * 0.92) - 2 * (i32)switcherHorzMargin;
		i32 perApp = available / (i32)AppsCount - 2 * (i32)iconHorzMargin;
		if (perApp < 16) perApp = 16;
		if ((u32)perApp < iconSize) iconSize = perApp;
	}

	u32   iconsWidth = AppsCount * iconSize;
	u32 paddingWidth = AppsCount * iconHorzMargin * 2;
	u32  marginWidth =         2 * switcherHorzMargin;
	u32     iconRows = 1;
	u32  iconsHeight =  iconRows * iconSize;
	u32 marginHeight =         2 * switcherVertMargin;

	u32 w = iconsWidth + paddingWidth + marginWidth;
	u32 h = iconsHeight + marginHeight;
	i32 x = mi.rcMonitor.left + (mi.rcMonitor.right - mi.rcMonitor.left - w) / 2;
	i32 y = mi.rcMonitor.top + (mi.rcMonitor.bottom - mi.rcMonitor.top - h) / 2;

	MoveWindow(Switcher, x, y, w, h, false); // Yes, "MoveWindow" means "ResizeWindow"

	// Prevent accidental mouse selection
	MouseX = 0;
	MouseY = 0;

	// Resize off-screen double-buffering bitmap and save calculated dimensions
	RECT resized = {x, y, x+w, y+h};
	if (!EqualRect(&DrawingDims.drawRect, &resized)) {
		DrawingDims.drawRect           = resized;
		DrawingDims.drawScale          = scale;
		DrawingDims.iconSize           = iconSize;
		DrawingDims.iconHorzMargin     = iconHorzMargin;
		DrawingDims.switcherHorzMargin = switcherHorzMargin;
		DrawingDims.switcherVertMargin = switcherVertMargin;
		DrawingDims.selOutline         = scale *  3.5;
		DrawingDims.selRadius          = scale * 10;
		DrawingDims.selHorzOff         = scale *  9; // Selection rectangle offset (actual pixel offsets depends on SEL_RADIUS)
		DrawingDims.selVertOff         = scale * 10; // Selection rectangle offset (actual pixel offsets depends on SEL_RADIUS)

		handle context = GetDC(Switcher);
		DeleteDC(DrawingContext);
		DrawingContext = CreateCompatibleDC(context);
		DeleteObject(DrawingBitmap);
		// A 32-bit bitmap we can write transparency into
		DrawingW = DrawingDims.drawRect.right - DrawingDims.drawRect.left;
		DrawingH = DrawingDims.drawRect.bottom - DrawingDims.drawRect.top;
		BITMAPINFO bi = {0};
		bi.bmiHeader.biSize = sizeof bi.bmiHeader;
		bi.bmiHeader.biWidth = DrawingW;
		bi.bmiHeader.biHeight = -DrawingH; // Top-down
		bi.bmiHeader.biPlanes = 1;
		bi.bmiHeader.biBitCount = 32;
		bi.bmiHeader.biCompression = BI_RGB;
		DrawingPixels = NULL;
		DrawingBitmap = CreateDIBSection(context, &bi, DIB_RGB_COLORS, (void **)&DrawingPixels, NULL, 0);
		handle oldBitmap = (handle)SelectObject(DrawingContext, DrawingBitmap);
		DeleteObject(oldBitmap);
		ReleaseDC(Switcher, context);
	}
}

//==============================================================================
// Mac-style drawing
//
// The switcher is drawn by hand into a 32-bit bitmap with real transparency
// (premultiplied alpha), so Windows can show a blurred, tinted view of the
// desktop behind it (see InitSwitcherWindow). Fully transparent pixels show
// only that frosted backdrop.
//==============================================================================

// Put one premultiplied pixel over another
static u32 BlendOver(u32 dst, u32 src)
{
	u32 sa = src >> 24;
	if (sa == 255) return src;
	if (sa == 0) return dst;
	u32 inv = 255 - sa;
	u32 rb = (dst & 0x00FF00FF) * inv + 0x00800080;
	rb = ((rb + ((rb >> 8) & 0x00FF00FF)) >> 8) & 0x00FF00FF;
	u32 ag = ((dst >> 8) & 0x00FF00FF) * inv + 0x00800080;
	ag = ((ag + ((ag >> 8) & 0x00FF00FF)) >> 8) & 0x00FF00FF;
	return src + (rb | (ag << 8));
}

// Premultiplied pixel from a colour (0xRRGGBB) and an opacity 0..1
static u32 MakePixel(u32 rgb, f32 alpha)
{
	if (alpha <= 0) return 0;
	if (alpha > 1) alpha = 1;
	u32 a = (u32)(alpha * 255.0f + 0.5f);
	u32 r = (((rgb >> 16) & 0xFF) * a + 127) / 255;
	u32 g = (((rgb >>  8) & 0xFF) * a + 127) / 255;
	u32 b = (((rgb      ) & 0xFF) * a + 127) / 255;
	return (a << 24) | (r << 16) | (g << 8) | b;
}

// Filled rounded rectangle with smooth edges
static void FillRoundRectSmooth(f32 x0, f32 y0, f32 x1, f32 y1, f32 radius, u32 rgb, f32 alpha)
{
	if (!DrawingPixels) return;
	f32 cx = (x0 + x1) * 0.5f, cy = (y0 + y1) * 0.5f;
	f32 hx = (x1 - x0) * 0.5f, hy = (y1 - y0) * 0.5f;
	if (radius > hx) radius = hx;
	if (radius > hy) radius = hy;
	i32 px0 = (i32)floorf(x0) - 1, px1 = (i32)ceilf(x1) + 1;
	i32 py0 = (i32)floorf(y0) - 1, py1 = (i32)ceilf(y1) + 1;
	if (px0 < 0) px0 = 0;
	if (py0 < 0) py0 = 0;
	if (px1 > DrawingW) px1 = DrawingW;
	if (py1 > DrawingH) py1 = DrawingH;
	for (i32 y = py0; y < py1; y++) {
		for (i32 x = px0; x < px1; x++) {
			// Distance from the pixel centre to the edge of the shape (negative inside)
			f32 qx = fabsf((x + 0.5f) - cx) - (hx - radius);
			f32 qy = fabsf((y + 0.5f) - cy) - (hy - radius);
			f32 ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0;
			f32 inside = qx > qy ? qx : qy;
			if (inside > 0) inside = 0;
			f32 distance = sqrtf(ox * ox + oy * oy) + inside - radius;
			f32 coverage = 0.5f - distance;
			if (coverage <= 0) continue;
			if (coverage > 1) coverage = 1;
			u32 *p = &DrawingPixels[y * DrawingW + x];
			*p = BlendOver(*p, MakePixel(rgb, alpha * coverage));
		}
	}
}

// One cached icon, already scaled to the size it is drawn at
struct iconimage {
	HICON icon;
	i32 size;
	u32 *pixels; // size * size premultiplied pixels
};
static struct iconimage IconImages[128];
static i32 IconImagesCount;
static u32 IconImagesGeneration;

// Read an icon at its native size as premultiplied pixels. The icon is drawn once on black and
// once on white: the difference between the two gives the true opacity of every pixel, whatever
// kind of icon it is. Returns the native size, or 0 on failure. 'out' is owned by this function.
static i32 ReadIconPixels(HICON icon, u32 **out)
{
	static HDC scratchDC;
	static HBITMAP scratchBitmap;
	static u32 *scratchPixels;
	static u32 *onBlack;
	static i32 scratchSize;

	i32 native = 256;
	ICONINFO iconInfo = {0};
	if (GetIconInfo(icon, &iconInfo)) {
		BITMAP bm = {0};
		if (iconInfo.hbmColor && GetObjectW(iconInfo.hbmColor, sizeof bm, &bm) && bm.bmWidth > 0) {
			native = bm.bmWidth;
		}
		if (iconInfo.hbmColor) DeleteObject(iconInfo.hbmColor);
		if (iconInfo.hbmMask) DeleteObject(iconInfo.hbmMask);
	}
	if (native > 1024) native = 1024;

	if (!scratchDC || scratchSize != native) {
		if (scratchDC) DeleteDC(scratchDC);
		if (scratchBitmap) DeleteObject(scratchBitmap);
		free(onBlack);
		onBlack = NULL;
		BITMAPINFO bi = {0};
		bi.bmiHeader.biSize = sizeof bi.bmiHeader;
		bi.bmiHeader.biWidth = native;
		bi.bmiHeader.biHeight = -native; // Top-down
		bi.bmiHeader.biPlanes = 1;
		bi.bmiHeader.biBitCount = 32;
		bi.bmiHeader.biCompression = BI_RGB;
		scratchDC = CreateCompatibleDC(NULL);
		scratchBitmap = CreateDIBSection(NULL, &bi, DIB_RGB_COLORS, (void **)&scratchPixels, NULL, 0);
		onBlack = malloc((size_t)native * native * sizeof *onBlack);
		if (!scratchDC || !scratchBitmap || !onBlack) {
			if (scratchDC) DeleteDC(scratchDC);
			if (scratchBitmap) DeleteObject(scratchBitmap);
			free(onBlack);
			scratchDC = NULL;
			scratchBitmap = NULL;
			onBlack = NULL;
			scratchSize = 0;
			return 0;
		}
		SelectObject(scratchDC, scratchBitmap);
		scratchSize = native;
	}

	size_t count = (size_t)native * native;
	memset(scratchPixels, 0x00, count * sizeof *scratchPixels);
	DrawIconEx(scratchDC, 0, 0, icon, native, native, 0, NULL, DI_NORMAL);
	GdiFlush();
	memcpy(onBlack, scratchPixels, count * sizeof *scratchPixels);
	memset(scratchPixels, 0xFF, count * sizeof *scratchPixels);
	DrawIconEx(scratchDC, 0, 0, icon, native, native, 0, NULL, DI_NORMAL);
	GdiFlush();

	for (size_t i = 0; i < count; i++) {
		u32 k = onBlack[i], w = scratchPixels[i];
		// Opacity, taken from the channel that shows it most clearly
		i32 ar = 255 - (i32)(((w >> 16) & 0xFF) - ((k >> 16) & 0xFF));
		i32 ag = 255 - (i32)(((w >>  8) & 0xFF) - ((k >>  8) & 0xFF));
		i32 ab = 255 - (i32)(((w      ) & 0xFF) - ((k      ) & 0xFF));
		i32 a = ar > ag ? ar : ag;
		if (ab > a) a = ab;
		if (a < 0) a = 0;
		if (a > 255) a = 255;
		// Colour over black is already premultiplied
		onBlack[i] = ((u32)a << 24) | (k & 0x00FFFFFF);
	}
	*out = onBlack;
	return native;
}

// Scale a square of premultiplied pixels. Shrinking averages every source pixel that falls
// under a destination pixel; enlarging blends the four nearest source pixels.
static void ScalePixels(u32 *src, i32 srcStride, i32 srcSize, u32 *dst, i32 dstSize)
{
	if (srcSize >= dstSize) {
		f32 step = (f32)srcSize / dstSize;
		for (i32 dy = 0; dy < dstSize; dy++) {
			f32 sy0 = dy * step, sy1 = sy0 + step;
			for (i32 dx = 0; dx < dstSize; dx++) {
				f32 sx0 = dx * step, sx1 = sx0 + step;
				f32 sum[4] = {0}, total = 0;
				for (i32 sy = (i32)sy0; sy < srcSize && sy < sy1; sy++) {
					f32 wy = (sy + 1 < sy1 ? sy + 1 : sy1) - (sy > sy0 ? sy : sy0);
					if (wy <= 0) continue;
					for (i32 sx = (i32)sx0; sx < srcSize && sx < sx1; sx++) {
						f32 wx = (sx + 1 < sx1 ? sx + 1 : sx1) - (sx > sx0 ? sx : sx0);
						if (wx <= 0) continue;
						f32 weight = wx * wy;
						u32 p = src[sy * srcStride + sx];
						sum[0] += weight * ((p      ) & 0xFF);
						sum[1] += weight * ((p >>  8) & 0xFF);
						sum[2] += weight * ((p >> 16) & 0xFF);
						sum[3] += weight * ((p >> 24)       );
						total += weight;
					}
				}
				if (total <= 0) total = 1;
				u32 b = (u32)(sum[0] / total + 0.5f), g = (u32)(sum[1] / total + 0.5f);
				u32 r = (u32)(sum[2] / total + 0.5f), a = (u32)(sum[3] / total + 0.5f);
				dst[dy * dstSize + dx] = (a << 24) | (r << 16) | (g << 8) | b;
			}
		}
	} else {
		f32 step = (f32)srcSize / dstSize;
		for (i32 dy = 0; dy < dstSize; dy++) {
			f32 fy = (dy + 0.5f) * step - 0.5f;
			if (fy < 0) fy = 0;
			i32 y0 = (i32)fy, y1 = y0 + 1 < srcSize ? y0 + 1 : y0;
			f32 ty = fy - y0;
			for (i32 dx = 0; dx < dstSize; dx++) {
				f32 fx = (dx + 0.5f) * step - 0.5f;
				if (fx < 0) fx = 0;
				i32 x0 = (i32)fx, x1 = x0 + 1 < srcSize ? x0 + 1 : x0;
				f32 tx = fx - x0;
				u32 p00 = src[y0 * srcStride + x0], p01 = src[y0 * srcStride + x1];
				u32 p10 = src[y1 * srcStride + x0], p11 = src[y1 * srcStride + x1];
				u32 result = 0;
				for (i32 shift = 0; shift < 32; shift += 8) {
					f32 top = ((p00 >> shift) & 0xFF) * (1 - tx) + ((p01 >> shift) & 0xFF) * tx;
					f32 bottom = ((p10 >> shift) & 0xFF) * (1 - tx) + ((p11 >> shift) & 0xFF) * tx;
					result |= (u32)(top * (1 - ty) + bottom * ty + 0.5f) << shift;
				}
				dst[dy * dstSize + dx] = result;
			}
		}
	}
}

// Scaled pixels for an icon, from the cache or made now. Returns NULL on failure
static u32 *GetIconImage(HICON icon, i32 size)
{
	if (!icon || size <= 0) return NULL;

	// The app list was rebuilt (UpdateApps), so every icon handle is new: start over
	if (IconImagesGeneration != IconGeneration || IconImagesCount >= countof(IconImages)) {
		for (i32 i = 0; i < IconImagesCount; i++) free(IconImages[i].pixels);
		IconImagesCount = 0;
		IconImagesGeneration = IconGeneration;
	}
	for (i32 i = 0; i < IconImagesCount; i++) {
		if (IconImages[i].icon == icon && IconImages[i].size == size) {
			return IconImages[i].pixels;
		}
	}

	u32 *native = NULL;
	i32 nativeSize = ReadIconPixels(icon, &native);
	if (!nativeSize) return NULL;

	// An app that ships only a small icon gets it in the top-left corner of the big frame.
	// Measure the drawn area and scale only that corner
	i32 extent = 0;
	for (i32 row = 0; row < nativeSize; row++) {
		for (i32 col = nativeSize - 1; col >= 0; col--) {
			if (native[row * nativeSize + col] >> 24) {
				if (col + 1 > extent) extent = col + 1;
				if (row + 1 > extent) extent = row + 1;
				break;
			}
		}
	}
	i32 source = (extent > 0 && extent <= nativeSize / 2) ? extent : nativeSize;

	u32 *pixels = malloc((size_t)size * size * sizeof *pixels);
	if (!pixels) return NULL;
	ScalePixels(native, nativeSize, source, pixels, size);

	IconImages[IconImagesCount].icon = icon;
	IconImages[IconImagesCount].size = size;
	IconImages[IconImagesCount].pixels = pixels;
	IconImagesCount++;
	return pixels;
}

static void DrawIconImage(HICON icon, i32 x, i32 y, i32 size)
{
	u32 *pixels = GetIconImage(icon, size);
	if (!pixels || !DrawingPixels) return;
	for (i32 row = 0; row < size; row++) {
		i32 dy = y + row;
		if (dy < 0 || dy >= DrawingH) continue;
		for (i32 col = 0; col < size; col++) {
			i32 dx = x + col;
			if (dx < 0 || dx >= DrawingW) continue;
			u32 *p = &DrawingPixels[dy * DrawingW + dx];
			*p = BlendOver(*p, pixels[row * size + col]);
		}
	}
}

// App name in white, centred on 'centerX' and kept inside the panel
static void DrawLabel(u16 *text, i32 centerX, i32 top, i32 height, i32 sidePad)
{
	static HFONT font;
	static i32 fontPixels;
	static HDC labelDC;
	static HBITMAP labelBitmap;
	static u32 *labelPixels;
	static i32 labelW, labelH;

	if (!DrawingPixels || height <= 0) return;

	i32 wantedPixels = (i32)(DrawingDims.drawScale * Config.fontSize * 0.9f + 0.5f);
	if (!font || fontPixels != wantedPixels) {
		if (font) DeleteObject(font);
		// Greyscale smoothing, not ClearType: coloured fringes are wrong on a see-through panel
		font = CreateFontW(-wantedPixels, 0, 0, 0, FW_MEDIUM, false, false, false, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
			CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
		fontPixels = wantedPixels;
	}
	if (!labelDC || labelW != DrawingW || labelH != height) {
		if (labelDC) DeleteDC(labelDC);
		if (labelBitmap) DeleteObject(labelBitmap);
		BITMAPINFO bi = {0};
		bi.bmiHeader.biSize = sizeof bi.bmiHeader;
		bi.bmiHeader.biWidth = DrawingW;
		bi.bmiHeader.biHeight = -height; // Top-down
		bi.bmiHeader.biPlanes = 1;
		bi.bmiHeader.biBitCount = 32;
		bi.bmiHeader.biCompression = BI_RGB;
		labelDC = CreateCompatibleDC(NULL);
		labelBitmap = CreateDIBSection(NULL, &bi, DIB_RGB_COLORS, (void **)&labelPixels, NULL, 0);
		if (!labelDC || !labelBitmap) {
			if (labelDC) DeleteDC(labelDC);
			labelDC = NULL;
			labelBitmap = NULL;
			return;
		}
		SelectObject(labelDC, labelBitmap);
		labelW = DrawingW;
		labelH = height;
	}

	// White text on black: the brightness of each pixel is then how much of it the text covers
	memset(labelPixels, 0, (size_t)labelW * labelH * sizeof *labelPixels);
	HFONT oldFont = (HFONT)SelectObject(labelDC, font);
	SetTextColor(labelDC, RGB(255, 255, 255));
	SetBkMode(labelDC, TRANSPARENT);

	RECT measured = {0};
	DrawTextW(labelDC, text, -1, &measured, DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX);
	i32 textW = (measured.right - measured.left) + 4;
	i32 maxW = labelW - 2 * sidePad;
	if (textW > maxW) textW = maxW;
	i32 left = centerX - textW / 2;
	if (left + textW > labelW - sidePad) left = labelW - sidePad - textW;
	if (left < sidePad) left = sidePad;

	RECT textRect = {left, 0, left + textW, labelH};
	DrawTextW(labelDC, text, -1, &textRect, DT_SINGLELINE | DT_CENTER | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
	GdiFlush();
	SelectObject(labelDC, oldFont);

	for (i32 row = 0; row < labelH; row++) {
		i32 dy = top + row;
		if (dy < 0 || dy >= DrawingH) continue;
		for (i32 col = left; col < left + textW && col < labelW; col++) {
			u32 coverage = (labelPixels[row * labelW + col] >> 8) & 0xFF;
			if (!coverage) continue;
			u32 *p = &DrawingPixels[dy * DrawingW + col];
			*p = BlendOver(*p, MakePixel(0xFFFFFF, coverage / 255.0f * 0.96f));
		}
	}
}

// --- Frosted backdrop -------------------------------------------------------
// Windows' own blur-behind turns into a flat colour when "Transparency effects" is off in
// Settings, so the frosted look is made here instead: just before the switcher appears, the
// strip of screen behind it is copied, then blurred, made a little more colourful and put under
// a dark tint. The switcher is only up for a moment, so a still copy is enough.

static u32 *BackdropPixels;                 // Copy of the screen strip behind the switcher
static i32  BackdropX, BackdropY;           // Where that strip is on screen
static i32  BackdropW, BackdropH;
static u32  BackdropSerial;                 // Goes up with every new copy
static u32 *PanelPixels;                    // Finished panel background, same size as the switcher
static i32  PanelW, PanelH;
static RECT PanelRect;                      // Screen rect and copy the panel background was made for
static u32  PanelSerial;

static void CaptureBackdrop(void)
{
	static HDC captureDC;
	static HBITMAP captureBitmap;

	RECT panel = DrawingDims.drawRect;
	if (panel.right <= panel.left || panel.bottom <= panel.top) return;

	MONITORINFO mi = {.cbSize = sizeof mi};
	GetMonitorInfoW(MonitorFromRect(&panel, MONITOR_DEFAULTTONEAREST), &mi);
	i32 margin = (i32)(DrawingDims.drawScale * 96);
	i32 x = mi.rcMonitor.left, w = mi.rcMonitor.right - mi.rcMonitor.left;
	i32 y = panel.top - margin, h = (panel.bottom - panel.top) + 2 * margin;
	if (y < mi.rcMonitor.top) y = mi.rcMonitor.top;
	if (y + h > mi.rcMonitor.bottom) h = mi.rcMonitor.bottom - y;
	if (w <= 0 || h <= 0) return;

	if (!captureDC || w != BackdropW || h != BackdropH) {
		if (captureDC) DeleteDC(captureDC);
		if (captureBitmap) DeleteObject(captureBitmap);
		BITMAPINFO bi = {0};
		bi.bmiHeader.biSize = sizeof bi.bmiHeader;
		bi.bmiHeader.biWidth = w;
		bi.bmiHeader.biHeight = -h; // Top-down
		bi.bmiHeader.biPlanes = 1;
		bi.bmiHeader.biBitCount = 32;
		bi.bmiHeader.biCompression = BI_RGB;
		BackdropPixels = NULL;
		captureDC = CreateCompatibleDC(NULL);
		captureBitmap = CreateDIBSection(NULL, &bi, DIB_RGB_COLORS, (void **)&BackdropPixels, NULL, 0);
		if (!captureDC || !captureBitmap) {
			if (captureDC) DeleteDC(captureDC);
			captureDC = NULL;
			captureBitmap = NULL;
			BackdropPixels = NULL;
			BackdropW = BackdropH = 0;
			return;
		}
		SelectObject(captureDC, captureBitmap);
		BackdropW = w;
		BackdropH = h;
	}

	HDC screen = GetDC(NULL);
	BitBlt(captureDC, 0, 0, w, h, screen, x, y, SRCCOPY);
	ReleaseDC(NULL, screen);
	GdiFlush();
	BackdropX = x;
	BackdropY = y;
	BackdropSerial++;
}

// One pass of a box blur along rows (or columns, when 'step' is the row length)
static void BoxBlurLines(u32 *src, u32 *dst, i32 lines, i32 length, i32 lineStep, i32 step, i32 radius)
{
	i32 window = 2 * radius + 1;
	for (i32 line = 0; line < lines; line++) {
		u32 *in = src + (iz)line * lineStep;
		u32 *out = dst + (iz)line * lineStep;
		u32 sumR = 0, sumG = 0, sumB = 0;
		for (i32 k = -radius; k <= radius; k++) {
			i32 at = k < 0 ? 0 : (k >= length ? length - 1 : k);
			u32 p = in[(iz)at * step];
			sumR += (p >> 16) & 0xFF;
			sumG += (p >> 8) & 0xFF;
			sumB += p & 0xFF;
		}
		for (i32 i = 0; i < length; i++) {
			out[(iz)i * step] = 0xFF000000 | ((sumR / window) << 16) | ((sumG / window) << 8) | (sumB / window);
			i32 leave = i - radius, enter = i + radius + 1;
			if (leave < 0) leave = 0;
			if (enter >= length) enter = length - 1;
			u32 a = in[(iz)leave * step], b = in[(iz)enter * step];
			sumR += ((b >> 16) & 0xFF) - ((a >> 16) & 0xFF);
			sumG += ((b >> 8) & 0xFF) - ((a >> 8) & 0xFF);
			sumB += (b & 0xFF) - (a & 0xFF);
		}
	}
}

// Make the panel background for the switcher's current place and size (cached until either changes)
static void BuildPanelBackground(void)
{
	static u32 *work[2];
	static i32 workW, workH;

	if (PanelPixels && PanelW == DrawingW && PanelH == DrawingH && PanelSerial == BackdropSerial && EqualRect(&PanelRect, &DrawingDims.drawRect)) {
		return;
	}
	if (PanelW != DrawingW || PanelH != DrawingH || !PanelPixels) {
		free(PanelPixels);
		PanelPixels = malloc((size_t)DrawingW * DrawingH * sizeof *PanelPixels);
		PanelW = DrawingW;
		PanelH = DrawingH;
		if (!PanelPixels) return;
	}
	PanelRect = DrawingDims.drawRect;
	PanelSerial = BackdropSerial;

	const f32 tintR = 30, tintG = 30, tintB = 33; // Dark panel colour
	const f32 tint = 0.36f;                        // How much of it covers dark screen content
	const f32 saturation = 1.35f;

	if (!BackdropPixels) {
		// Nothing was copied from the screen: plain dark panel
		u32 solid = 0xFF000000 | ((u32)tintR << 16) | ((u32)tintG << 8) | (u32)tintB;
		for (iz i = 0; i < (iz)PanelW * PanelH; i++) PanelPixels[i] = solid;
		return;
	}

	// Blur a region a little larger than the panel, so its edges take in what is just outside
	i32 radius = (i32)(DrawingDims.drawScale * 12);
	if (radius < 1) radius = 1;
	i32 margin = radius * 3;
	i32 w = PanelW + 2 * margin, h = PanelH + 2 * margin;
	if (w != workW || h != workH || !work[0] || !work[1]) {
		free(work[0]);
		free(work[1]);
		work[0] = malloc((size_t)w * h * sizeof(u32));
		work[1] = malloc((size_t)w * h * sizeof(u32));
		workW = w;
		workH = h;
		if (!work[0] || !work[1]) {
			free(work[0]);
			free(work[1]);
			work[0] = work[1] = NULL;
			workW = workH = 0;
			return;
		}
	}
	i32 originX = PanelRect.left - margin - BackdropX;
	i32 originY = PanelRect.top - margin - BackdropY;
	for (i32 y = 0; y < h; y++) {
		i32 sy = originY + y;
		if (sy < 0) sy = 0;
		if (sy >= BackdropH) sy = BackdropH - 1;
		for (i32 x = 0; x < w; x++) {
			i32 sx = originX + x;
			if (sx < 0) sx = 0;
			if (sx >= BackdropW) sx = BackdropW - 1;
			work[0][(iz)y * w + x] = BackdropPixels[(iz)sy * BackdropW + sx];
		}
	}
	// Three box blurs in each direction come close to a smooth (Gaussian) blur
	for (i32 pass = 0; pass < 3; pass++) {
		BoxBlurLines(work[0], work[1], h, w, w, 1, radius); // Along rows
		BoxBlurLines(work[1], work[0], w, h, 1, w, radius); // Along columns
	}
	for (i32 y = 0; y < PanelH; y++) {
		for (i32 x = 0; x < PanelW; x++) {
			u32 p = work[0][(iz)(y + margin) * w + (x + margin)];
			f32 r = (f32)((p >> 16) & 0xFF), g = (f32)((p >> 8) & 0xFF), b = (f32)(p & 0xFF);
			f32 grey = 0.299f * r + 0.587f * g + 0.114f * b;
			r = grey + (r - grey) * saturation;
			g = grey + (g - grey) * saturation;
			b = grey + (b - grey) * saturation;
			// Bright screen content gets more of the dark colour, so the panel stays dark enough
			// for the white app name to read, even over a white page
			f32 cover = tint + 0.44f * (grey / 255.0f);
			r = r * (1 - cover) + tintR * cover;
			g = g * (1 - cover) + tintG * cover;
			b = b * (1 - cover) + tintB * cover;
			if (r < 0) r = 0; if (r > 255) r = 255;
			if (g < 0) g = 0; if (g > 255) g = 255;
			if (b < 0) b = 0; if (b > 255) b = 255;
			PanelPixels[(iz)y * PanelW + x] = 0xFF000000 | ((u32)r << 16) | ((u32)g << 8) | (u32)b;
		}
	}
}

// Lay down the panel: the frosted background cut to a rounded shape with smooth corners, and a
// faint light line just inside the edge
static void DrawPanel(void)
{
	BuildPanelBackground();
	f32 radius = DrawingDims.drawScale * 26;
	f32 hx = DrawingW * 0.5f, hy = DrawingH * 0.5f;
	if (radius > hy) radius = hy;
	for (i32 y = 0; y < DrawingH; y++) {
		for (i32 x = 0; x < DrawingW; x++) {
			f32 qx = fabsf((x + 0.5f) - hx) - (hx - radius);
			f32 qy = fabsf((y + 0.5f) - hy) - (hy - radius);
			f32 ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0;
			f32 inside = qx > qy ? qx : qy;
			if (inside > 0) inside = 0;
			f32 distance = (ox > 0 && oy > 0 ? sqrtf(ox * ox + oy * oy) : ox + oy) + inside - radius;
			f32 coverage = 0.5f - distance;
			u32 *out = &DrawingPixels[(iz)y * DrawingW + x];
			if (coverage <= 0) {
				*out = 0;
				continue;
			}
			if (coverage > 1) coverage = 1;
			u32 p = PanelPixels ? PanelPixels[(iz)y * DrawingW + x] : 0xFF1E1E21;
			// Edge line: strongest about one pixel inside the edge
			f32 line = 1.0f - fabsf(distance + 1.0f);
			if (line > 0) {
				p = BlendOver(p, MakePixel(0xFFFFFF, 0.22f * line));
			}
			if (coverage < 1) {
				u32 a = (u32)(coverage * 255.0f + 0.5f);
				u32 r = (((p >> 16) & 0xFF) * a + 127) / 255;
				u32 g = (((p >> 8) & 0xFF) * a + 127) / 255;
				u32 b = ((p & 0xFF) * a + 127) / 255;
				p = (a << 24) | (r << 16) | (g << 8) | b;
			}
			*out = p;
		}
	}
}

// Put the finished picture on screen. The switcher is a "layered" window, which lets every
// pixel carry its own transparency: that is what gives the smooth, large rounded corners
static void PresentSwitcher(void)
{
	if (!Switcher || !DrawingContext || !DrawingPixels) return;
	GdiFlush();
	SIZE size = {DrawingW, DrawingH};
	POINT zero = {0, 0};
	POINT place = {DrawingDims.drawRect.left, DrawingDims.drawRect.top};
	BLENDFUNCTION blend = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
	UpdateLayeredWindow(Switcher, NULL, &place, &size, DrawingContext, &zero, 0, &blend, ULW_ALPHA);
}

static void DrawApp(struct app *app, RECT appRect, RECT windowRect)
{
	i32 size = DrawingDims.iconSize;
	f32 scale = DrawingDims.drawScale;

	bool hasMouseover = MouseApp != NULL;
	bool hasMousedown = hasMouseover && MouseDown;
	bool isSelected = SelectedApp == app && app;
	bool isMouseover = MouseApp == app && app;
	bool isMousedown = hasMousedown && isMouseover;

	// Highlight behind the icon: a soft, light rounded square, as on the Mac
	f32 highlight = 0;
	if (isMousedown) {
		highlight = 0.30f;
	} else if (isSelected) {
		highlight = 0.20f;
	} else if (isMouseover) {
		highlight = 0.10f;
	}
	if (highlight > 0) {
		f32 grow = (f32)DrawingDims.selHorzOff;
		f32 radius = (size + 2 * grow) * 0.19f;
		FillRoundRectSmooth(appRect.left - grow, appRect.top - grow, appRect.right + grow, appRect.bottom + grow, radius, 0xFFFFFF, highlight);
	}

	DrawIconImage(app->icon, appRect.left, appRect.top, size);

	if ((isSelected && !hasMouseover) || isMouseover) {
		// App name below the icon, in the space under the highlight
		i32 labelTop = appRect.bottom + (i32)DrawingDims.selHorzOff + (i32)(scale * 2);
		i32 labelHeight = windowRect.bottom - labelTop - (i32)(scale * 4);
		DrawLabel(app->title.text, (appRect.left + appRect.right) / 2, labelTop, labelHeight, (i32)(scale * 12));
	}
}

static void RedrawSwitcher(void)
{
	u32 ICON_WIDTH = DrawingDims.iconSize;
	u32 ICON_PAD   = DrawingDims.iconHorzMargin;
	u32 HORZ_PAD   = DrawingDims.switcherHorzMargin;
	u32 VERT_PAD   = DrawingDims.switcherVertMargin;

	if (!DrawingPixels) {
		return;
	}

	// Window rect
	RECT windowRect = {0, 0, DrawingW, DrawingH};

	// Frosted, rounded panel first; everything else goes on top of it
	DrawPanel();

	RECT selectedRect = {0};
	RECT mousedownRect = {0};

	for (int i = 0; i < AppsCount; i++) {
		struct app *app = &Apps[i];

		// Special-case math for index 0
		i32  left0 = i == 0 ? ICON_PAD : 0;
		i32 right0 = i != 0 ? ICON_PAD : 0;

		i32  icons = (ICON_PAD + ICON_WIDTH + ICON_PAD) * i;
		i32  width = ICON_WIDTH;
		i32 height = ICON_WIDTH;

		RECT appRect = {0};

		appRect.left   = HORZ_PAD + left0 + icons + right0;
		appRect.top    = VERT_PAD;
		appRect.right  = appRect.left + width;
		appRect.bottom = appRect.top + height;

		if (SelectedApp == app) {
			selectedRect = appRect;
		}
		if (MouseApp == app && MouseDown) {
			mousedownRect = appRect;
		}
		if (SelectedApp == app || (MouseApp == app && MouseDown)) {
			continue; // Draw these later
		}

		DrawApp(app, appRect, windowRect);
	}

	if (SelectedApp) {
		DrawApp(SelectedApp, selectedRect, windowRect);
	}
	if (MouseApp && MouseDown && MouseApp != SelectedApp) {
		DrawApp(MouseApp, mousedownRect, windowRect);
	}

	PresentSwitcher();
}

static struct app *GetAppForPosition(i32 x, i32 y)
{
	// Iteration logic copy/pasted from RedrawSwitcher, so if something changes
	// there update this:

	u32 ICON_WIDTH = DrawingDims.iconSize;
	u32 ICON_PAD   = DrawingDims.iconHorzMargin;
	u32 HORZ_PAD   = DrawingDims.switcherHorzMargin;
	u32 VERT_PAD   = DrawingDims.switcherVertMargin;

	for (int i = 0; i < AppsCount; i++) {
		struct app *app = &Apps[i];

		// Special-case math for index 0
		i32  left0 = i == 0 ? ICON_PAD : 0;
		i32 right0 = i != 0 ? ICON_PAD : 0;

		i32  icons = (ICON_PAD + ICON_WIDTH + ICON_PAD) * i;
		i32  width = ICON_WIDTH;
		i32 height = ICON_WIDTH;

		RECT appRect = {0};

		appRect.left   = HORZ_PAD + left0 + icons + right0;
		appRect.top    = VERT_PAD;
		appRect.right  = appRect.left + width;
		appRect.bottom = appRect.top + height;

		// This is specific to GetAppForPosition
		// Ignore padding for mouse selection, for uSaBiLiTy
		appRect.left  -= ICON_PAD;
		appRect.right += ICON_PAD;
		appRect.top    = 0;
		appRect.bottom = appRect.top + (DrawingDims.drawRect.bottom - DrawingDims.drawRect.top); // aka. switcherHeight;

		if (PtInRect(&appRect, (POINT){x, y})) {
			return app;
		}
	}

	return NULL;
}

static void ShowSwitcher(void)
{
	///*dbg*/i64 start = StartMeasuring();
	if (!IsWindowVisible(Switcher)) {
		CaptureBackdrop(); // Copy the screen behind the switcher while it is still hidden
	}
	RedrawSwitcher();
	///*dbg*/Print(L"RedrawSwitcher %llims elapsed\n", FinishMeasuring(start));
	ReceiveLastInputEvent();
	ShowWindowX(Switcher);
	LockSetForegroundWindow(LSFW_LOCK);
}

static void SendModKeysUp(void)
{
	SendInput(2,
		(INPUT[]){
			(INPUT){.type = INPUT_KEYBOARD, .ki.wVk = Config.hotkeyForApps.mod, .ki.dwFlags = KEYEVENTF_KEYUP},
			(INPUT){.type = INPUT_KEYBOARD, .ki.wVk = Config.hotkeyForWindows.mod, .ki.dwFlags = KEYEVENTF_KEYUP},
		},
		sizeof(INPUT));
}

static void ShowSelectedWindow(void)
{
	///*dbg*/i64 start = StartMeasuring();
	RedrawSwitcher();
	///*dbg*/Print(L"RedrawSwitcher %llims elapsed\n", FinishMeasuring(start));
	ReceiveLastInputEvent();
	ShowWindowX(*SelectedWindow);
}

static void HideSwitcher(void)
{
	Log(L"cancel/close\n");
	HideWindow(Switcher);
	LockSetForegroundWindow(LSFW_UNLOCK);
	// Reset selection
	SelectedApp = NULL;
	SelectedWindow = NULL;
	MouseApp = NULL;
}

//static void CloseWindows(handle hwnd) // Alternative to TerminateWindowProcess
//{
//	if (AppsCount <= 0) {
//		return;
//	}
//	struct app *app = NULL;
//	handle *window = NULL;
//	for (int i = 0; i < AppsCount; i++) {
//		app = &Apps[i];
//		for (int j = 0; j < app->windowsCount; j++) {
//			if (app->windows[j] == hwnd) {
//				Log(L"quit app %s\n", app->name);
//				for (int k = 0; k < app->windowsCount; k++) {
//					CloseWindowX(app->windows[k]);
//				}
//				return;
//			}
//		}
//	}
//}

static bool SetKey(u32 key, bool down)
{
	#ifndef CHAR_BIT
	#define CHAR_BIT 8
	#endif

	bool wasdown = Keyboard[key/CHAR_BIT] & (1 << (key % CHAR_BIT)); // getbit
	if (down) {
		Keyboard[key/CHAR_BIT] |= (1 << (key % CHAR_BIT)); // setbit1
	} else {
		Keyboard[key/CHAR_BIT] &= ~(1 << (key % CHAR_BIT)); // setbit0
	}
	return wasdown && down; // Return true if this was a key repeat
}

static LRESULT CALLBACK KeyboardHookProcedure(int code, WPARAM wparam, LPARAM lparam)
{
	if (code < 0) { // "If code is less than zero, the hook procedure must pass the message to..." blah blah blah read the docs
		return CallNextHookEx(NULL, code, wparam, lparam);
	}

	KBDLLHOOKSTRUCT *kbd = (KBDLLHOOKSTRUCT *)lparam;
	u32 keyCode = kbd->vkCode;
	bool keyDown = !(bool)(kbd->flags & LLKHF_UP);

	// As a sledgehammer to avoid stuck mod keys, I send mod keyups.
	// This kbd hook is then sent that mod keyup which would close the
	// switcher. But we need to avoid that, so we skip events that are
	// injected mod keyups.
	bool injected = (kbd->flags & LLKHF_INJECTED);
	if (injected && !keyDown && (keyCode == Config.hotkeyForApps.mod || keyCode == Config.hotkeyForWindows.mod)) {
		Log(L"skip INJECTED INPUT %u %s\n", keyCode, keyDown ? L"down" : L"up");
		goto passMessage;
	}

	// (SelectedWindow == NULL) means Switcher is not active/visible
	if (!SelectedWindow) {

		bool keyRepeat = SetKey(keyCode, keyDown); // Manually track key repeat
		bool shiftHeld = IsKeyDown(VK_LSHIFT) || IsKeyDown(VK_RSHIFT) || IsKeyDown(VK_SHIFT);

		// ========================================
		// Activation
		// ========================================

		bool hotkeyForApps =
			keyCode == Config.hotkeyForApps.key && keyDown &&
			IsKeyDown(Config.hotkeyForApps.mod) &&
			Config.hotkeyForApps.enabled;

		// First Alt-Tab
		if (hotkeyForApps) {
			UpdateApps();
			if (AppsCount <= 0) {
				Log(L"no apps\n");
				goto passMessage;
			}
			SelectFirstApp(); // Initialize selection
			if (*SelectedWindow == GetCoreWindow(GetForegroundWindow())) { // Don't select next when on blank desktop
				SelectNextApp(shiftHeld, !keyRepeat || !Config.wrapbump);
			}
			if (Config.fastSwitchingForApps) {
				ShowSelectedWindow();
			}
			if (Config.showSwitcherForApps) {
				ResizeSwitcher(); // Since we have called UpdateApp() above
				ShowSwitcher();
			}
			goto consumeMessage;
		}

		bool hotkeyForWindows =
			keyCode == Config.hotkeyForWindows.key && keyDown &&
			IsKeyDown(Config.hotkeyForWindows.mod) &&
			Config.hotkeyForWindows.enabled;

		// First Alt-Tilde/Backquote
		if (hotkeyForWindows) {
			UpdateApps();
			if (AppsCount <= 0) {
				Log(L"no apps\n");
				goto passMessage;
			}
			SelectFirstApp(); // Initialize selection
			SelectNextWindow(shiftHeld, !keyRepeat || !Config.wrapbump);
			if (Config.fastSwitchingForWindows) {
				ShowSelectedWindow();
			}
			if (Config.showSwitcherForWindows) {
				ResizeSwitcher(); // Since we have called UpdateApp() above
				ShowSwitcher();
			}
			goto consumeMessage;
		}

	} else { // (SelectedWindow != NULL) means switcher is active/visible

		bool mod1Up = keyCode == Config.hotkeyForApps.mod && !keyDown;
		bool mod2Up = keyCode == Config.hotkeyForWindows.mod && !keyDown;

		if (mod1Up || mod2Up) {

			// ========================================
			// Deactivation
			// ========================================

			// After much experimentation it seems to work best to consume
			// these mod keyups and manually inject mod keyups. I dunno why.
			SendModKeysUp();
			ShowSelectedWindow();
			HideSwitcher();
			goto consumeMessage;

		} else {

			bool keyRepeat = SetKey(keyCode, keyDown); // Manually track key repeat
			bool shiftHeld = IsKeyDown(VK_LSHIFT) || IsKeyDown(VK_RSHIFT) || IsKeyDown(VK_SHIFT);

			// ========================================
			// Navigation
			// ========================================

			bool key1Down = keyCode == Config.hotkeyForApps.key && keyDown;
			bool key2Down = keyCode == Config.hotkeyForWindows.key && keyDown;
			bool prevDown = (keyCode == VK_UP || keyCode == VK_LEFT) && keyDown;
			bool nextDown = (keyCode == VK_DOWN || keyCode == VK_RIGHT) && keyDown;

			// Subsequent Alt-Tab - next app (hold Shift for previous)
			// Also arrow keys, left and right
			if (key1Down || (nextDown || prevDown)) {
				SelectNextApp(shiftHeld || prevDown, !keyRepeat || !Config.wrapbump);
				if (Config.fastSwitchingForApps) {
					ShowSelectedWindow();
				}
				if (Config.showSwitcherForApps) {
					ShowSwitcher();
				}
				goto consumeMessage;
			}

			// Subsequent Alt-Tilde/Backquote - next window (hold Shift for previous)
			// TODO Also arrow keys, up and down
			if (key2Down) {
				SelectNextWindow(shiftHeld, !keyRepeat || !Config.wrapbump);
				if (Config.fastSwitchingForWindows) {
					ShowSelectedWindow();
				}
				if (Config.showSwitcherForWindows) {
					ShowSwitcher();
				}
				goto consumeMessage;
			}

			// ========================================
			// Deactivation
			// ========================================

			bool escUp = keyCode == VK_ESCAPE && !keyDown;
			bool enterUp = keyCode == VK_RETURN && !keyDown;

			// Alt-Enter - switch to selected window
			if (enterUp) {
				ShowSelectedWindow();
				HideSwitcher();
				goto consumeMessage;
			}
			// Alt-Esc - cancel switching and restore initial window
			if (escUp) { // BUG There's a bug here if mod1Held and mod2Held aren't both the same key. In that case I'll still pass through the key event, even though I should own it since it's not Alt-Esc
				HideSwitcher();
				goto consumeMessage;
			}

			// ========================================
			// Extended window management
			// ========================================

			bool keyF4Down  = keyCode == VK_F4 && keyDown;
			bool keyQDown   = keyCode == 'Q' && keyDown;
			bool keyWDown   = keyCode == 'W' && keyDown;
			bool deleteDown = keyCode == VK_DELETE && keyDown;
			bool keyMDown   = keyCode == 'M' && keyDown;
			bool keyHDown   = keyCode == 'H' && keyDown;
			bool keyBUp     = keyCode == 'B' && !keyDown;
			bool keyGDown   = keyCode == 'G' && keyDown;

			// Alt-F4 - quit cmdtab
			if (keyF4Down) {
				CloseWindowX(Switcher);
				goto consumeMessage;
			}
			// Alt-Q - close all windows of selected application
			if (keyQDown) {
				//CloseWindows(*SelectedWindow);
				TerminateWindowProcess(*SelectedWindow);
				UpdateApps();
				ResizeSwitcher(); // Since we called UpdateApps above
				if (SelectedApp == &Apps[AppsCount-1] && AppsCount > 1) {
					SelectedApp--;
					SelectedWindow = &SelectedApp->windows[0];
				}
				RedrawSwitcher();
				goto consumeMessage;
			}
			// Alt-W or Alt-Delete - close selected window
			if (keyWDown || deleteDown) {
				CloseWindowX(*SelectedWindow);
				UpdateApps();
				// TODO fix selection
				ResizeSwitcher(); // Since we called UpdateApps above
				RedrawSwitcher();
				goto consumeMessage;
			}
			// Alt-M - minimize selected window
			if (keyMDown) {
				MinimizeWindow(*SelectedWindow);
				goto consumeMessage;
			}
			// Alt-H - hide selected window
			if (keyHDown) {
				MinimizeWindow(*SelectedWindow); // Can't *actually* hide windows, because we filter out hidden windows
				goto consumeMessage;
			}
			// Alt-B - display app name and window class to user, to add in blacklist
			if (keyBUp) {
				handle selectedWindow = *SelectedWindow; // HideSwitcher resets SelectedWindow
				HideSwitcher();
				ReportWindowHandle(Switcher, selectedWindow);
				goto consumeMessage;
			}
			if (keyGDown) {
				// TODO Refactor
				handle selectedWindow = *SelectedWindow;
				Config.groupByApp = !Config.groupByApp;
				SetRegKey(L"groupByApp", Config.groupByApp);
				UpdateApps();
				ResizeSwitcher(); // Since we have called UpdateApps() above
				// Find existing app and window
				struct app *app = NULL;
				handle *window = NULL;
				for (int i = 0; i < AppsCount; i++) {
					app = &Apps[i];
					for (int j = 0; j < app->windowsCount; j++) {
						if (app->windows[j] == selectedWindow) {
							window = &app->windows[j];
							break;
						}
					}
					if (window) break;
				}
				SelectedApp = app;
				SelectedWindow = window;
				//
				RedrawSwitcher();
				goto consumeMessage;
			}

			// ========================================
			// Debug
			// ========================================
            #ifdef _DEBUG
			bool keyF11Down = keyCode == VK_F11 && keyDown && !keyRepeat;
			bool keyF12Down = keyCode == VK_F12 && keyDown && !keyRepeat;

			if (keyF12Down) {
				Print(L"debug hotkey");
				__debugbreak();
			}
			if (keyF11Down) {
				PrintApps();
			}
			#endif

			// ========================================
			// Hook management
			// ========================================

			// Pass through modifiers so they don't get stuck
			if (keyCode == VK_CONTROL || keyCode == VK_LCONTROL || keyCode == VK_RCONTROL ||
				keyCode == VK_MENU    || keyCode == VK_LMENU    || keyCode == VK_RMENU    ||
				keyCode == VK_SHIFT   || keyCode == VK_LSHIFT   || keyCode == VK_RSHIFT   ||
				keyCode == VK_CAPITAL) {
				Log(L"modifier passthrough\n");
				goto passMessage;
			}
			// Other passthrough
			if (keyCode == VK_SNAPSHOT) {
				goto passMessage;
			}
			// Input sink - consume keystrokes when activated
			if (true) {
				Log(L"input sink %u %s\n", keyCode, keyDown ? L"down" : L"up");
				goto consumeMessage;
			}
		}
	}

	passMessage:
		//Log(L"passMessage\n");
		return CallNextHookEx(NULL, code, wparam, lparam);
	consumeMessage:
		// By returning a non-zero value from the hook procedure, the message
		// is consumed and does not get passed to the target window
		//Log(L"consumeMessage\n");
		return 1;
}

static i64 OnSwitcherCreate(void)
{
	// Make the codepath hot to prevent kbd hook from timing out on first use
	UpdateApps();
	ResizeSwitcher();
	RedrawSwitcher();
	return 1;
}

static i64 OnSwitcherDPIChanged(u16 newDPI, RECT newRect)
{
	Log(L"WM_DPICHANGED, current scale: %f, new scale: %f\n", DrawingDims.drawScale, newDPI / 96.0);
	return 1;
}

static i64 OnSwitcherPaint(void)
{
	// Double buffered drawing, just blit the DrawingContext
	// I draw off-screen in-memory to 'DrawingContext' whenever changes occur,
	// and whenever I get the WM_PAINT message I just blit the
	// off-screen buffer to screen ("screen" means the 'hdc' returned by
	// BeginPaint passed our 'hwnd')
	PAINTSTRUCT ps;
	if (BeginPaint(Switcher, &ps)) {
		if (ps.fErase) {
		}
		BitBlt(ps.hdc, 0, 0, DrawingDims.drawRect.right - DrawingDims.drawRect.left, DrawingDims.drawRect.bottom - DrawingDims.drawRect.top, DrawingContext, 0, 0, SRCCOPY);
		EndPaint(Switcher, &ps);
	}
	return 1;
}

static i64 OnSwitcherFocusChange(bool focused)
{
	// TODO Cancel on mouse clicking outside window
	if (focused) {
		Log(L"switcher got focus\n");
		return 0;
	} else {
		Log(L"switcher lost focus\n");
		return 1; // Nu-uh!
	}
}

static i64 OnSwitcherMouseMove(i32 x, i32 y)
{
	// The switcher window is sent a mouse move event if the mouse happens to be
	// over the window on window show. So this is to prevent accidental mouse
	// selection.
	// This depends on setting MouseX & Y to 0 at init (already happens because
	// static) and when the switcher dimensions change, which is currently
	// done in ResizeSwitcher. Previously this was done in OnSwitcherFocusChange
	// or CloseSwitcher, but this meant that resizing the switcher window (which
	// neither loses focus nor closes the switcher, yet changes its dimensions)
	// still caused the same accidental mouse selection
	bool skip = (!MouseX && !MouseY) || (MouseX == x && MouseY == y);
	MouseX = x;
	MouseY = y;
	//Log(L"x%i y%i\n", MouseX, MouseY);
	if (skip) {
		return 0;
	}

	struct app *newMouseApp = GetAppForPosition(MouseX, MouseY);

	if (MouseApp != newMouseApp) {
		MouseApp = newMouseApp;
		/*dbg*/Log(L"mouseover app ");
		/*dbg*/LogWindow(MouseApp ? MouseApp->windows[0] : NULL);
		RedrawSwitcher();
	}
	if (MouseApp) {
		SetCursor(LoadCursorW(NULL, IDC_HAND));
	} else {
		SetCursor(LoadCursorW(NULL, IDC_ARROW));
	}

	return 1;
}

static i64 OnSwitcherMouseDown(void)
{
	MouseDown = true;
	RedrawSwitcher();
	if (MouseApp) {
		SetCursor(LoadCursorW(NULL, IDC_HAND));
	} else {
		SetCursor(LoadCursorW(NULL, IDC_ARROW));
	}
	return 1;
}

static i64 OnSwitcherMouseUp(void)
{
	MouseDown = false;
	if (MouseApp) {
		SelectedApp = MouseApp;
		SelectedWindow = &SelectedApp->windows[0];
		/*dbg*/Log(L"select app ");
		/*dbg*/LogWindow(*SelectedWindow);
		ShowSelectedWindow();
		HideSwitcher();
	}
	SetCursor(LoadCursorW(NULL, IDC_ARROW));
	return 1;
}

static i64 OnSwitcherClose(void)
{
	HideSwitcher();
	if (Ask(Switcher, L"Quit cmdtab?")) {
		DestroyWindow(Switcher);
	}
	return 1;
}

static i64 OnShellWindowActivated(handle hwnd)
{
	AddToHistory(hwnd);
	return 1;
}

static LRESULT CALLBACK SwitcherWindowProcedure(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam)
{
	switch (message) {
		case WM_CREATE:
			return OnSwitcherCreate();
	    case WM_DPICHANGED:
	    	return OnSwitcherDPIChanged(LOWORD(wparam), *(RECT*)lparam);
		case WM_PAINT:
			return OnSwitcherPaint();
		case WM_ACTIVATEAPP:
			return OnSwitcherFocusChange(wparam != WA_INACTIVE);
		case WM_MOUSEMOVE:
			TrackMouseEvent(&(TRACKMOUSEEVENT){.cbSize = sizeof(TRACKMOUSEEVENT), .dwFlags = TME_LEAVE, .hwndTrack = hwnd});
			return OnSwitcherMouseMove(LOWORD(lparam), HIWORD(lparam));
		case WM_MOUSELEAVE:
			return OnSwitcherMouseMove(0, 0);
		case WM_LBUTTONDOWN:
			SetCapture(hwnd);
			return OnSwitcherMouseDown();
		case WM_LBUTTONUP:
			// The order should reversed, but can't be bothered to store ret value and break every case
			ReleaseCapture();
			return OnSwitcherMouseUp();
		case WM_CAPTURECHANGED:
			if ((HWND)lparam != hwnd) {}
			return 1;
		case WM_CLOSE:
			return OnSwitcherClose();
		default:
			return DefWindowProcW(hwnd, message, wparam, lparam);
	}
}

static VOID CALLBACK EventHookProcedure(HWINEVENTHOOK hook, ULONG event, HWND hwnd, LONG objectid, LONG childid, ULONG threadid, ULONG timestamp)
{
	switch (event) {
		case EVENT_SYSTEM_FOREGROUND:
			Log(L"FOREGROUND WINDOW EVENT\n");
			OnShellWindowActivated(hwnd);
			break;
		case EVENT_OBJECT_UNCLOAKED:
			Log(L"UNCLOAKED WINDOW EVENT\n");
			OnShellWindowActivated(hwnd);
			break;
	}
}
