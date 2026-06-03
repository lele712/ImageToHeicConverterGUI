#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif

#ifndef UNICODE
#define UNICODE
#endif

#ifndef _UNICODE
#define _UNICODE
#endif

#ifndef NOMINMAX
#define NOMINMAX
#endif

#ifndef LIBHEIF_STATIC_DEFINE
#define LIBHEIF_STATIC_DEFINE 1
#endif

#ifndef HEIF_STATIC_DEFINE
#define HEIF_STATIC_DEFINE 1
#endif

#ifndef LIBHEIF_STATIC_BUILD
#define LIBHEIF_STATIC_BUILD 1
#endif

#ifndef HEIF_STATIC_BUILD
#define HEIF_STATIC_BUILD 1
#endif

#include <windows.h>
#include <commctrl.h>
#include <uxtheme.h>
#include <shobjidl.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <shlobj.h>
#include <wincodec.h>
#include <wincodecsdk.h>
#include <wrl/client.h>
#include <propvarutil.h>

#include <libheif/heif.h>

#include <vector>
#include <deque>
#include <string>
#include <unordered_set>
#include <algorithm>
#include <cwctype>
#include <cstdint>
#include <cstring>
#include <climits>
#include <utility>
#include <iterator>
#include <new>
#include <cstdio>
#include <cstdarg>

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "uxtheme.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "oleaut32.lib")
#pragma comment(lib, "uuid.lib")
#pragma comment(lib, "shlwapi.lib")
#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "propsys.lib")

#pragma comment(linker, \
"\"/manifestdependency:type='win32' "\
"name='Microsoft.Windows.Common-Controls' "\
"version='6.0.0.0' "\
"processorArchitecture='*' "\
"publicKeyToken='6595b64144ccf1df' "\
"language='*'\"")

using Microsoft::WRL::ComPtr;

#ifndef LVS_EX_DOUBLEBUFFER
#define LVS_EX_DOUBLEBUFFER 0x00010000
#endif

#ifndef LVS_EX_LABELTIP
#define LVS_EX_LABELTIP 0x00004000
#endif

enum {
    IDC_ADD_FILE = 1001,
    IDC_ADD_DIR,
    IDC_DELETE,
    IDC_LIST,
    IDC_QUALITY_TRACK,
    IDC_QUALITY_EDIT,
    IDC_OUTPUT_EDIT,
    IDC_OUTPUT_BROWSE,
    IDC_START,
    IDC_CANCEL,
    IDC_STATUS,
    IDC_PROGRESS,
    IDC_OPTIMAL_SIZE_CHECK,

    IDC_LABEL_FILE_LIST = 2000,
    IDC_LABEL_QUALITY,
    IDC_LABEL_OUTPUT
};

enum {
    WM_APP_ADD_BATCH = WM_APP + 1,
    WM_APP_SCAN_PROGRESS,
    WM_APP_SCAN_DONE,
    WM_APP_PREPARE_PROGRESS,
    WM_APP_CONVERT_START,
    WM_APP_CONVERT_PROGRESS,
    WM_APP_CONVERT_DONE
};

enum WorkMode {
    MODE_UNKNOWN = 0,
    MODE_TO_HEIC,
    MODE_TO_JPEG
};

struct FileItem {
    std::wstring path;
    std::wstring relDir;
    std::wstring failureLogLine;
    bool fromDir = false;
    bool isHeic = false;
    bool frameChecked = false;
    bool isAnimatedOrMultiFrame = false;
};

struct ConvertTask {
    FileItem item;
    std::wstring finalPath;
    std::wstring prepareFailureReason;
    bool serialLarge = false;
    UINT width = 0;
    UINT height = 0;
};

struct ScanBatch {
    std::vector<FileItem> items;
    int skippedAnimated = 0;
};

struct ScanProgress {
    int checked = 0;
    int found = 0;
    int skippedAnimated = 0;
    bool wasCanceled = false;
};

struct ScanParam {
    std::wstring root;
    HANDLE cancelEvent = nullptr;
    volatile LONG checked = 0;
    volatile LONG found = 0;
    volatile LONG accepted = 0;
    volatile LONG skippedAnimated = 0;
    volatile LONG reachedLimit = 0;
    LONG maxFound = 0;
    ULONGLONG lastPostTick = 0;
    int workerCount = 1;
    CRITICAL_SECTION progressLock = {};
};

struct ScanWorkItem {
    std::wstring path;
};

struct ScanWorkQueue {
    ScanParam* param = nullptr;
    CRITICAL_SECTION lock = {};
    CONDITION_VARIABLE cv = CONDITION_VARIABLE_INIT;
    std::deque<ScanWorkItem> items;
    bool enumerationDone = false;
};

struct PrepareProgress {
    int done = 0;
    int total = 0;
    int large = 0;
    bool wasCanceled = false;
};

struct ConvertStartInfo {
    int total = 0;
    int parallelCount = 0;
    int serialCount = 0;
    int workerCount = 0;
    int x265ThreadLimit = 1;
    WorkMode mode = MODE_UNKNOWN;
};

struct ConvertProgress {
    int done = 0;
    int total = 0;
    int success = 0;
    int fail = 0;
    bool wasCanceled = false;
    std::vector<FileItem> failedItems;
    std::wstring failedListPath;
    bool failedListWritten = false;
};

struct ComInitScope {
    HRESULT hr;

    explicit ComInitScope(DWORD flags) : hr(CoInitializeEx(nullptr, flags)) {}

    ~ComInitScope() {
        if (SUCCEEDED(hr)) {
            CoUninitialize();
        }
    }

    bool ok() const {
        return SUCCEEDED(hr);
    }
};

struct OleInitScope {
    HRESULT hr;

    OleInitScope() : hr(OleInitialize(nullptr)) {}

    ~OleInitScope() {
        if (SUCCEEDED(hr)) {
            OleUninitialize();
        }
    }

    bool ok() const {
        return SUCCEEDED(hr);
    }
};

HINSTANCE g_hInst = nullptr;
HWND g_hwnd = nullptr;

HWND g_btnAddFile = nullptr;
HWND g_btnAddDir = nullptr;
HWND g_btnDelete = nullptr;
HWND g_labelFileList = nullptr;
HWND g_list = nullptr;
HWND g_labelQuality = nullptr;
HWND g_track = nullptr;
HWND g_editQ = nullptr;
HWND g_chkOptimalSize = nullptr;
HWND g_labelOutput = nullptr;
HWND g_editOut = nullptr;
HWND g_btnBrowse = nullptr;
HWND g_btnStart = nullptr;
HWND g_btnCancel = nullptr;
HWND g_status = nullptr;
HWND g_progress = nullptr;

HFONT g_font = nullptr;
HBRUSH g_bgBrush = nullptr;

int g_dpi = 96;
int g_quality = 90;
bool g_optimalSize = false;
WorkMode g_mode = MODE_UNKNOWN;

bool g_capabilityOk = false;
bool g_closeAfterConvert = false;
bool g_closeAfterScan = false;
bool g_listReadOnly = false;

std::vector<FileItem> g_items;
std::unordered_set<std::wstring> g_seen;

std::vector<FileItem> g_scanBufferedItems;
int g_scanBufferedSkippedAnimated = 0;

LONG g_scanning = 0;
LONG g_converting = 0;

HANDLE g_cancelEvent = nullptr;
HANDLE g_scanCancelEvent = nullptr;

WNDPROC g_oldListProc = nullptr;
WNDPROC g_oldQualityEditProc = nullptr;

const int MAX_ITEMS = 500000;
const uint64_t LARGE_IMAGE_PIXELS = 64000000ULL;
const size_t SCAN_QUEUE_LIMIT = 4096;

bool IsCancelRequested(HANDLE h) {
    return h && WaitForSingleObject(h, 0) == WAIT_OBJECT_0;
}

LONG ReadInterlockedLong(volatile LONG* value) {
    return InterlockedCompareExchange(value, 0, 0);
}

bool DuplicateHandleForWorker(HANDLE source, HANDLE* duplicate) {
    if (!duplicate) {
        return false;
    }

    *duplicate = nullptr;

    if (!source) {
        return false;
    }

    return DuplicateHandle(
        GetCurrentProcess(),
        source,
        GetCurrentProcess(),
        duplicate,
        0,
        FALSE,
        DUPLICATE_SAME_ACCESS
    ) != FALSE;
}

void CloseHandleIfValid(HANDLE& h) {
    if (h) {
        CloseHandle(h);
        h = nullptr;
    }
}

#if defined(_DEBUG) || defined(HEIC_ENABLE_FAILURE_LOG)

CRITICAL_SECTION g_debugLogLock = {};
INIT_ONCE g_debugLogInitOnce = INIT_ONCE_STATIC_INIT;
BOOL CALLBACK InitDebugLogOnce(
    PINIT_ONCE,
    PVOID,
    PVOID*
) {
    InitializeCriticalSection(&g_debugLogLock);
    return TRUE;
}

std::wstring TrimTrailingNewLines(std::wstring s) {
    while (!s.empty() && (s.back() == L'\r' || s.back() == L'\n' || s.back() == L' ' || s.back() == L'\t')) {
        s.pop_back();
    }

    return s;
}

std::wstring Win32ErrorToText(DWORD error) {
    if (error == ERROR_SUCCESS) {
        return L"ERROR_SUCCESS";
    }

    wchar_t* buffer = nullptr;

    DWORD flags =
        FORMAT_MESSAGE_ALLOCATE_BUFFER |
        FORMAT_MESSAGE_FROM_SYSTEM |
        FORMAT_MESSAGE_IGNORE_INSERTS;

    DWORD chars = FormatMessageW(
        flags,
        nullptr,
        error,
        0,
        reinterpret_cast<LPWSTR>(&buffer),
        0,
        nullptr
    );

    std::wstring text;

    if (chars && buffer) {
        text.assign(buffer, chars);
        LocalFree(buffer);
        text = TrimTrailingNewLines(text);
    }
    else {
        text = L"无法获取错误文本";
    }

    wchar_t hex[32] = {};
    swprintf_s(hex, L"0x%08lX", error);

    return std::wstring(hex) + L" " + text;
}

std::wstring HResultToText(HRESULT hr) {
    return Win32ErrorToText(static_cast<DWORD>(hr));
}

const wchar_t* ConvertReturnCodeText(int code) {
    switch (code) {
    case 0: return L"成功";
    case 102: return L"WIC 解码器创建失败";
    case 103: return L"读取第 0 帧失败";
    case 104: return L"创建或打开输出文件失败";
    case 105: return L"创建编码器失败";
    case 106: return L"初始化编码器失败";
    case 107: return L"创建编码帧失败";
    case 108: return L"设置编码参数失败";
    case 109: return L"像素转换、写入像素或 HEIC 编码失败";
    case 110: return L"提交编码帧失败";
    case 111: return L"提交容器或写入文件失败";
    case 112: return L"动图或多帧图片被跳过";
    case 113: return L"读取尺寸或设置帧属性失败";
    case 120: return L"图片尺寸过大或内存分配失败";
    case 121: return L"创建 HEIF 图像缓冲失败";
    case 130: return L"用户取消";
    default: return L"未知错误";
    }
}

thread_local std::wstring g_lastDebugFailureLogLine;

std::wstring DebugMakeFailureLogLine(
    const wchar_t* stage,
    const std::wstring& finalPath,
    const std::wstring& tempPath,
    int code,
    const std::wstring& detail
) {
    std::wstring line;
    line += L"stage=";
    line += stage ? stage : L"";
    line += L" | code=";
    line += std::to_wstring(code);
    line += L" | reason=";
    line += ConvertReturnCodeText(code);

    if (!detail.empty()) {
        line += L" | detail=";
        line += detail;
    }

    if (!finalPath.empty()) {
        line += L" | final=";
        line += finalPath;
    }

    if (!tempPath.empty()) {
        line += L" | temp=";
        line += tempPath;
    }

    return line;
}

void DebugSetLastFailureLogLine(
    const wchar_t* stage,
    const std::wstring& finalPath,
    const std::wstring& tempPath,
    int code,
    const std::wstring& detail
) {
    g_lastDebugFailureLogLine = DebugMakeFailureLogLine(stage, finalPath, tempPath, code, detail);
}

std::wstring DebugTakeLastFailureLogLine() {
    std::wstring line;
    line.swap(g_lastDebugFailureLogLine);
    return line;
}

std::wstring DebugBuildFailureLogLine(
    const wchar_t* stage,
    const std::wstring& finalPath,
    const std::wstring& tempPath,
    int code,
    const std::wstring& detail
) {
    return DebugMakeFailureLogLine(stage, finalPath, tempPath, code, detail);
}

std::string DebugWideToUtf8(const std::wstring& s) {
    if (s.empty()) {
        return std::string();
    }

    int bytes = WideCharToMultiByte(
        CP_UTF8,
        0,
        s.c_str(),
        static_cast<int>(s.size()),
        nullptr,
        0,
        nullptr,
        nullptr
    );

    if (bytes <= 0) {
        return std::string();
    }

    std::string out(static_cast<size_t>(bytes), '\0');

    int written = WideCharToMultiByte(
        CP_UTF8,
        0,
        s.c_str(),
        static_cast<int>(s.size()),
        &out[0],
        bytes,
        nullptr,
        nullptr
    );

    if (written != bytes) {
        return std::string();
    }

    return out;
}

void DebugLogLine(const wchar_t* format, ...);

void DebugBeginLogFile(const std::wstring&) {
    InitOnceExecuteOnce(&g_debugLogInitOnce, InitDebugLogOnce, nullptr, nullptr);
    DebugLogLine(L"[HEIC Converter][debug-log] 失败详情将写入失败项目.txt，不再创建单独调试日志文件");
}
void DebugLogLine(const wchar_t* format, ...) {
    InitOnceExecuteOnce(&g_debugLogInitOnce, InitDebugLogOnce, nullptr, nullptr);

    wchar_t buffer[4096] = {};

    va_list args;
    va_start(args, format);
    _vsnwprintf_s(buffer, _countof(buffer), _TRUNCATE, format, args);
    va_end(args);

    EnterCriticalSection(&g_debugLogLock);

    OutputDebugStringW(buffer);
    OutputDebugStringW(L"\r\n");

    LeaveCriticalSection(&g_debugLogLock);
}

void DebugLogConvertFailure(
    const wchar_t* stage,
    const std::wstring& inputPath,
    const std::wstring& finalPath,
    const std::wstring& tempPath,
    int code,
    const std::wstring& detail
) {
    DebugSetLastFailureLogLine(stage, finalPath, tempPath, code, detail);

    DebugLogLine(
        L"[HEIC Converter][失败] stage=%s code=%d reason=%s detail=%s",
        stage ? stage : L"",
        code,
        ConvertReturnCodeText(code),
        detail.empty() ? L"-" : detail.c_str()
    );

    DebugLogLine(L"    input = %s", inputPath.empty() ? L"-" : inputPath.c_str());
    DebugLogLine(L"    final = %s", finalPath.empty() ? L"-" : finalPath.c_str());

    if (!tempPath.empty()) {
        DebugLogLine(L"    temp  = %s", tempPath.c_str());
    }
}

void DebugLogHResultFailure(
    const wchar_t* stage,
    const std::wstring& inputPath,
    const std::wstring& outputPath,
    int code,
    HRESULT hr
) {
    DebugLogConvertFailure(stage, inputPath, outputPath, L"", code, HResultToText(hr));
}

void DebugLogWin32Failure(
    const wchar_t* stage,
    const std::wstring& inputPath,
    const std::wstring& outputPath,
    int code,
    DWORD error
) {
    DebugLogConvertFailure(stage, inputPath, outputPath, L"", code, Win32ErrorToText(error));
}

void DebugLogHeifFailure(
    const wchar_t* stage,
    const std::wstring& inputPath,
    const std::wstring& outputPath,
    int code,
    const heif_error& err
) {
    std::wstring detail;

    detail += L"heif_error code=";
    detail += std::to_wstring(static_cast<int>(err.code));
    detail += L", subcode=";
    detail += std::to_wstring(static_cast<int>(err.subcode));

    if (err.message) {
        int chars = MultiByteToWideChar(CP_UTF8, 0, err.message, -1, nullptr, 0);

        if (chars > 0) {
            std::wstring message(static_cast<size_t>(chars), L'\0');

            if (MultiByteToWideChar(CP_UTF8, 0, err.message, -1, &message[0], chars) > 0) {
                while (!message.empty() && message.back() == L'\0') {
                    message.pop_back();
                }

                detail += L", message=";
                detail += message;
            }
        }
    }

    DebugLogConvertFailure(stage, inputPath, outputPath, L"", code, detail);
}

#else

std::wstring Win32ErrorToText(DWORD) {
    return std::wstring();
}

std::wstring HResultToText(HRESULT) {
    return std::wstring();
}

void DebugLogLine(const wchar_t*, ...) {}

void DebugBeginLogFile(const std::wstring&) {}

std::wstring DebugTakeLastFailureLogLine() {
    return std::wstring();
}

std::wstring DebugBuildFailureLogLine(
    const wchar_t*,
    const std::wstring&,
    const std::wstring&,
    int,
    const std::wstring&
) {
    return std::wstring();
}

void DebugLogConvertFailure(
    const wchar_t*,
    const std::wstring&,
    const std::wstring&,
    const std::wstring&,
    int,
    const std::wstring&
) {
}

void DebugLogHResultFailure(
    const wchar_t*,
    const std::wstring&,
    const std::wstring&,
    int,
    HRESULT
) {
}

void DebugLogWin32Failure(
    const wchar_t*,
    const std::wstring&,
    const std::wstring&,
    int,
    DWORD
) {
}

void DebugLogHeifFailure(
    const wchar_t*,
    const std::wstring&,
    const std::wstring&,
    int,
    const heif_error&
) {
}

#endif

int DebugReturnFailure(
    const wchar_t* stage,
    const std::wstring& inputPath,
    const std::wstring& outputPath,
    int code,
    const std::wstring& detail = std::wstring()
) {
    DebugLogConvertFailure(stage, inputPath, outputPath, L"", code, detail);
    return code;
}

int DebugReturnHResult(
    const wchar_t* stage,
    const std::wstring& inputPath,
    const std::wstring& outputPath,
    int code,
    HRESULT hr
) {
    DebugLogHResultFailure(stage, inputPath, outputPath, code, hr);
    return code;
}

int DebugReturnWin32(
    const wchar_t* stage,
    const std::wstring& inputPath,
    const std::wstring& outputPath,
    int code,
    DWORD error
) {
    DebugLogWin32Failure(stage, inputPath, outputPath, code, error);
    return code;
}

int DebugReturnHeif(
    const wchar_t* stage,
    const std::wstring& inputPath,
    const std::wstring& outputPath,
    int code,
    const heif_error& err
) {
    DebugLogHeifFailure(stage, inputPath, outputPath, code, err);
    return code;
}

template <typename T>
bool PostOwnedPointerMessage(UINT message, WPARAM wParam, T* payload) {
    HWND hwnd = g_hwnd;

    if (payload && hwnd && IsWindow(hwnd) &&
        PostMessageW(hwnd, message, wParam, reinterpret_cast<LPARAM>(payload))) {
        return true;
    }

    delete payload;
    return false;
}

int S(int v) {
    return MulDiv(v, g_dpi, 96);
}

std::wstring ToLowerCopy(std::wstring s) {
    std::transform(s.begin(), s.end(), s.begin(), [](wchar_t ch) {
        return static_cast<wchar_t>(towlower(ch));
        });
    return s;
}

std::wstring NormalizeKey(std::wstring s) {
    std::replace(s.begin(), s.end(), L'/', L'\\');
    return ToLowerCopy(s);
}

std::wstring FullPathOf(const std::wstring& p) {
    DWORD need = GetFullPathNameW(p.c_str(), 0, nullptr, nullptr);
    if (!need) return p;

    std::vector<wchar_t> buf(need + 2);
    DWORD len = GetFullPathNameW(p.c_str(), static_cast<DWORD>(buf.size()), buf.data(), nullptr);
    if (!len) return p;

    return std::wstring(buf.data(), len);
}

int GetOptimalWorkerCount() {
    DWORD length = 0;

    if (GetLogicalProcessorInformation(nullptr, &length)) {
        return 1;
    }

    DWORD error = GetLastError();

    if (error != ERROR_INSUFFICIENT_BUFFER || length == 0) {
        return 1;
    }

    std::vector<SYSTEM_LOGICAL_PROCESSOR_INFORMATION> buffer(
        length / sizeof(SYSTEM_LOGICAL_PROCESSOR_INFORMATION)
    );

    if (!GetLogicalProcessorInformation(buffer.data(), &length)) {
        return 1;
    }

    int physicalCores = 0;

    for (const auto& info : buffer) {
        if (info.Relationship == RelationProcessorCore) {
            physicalCores++;
        }
    }

    if (physicalCores <= 0) {
        physicalCores = 1;
    }

    int count = physicalCores - 3;

    if (count < 1) count = 1;
    if (count > 64) count = 64;

    return count;
}

std::wstring GetExtLower(const std::wstring& path) {
    LPCWSTR e = PathFindExtensionW(path.c_str());
    if (!e || !*e) return L"";
    return ToLowerCopy(e);
}

bool IsHeicFile(const std::wstring& path) {
    std::wstring e = GetExtLower(path);
    return e == L".heic" || e == L".heif";
}

bool IsSupportedInputFile(const std::wstring& path) {
    std::wstring e = GetExtLower(path);

    return
        e == L".heic" ||
        e == L".heif" ||
        e == L".jpg" ||
        e == L".jpeg" ||
        e == L".png" ||
        e == L".bmp" ||
        e == L".tiff" ||
        e == L".gif";
}

std::wstring DirectoryOf(const std::wstring& path) {
    size_t pos = path.find_last_of(L"\\/");

    if (pos == std::wstring::npos) {
        return L"";
    }

    if (pos == 2 && path.size() >= 3 && path[1] == L':') {
        return path.substr(0, 3);
    }

    if (pos == 0) {
        return path.substr(0, 1);
    }

    return path.substr(0, pos);
}

std::wstring FileNameOf(const std::wstring& path) {
    return PathFindFileNameW(path.c_str());
}

bool IsPathSlash(wchar_t ch) {
    return ch == L'\\' || ch == L'/';
}

int TextWidthForHdc(HDC hdc, const std::wstring& text) {
    if (!hdc || text.empty()) {
        return 0;
    }

    SIZE size = {};

    if (!GetTextExtentPoint32W(
        hdc,
        text.c_str(),
        static_cast<int>(text.size()),
        &size
    )) {
        return 0;
    }

    return size.cx;
}

bool TextFitsForHdc(HDC hdc, const std::wstring& text, int maxWidth) {
    if (maxWidth <= 0) {
        return text.empty();
    }

    return TextWidthForHdc(hdc, text) <= maxWidth;
}

std::wstring DisplayRootOfPath(const std::wstring& path) {
    if (path.empty()) {
        return L"";
    }

    const std::wstring deviceUncPrefix = L"\\\\?\\UNC\\";

    if (path.compare(0, deviceUncPrefix.size(), deviceUncPrefix) == 0) {
        size_t serverStart = deviceUncPrefix.size();
        size_t serverEnd = path.find_first_of(L"\\/", serverStart);

        if (serverEnd == std::wstring::npos) {
            return L"\\\\" + path.substr(serverStart);
        }

        size_t shareEnd = path.find_first_of(L"\\/", serverEnd + 1);

        if (shareEnd == std::wstring::npos) {
            return L"\\\\" + path.substr(serverStart);
        }

        return L"\\\\" + path.substr(serverStart, shareEnd - serverStart + 1);
    }

    const std::wstring devicePrefix = L"\\\\?\\";

    if (path.compare(0, devicePrefix.size(), devicePrefix) == 0 &&
        path.size() >= devicePrefix.size() + 3 &&
        path[devicePrefix.size() + 1] == L':' &&
        IsPathSlash(path[devicePrefix.size() + 2])) {
        return path.substr(devicePrefix.size(), 3);
    }

    if (path.size() >= 3 && path[1] == L':' && IsPathSlash(path[2])) {
        return path.substr(0, 3);
    }

    if (path.size() >= 2 && path[1] == L':') {
        return path.substr(0, 2);
    }

    if (path.size() >= 2 && IsPathSlash(path[0]) && IsPathSlash(path[1])) {
        size_t serverEnd = path.find_first_of(L"\\/", 2);

        if (serverEnd == std::wstring::npos) {
            return path;
        }

        size_t shareEnd = path.find_first_of(L"\\/", serverEnd + 1);

        if (shareEnd == std::wstring::npos) {
            return path;
        }

        return path.substr(0, shareEnd + 1);
    }

    if (IsPathSlash(path[0])) {
        return L"\\";
    }

    return L"";
}

std::wstring RootEllipsisPrefix(const std::wstring& root) {
    std::wstring prefix = root;
    std::replace(prefix.begin(), prefix.end(), L'/', L'\\');

    if (!prefix.empty() && !IsPathSlash(prefix.back())) {
        prefix += L"\\";
    }

    prefix += L"...\\";
    return prefix;
}

std::wstring CompactTextMiddleForWidth(
    HDC hdc,
    const std::wstring& text,
    int maxWidth
) {
    if (TextFitsForHdc(hdc, text, maxWidth)) {
        return text;
    }

    const std::wstring ellipsis = L"...";

    if (TextWidthForHdc(hdc, ellipsis) > maxWidth) {
        return L"";
    }

    int low = 0;
    int high = static_cast<int>(text.size());
    int best = 0;

    while (low <= high) {
        int keep = (low + high) / 2;
        int left = (keep + 1) / 2;
        int right = keep - left;

        if (left + right > static_cast<int>(text.size())) {
            right = static_cast<int>(text.size()) - left;
        }

        std::wstring candidate =
            text.substr(0, static_cast<size_t>(left)) +
            ellipsis +
            text.substr(text.size() - static_cast<size_t>(right));

        if (TextFitsForHdc(hdc, candidate, maxWidth)) {
            best = keep;
            low = keep + 1;
        }
        else {
            high = keep - 1;
        }
    }

    int left = (best + 1) / 2;
    int right = best - left;

    if (left + right > static_cast<int>(text.size())) {
        right = static_cast<int>(text.size()) - left;
    }

    return
        text.substr(0, static_cast<size_t>(left)) +
        ellipsis +
        text.substr(text.size() - static_cast<size_t>(right));
}

std::wstring CompactFileNameForWidth(
    HDC hdc,
    const std::wstring& fileName,
    int maxWidth
) {
    if (TextFitsForHdc(hdc, fileName, maxWidth)) {
        return fileName;
    }

    const std::wstring ellipsis = L"...";
    size_t dot = fileName.find_last_of(L'.');
    bool hasExtension = dot != std::wstring::npos && dot > 0 && dot + 1 < fileName.size();

    if (hasExtension) {
        std::wstring stem = fileName.substr(0, dot);
        std::wstring ext = fileName.substr(dot);

        int low = 0;
        int high = static_cast<int>(stem.size());
        int best = -1;

        while (low <= high) {
            int keep = (low + high) / 2;
            std::wstring candidate =
                stem.substr(0, static_cast<size_t>(keep)) + ellipsis + ext;

            if (TextFitsForHdc(hdc, candidate, maxWidth)) {
                best = keep;
                low = keep + 1;
            }
            else {
                high = keep - 1;
            }
        }

        if (best >= 0) {
            return stem.substr(0, static_cast<size_t>(best)) + ellipsis + ext;
        }
    }

    return CompactTextMiddleForWidth(hdc, fileName, maxWidth);
}

std::wstring MakeListDisplayPathForHdc(
    HDC hdc,
    const std::wstring& path,
    int maxWidth
) {
    if (!hdc || maxWidth <= 0 || TextFitsForHdc(hdc, path, maxWidth)) {
        return path;
    }

    std::wstring fileName = FileNameOf(path);

    if (fileName.empty()) {
        return CompactTextMiddleForWidth(hdc, path, maxWidth);
    }

    std::wstring root = DisplayRootOfPath(path);
    std::wstring rootPrefix = RootEllipsisPrefix(root);
    std::wstring rootCandidate = rootPrefix + fileName;

    if (TextFitsForHdc(hdc, rootCandidate, maxWidth)) {
        return rootCandidate;
    }

    int remainingForFileName = maxWidth - TextWidthForHdc(hdc, rootPrefix);

    if (remainingForFileName > TextWidthForHdc(hdc, L"...")) {
        std::wstring compactName = CompactFileNameForWidth(hdc, fileName, remainingForFileName);
        std::wstring candidate = rootPrefix + compactName;

        if (TextFitsForHdc(hdc, candidate, maxWidth)) {
            return candidate;
        }
    }

    std::wstring fallbackPrefix = L"...\\";
    std::wstring fallbackCandidate = fallbackPrefix + fileName;

    if (TextFitsForHdc(hdc, fallbackCandidate, maxWidth)) {
        return fallbackCandidate;
    }

    remainingForFileName = maxWidth - TextWidthForHdc(hdc, fallbackPrefix);

    if (remainingForFileName > TextWidthForHdc(hdc, L"...")) {
        return fallbackPrefix + CompactFileNameForWidth(hdc, fileName, remainingForFileName);
    }

    return CompactFileNameForWidth(hdc, fileName, maxWidth);
}

std::wstring MakeListDisplayPath(const std::wstring& path) {
    if (!g_list) {
        return path;
    }

    int columnWidth = static_cast<int>(SendMessageW(g_list, LVM_GETCOLUMNWIDTH, 0, 0));
    int maxWidth = columnWidth - S(18);

    if (maxWidth <= S(24)) {
        return path;
    }

    HDC hdc = GetDC(g_list);

    if (!hdc) {
        return path;
    }

    HFONT font = reinterpret_cast<HFONT>(SendMessageW(g_list, WM_GETFONT, 0, 0));
    HGDIOBJ oldFont = nullptr;

    if (font) {
        oldFont = SelectObject(hdc, font);
    }

    std::wstring display = MakeListDisplayPathForHdc(hdc, path, maxWidth);

    if (oldFont) {
        SelectObject(hdc, oldFont);
    }

    ReleaseDC(g_list, hdc);
    return display;
}

std::wstring ReplaceExtensionSimple(const std::wstring& path, const std::wstring& ext) {
    std::wstring s = path;
    size_t slash = s.find_last_of(L"\\/");
    size_t dot = s.find_last_of(L'.');

    if (dot != std::wstring::npos && (slash == std::wstring::npos || dot > slash)) {
        s.erase(dot);
    }

    s += ext;
    return s;
}

std::wstring JoinPath(const std::wstring& a, const std::wstring& b) {
    if (a.empty()) return b;
    if (b.empty()) return a;

    if (a.back() == L'\\' || a.back() == L'/') {
        return a + b;
    }

    return a + L"\\" + b;
}

bool EnsureDirectory(const std::wstring& dir) {
    if (dir.empty()) return false;

    int r = SHCreateDirectoryExW(nullptr, dir.c_str(), nullptr);
    return r == ERROR_SUCCESS || r == ERROR_ALREADY_EXISTS || r == ERROR_FILE_EXISTS;
}

std::wstring MakeRelativeDir(const std::wstring& root, const std::wstring& file) {
    std::wstring parent = DirectoryOf(file);

    std::wstring r = root;
    std::wstring p = parent;

    std::replace(r.begin(), r.end(), L'/', L'\\');
    std::replace(p.begin(), p.end(), L'/', L'\\');

    while (!r.empty() && (r.back() == L'\\' || r.back() == L'/')) {
        r.pop_back();
    }

    if (p.size() <= r.size()) return L"";

    std::wstring rk = ToLowerCopy(r);
    std::wstring pk = ToLowerCopy(p);

    if (pk.compare(0, rk.size(), rk) == 0 && p[r.size()] == L'\\') {
        return p.substr(r.size() + 1);
    }

    return L"";
}

bool ReadExact(HANDLE h, void* buffer, DWORD bytes) {
    DWORD got = 0;
    return ReadFile(h, buffer, bytes, &got, nullptr) && got == bytes;
}

uint32_t ReadBE32(const unsigned char b[4]) {
    return
        (static_cast<uint32_t>(b[0]) << 24) |
        (static_cast<uint32_t>(b[1]) << 16) |
        (static_cast<uint32_t>(b[2]) << 8) |
        static_cast<uint32_t>(b[3]);
}

bool IsAnimatedPngByChunk(const std::wstring& path) {
    HANDLE h = CreateFileW(
        path.c_str(),
        GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        nullptr
    );

    if (h == INVALID_HANDLE_VALUE) return false;

    const unsigned char pngSig[8] = {
        0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'
    };

    unsigned char sig[8] = {};

    if (!ReadExact(h, sig, 8)) {
        CloseHandle(h);
        return false;
    }

    if (std::memcmp(sig, pngSig, 8) != 0) {
        CloseHandle(h);
        return false;
    }

    for (;;) {
        unsigned char lenBuf[4] = {};
        char type[5] = {};

        if (!ReadExact(h, lenBuf, 4)) break;
        if (!ReadExact(h, type, 4)) break;

        type[4] = 0;
        uint32_t len = ReadBE32(lenBuf);

        if (std::memcmp(type, "acTL", 4) == 0) {
            CloseHandle(h);
            return true;
        }

        if (std::memcmp(type, "IEND", 4) == 0) break;

        LARGE_INTEGER move;
        move.QuadPart = static_cast<LONGLONG>(len) + 4;

        if (!SetFilePointerEx(h, move, nullptr, FILE_CURRENT)) break;
    }

    CloseHandle(h);
    return false;
}

void AppendWicDecoderAttempt(
    std::wstring* detail,
    const wchar_t* name,
    HRESULT hr
) {
    if (!detail || SUCCEEDED(hr)) {
        return;
    }

    if (!detail->empty()) {
        *detail += L"; ";
    }

    *detail += name ? name : L"";
    *detail += L"=";
    *detail += HResultToText(hr);
}

HRESULT CreateWicDecoderFromFileLenient(
    IWICImagingFactory* factory,
    const std::wstring& path,
    IWICBitmapDecoder** decoder,
    std::wstring* detail = nullptr
) {
    if (decoder) {
        *decoder = nullptr;
    }

    if (detail) {
        detail->clear();
    }

    if (!factory || !decoder) {
        return E_POINTER;
    }

    HRESULT firstFailure = S_OK;

    HRESULT hr = factory->CreateDecoderFromFilename(
        path.c_str(),
        nullptr,
        GENERIC_READ,
        WICDecodeMetadataCacheOnDemand,
        decoder
    );

    if (SUCCEEDED(hr) && *decoder) {
        return hr;
    }

    firstFailure = hr;
    AppendWicDecoderAttempt(detail, L"filename/on-demand", hr);

    *decoder = nullptr;
    hr = factory->CreateDecoderFromFilename(
        path.c_str(),
        nullptr,
        GENERIC_READ,
        WICDecodeMetadataCacheOnLoad,
        decoder
    );

    if (SUCCEEDED(hr) && *decoder) {
        return hr;
    }

    AppendWicDecoderAttempt(detail, L"filename/on-load", hr);

    ComPtr<IWICStream> stream;
    hr = factory->CreateStream(&stream);

    if (SUCCEEDED(hr) && stream) {
        hr = stream->InitializeFromFilename(path.c_str(), GENERIC_READ);

        if (SUCCEEDED(hr)) {
            *decoder = nullptr;
            hr = factory->CreateDecoderFromStream(
                stream.Get(),
                nullptr,
                WICDecodeMetadataCacheOnDemand,
                decoder
            );

            if (SUCCEEDED(hr) && *decoder) {
                return hr;
            }

            AppendWicDecoderAttempt(detail, L"stream/on-demand", hr);
        }
        else {
            AppendWicDecoderAttempt(detail, L"stream/open", hr);
        }
    }
    else {
        AppendWicDecoderAttempt(detail, L"create-stream", hr);
    }

    return FAILED(firstFailure) ? firstFailure : hr;
}


bool HasMoreThanOneWicFrame(IWICImagingFactory* factory, const std::wstring& path) {
    ComPtr<IWICBitmapDecoder> decoder;

    HRESULT hr = CreateWicDecoderFromFileLenient(factory, path, &decoder);

    if (FAILED(hr) || !decoder) return false;

    UINT count = 0;
    if (FAILED(decoder->GetFrameCount(&count))) return false;

    return count > 1;
}

bool IsAnimatedOrMultiFrameForAdd(IWICImagingFactory* factory, const std::wstring& path) {
    std::wstring e = GetExtLower(path);

    if (e == L".png") {
        return IsAnimatedPngByChunk(path);
    }

    if (e == L".gif" || e == L".tiff" || e == L".heic" || e == L".heif") {
        return HasMoreThanOneWicFrame(factory, path);
    }

    return false;
}


bool GetImageSizeFast(IWICImagingFactory* factory, const std::wstring& path, UINT& width, UINT& height) {
    width = 0;
    height = 0;

    if (!factory) return false;

    ComPtr<IWICBitmapDecoder> decoder;

    HRESULT hr = CreateWicDecoderFromFileLenient(factory, path, &decoder);

    if (FAILED(hr) || !decoder) return false;

    ComPtr<IWICBitmapFrameDecode> frame;
    hr = decoder->GetFrame(0, &frame);

    if (FAILED(hr)) return false;

    hr = frame->GetSize(&width, &height);

    return SUCCEEDED(hr) && width > 0 && height > 0;
}

void CopyIfPresent(
    IWICMetadataQueryReader* reader,
    IWICMetadataQueryWriter* writer,
    const std::wstring& src,
    const std::wstring& dst
) {
    PROPVARIANT value;
    PropVariantInit(&value);

    if (SUCCEEDED(reader->GetMetadataByName(src.c_str(), &value))) {
        if (value.vt != VT_EMPTY) {
            writer->SetMetadataByName(dst.c_str(), &value);
        }
    }

    PropVariantClear(&value);
}

void CopyExifField(
    IWICMetadataQueryReader* reader,
    IWICMetadataQueryWriter* writer,
    bool destJpeg,
    const wchar_t* suffix
) {
    std::wstring srcJpeg = L"/app1/";
    srcJpeg += suffix;

    std::wstring srcPlain = L"/";
    srcPlain += suffix;

    std::wstring dst = destJpeg ? srcJpeg : srcPlain;

    CopyIfPresent(reader, writer, srcJpeg, dst);
    CopyIfPresent(reader, writer, srcPlain, dst);
}

void CopyMetadataSmart(
    IWICBitmapFrameDecode* source,
    IWICBitmapFrameEncode* dest,
    bool destJpeg
) {
    ComPtr<IWICMetadataBlockReader> blockReader;
    ComPtr<IWICMetadataBlockWriter> blockWriter;

    if (SUCCEEDED(source->QueryInterface(IID_PPV_ARGS(&blockReader))) &&
        SUCCEEDED(dest->QueryInterface(IID_PPV_ARGS(&blockWriter)))) {
        blockWriter->InitializeFromBlockReader(blockReader.Get());
    }

    ComPtr<IWICMetadataQueryReader> reader;
    ComPtr<IWICMetadataQueryWriter> writer;

    if (FAILED(source->GetMetadataQueryReader(&reader))) return;
    if (FAILED(dest->GetMetadataQueryWriter(&writer))) return;

    const wchar_t* exifSuffixes[] = {
        L"ifd/{ushort=274}",
        L"ifd/{ushort=271}",
        L"ifd/{ushort=272}",
        L"ifd/{ushort=306}",
        L"ifd/exif/{ushort=36867}",
        L"ifd/exif/{ushort=36868}",
        L"ifd/exif/{ushort=34855}",
        L"ifd/exif/{ushort=33437}",
        L"ifd/exif/{ushort=33434}",
        L"ifd/exif/{ushort=37386}",
        L"ifd/exif/{ushort=37385}",
        L"ifd/exif/{ushort=42036}",
        L"ifd/gps/{ushort=1}",
        L"ifd/gps/{ushort=2}",
        L"ifd/gps/{ushort=3}",
        L"ifd/gps/{ushort=4}",
        L"ifd/gps/{ushort=5}",
        L"ifd/gps/{ushort=6}",
        L"ifd/gps/{ushort=7}",
        L"ifd/gps/{ushort=29}"
    };

    for (auto s : exifSuffixes) {
        CopyExifField(reader.Get(), writer.Get(), destJpeg, s);
    }
}

bool IsAnimatedOrMultiFrameForConvert(const std::wstring& inputPath, IWICBitmapDecoder* decoder) {
    std::wstring ext = GetExtLower(inputPath);

    if (ext == L".png") {
        return IsAnimatedPngByChunk(inputPath);
    }

    if (ext == L".gif" || ext == L".tiff" || ext == L".heic" || ext == L".heif") {
        UINT frameCount = 0;
        return SUCCEEDED(decoder->GetFrameCount(&frameCount)) && frameCount > 1;
    }

    return false;
}

HRESULT ExtractIccProfile(IWICImagingFactory* factory, IWICBitmapFrameDecode* frame, std::vector<uint8_t>& icc) {
    icc.clear();

    UINT count = 0;
    HRESULT hr = frame->GetColorContexts(0, nullptr, &count);

    if (FAILED(hr) || count == 0) {
        return S_FALSE;
    }

    std::vector<ComPtr<IWICColorContext>> contexts(count);
    std::vector<IWICColorContext*> raw(count, nullptr);

    for (UINT i = 0; i < count; ++i) {
        hr = factory->CreateColorContext(contexts[i].GetAddressOf());

        if (FAILED(hr)) {
            return hr;
        }

        raw[i] = contexts[i].Get();
    }

    UINT actual = 0;
    hr = frame->GetColorContexts(count, raw.data(), &actual);

    if (FAILED(hr)) {
        return hr;
    }

    for (UINT i = 0; i < actual; ++i) {
        WICColorContextType type = WICColorContextUninitialized;
        hr = raw[i]->GetType(&type);

        if (FAILED(hr) || type != WICColorContextProfile) {
            continue;
        }

        UINT bytes = 0;
        hr = raw[i]->GetProfileBytes(0, nullptr, &bytes);

        if (FAILED(hr) || bytes == 0) {
            continue;
        }

        icc.resize(bytes);
        UINT actualBytes = 0;
        hr = raw[i]->GetProfileBytes(bytes, icc.data(), &actualBytes);

        if (SUCCEEDED(hr) && actualBytes > 0) {
            icc.resize(actualBytes);
            return S_OK;
        }

        icc.clear();
    }

    return S_FALSE;
}


struct ImageMetadata {
    std::vector<uint8_t> heifExif;
    std::vector<uint8_t> heifXmp;
    std::vector<uint8_t> jpegExifPayload;
    std::vector<uint8_t> jpegXmpPayload;

    bool HasHeifMetadata() const {
        return !heifExif.empty() || !heifXmp.empty();
    }

    bool HasJpegMetadata() const {
        return !jpegExifPayload.empty() || !jpegXmpPayload.empty();
    }
};

bool StartsWithBytes(
    const uint8_t* data,
    size_t dataSize,
    const void* prefix,
    size_t prefixSize
) {
    if (!data || !prefix || dataSize < prefixSize) {
        return false;
    }

    return std::memcmp(data, prefix, prefixSize) == 0;
}

uint16_t ReadBE16At(const uint8_t* p) {
    return static_cast<uint16_t>((static_cast<uint16_t>(p[0]) << 8) | p[1]);
}

uint32_t ReadBE32At(const uint8_t* p) {
    return
        (static_cast<uint32_t>(p[0]) << 24) |
        (static_cast<uint32_t>(p[1]) << 16) |
        (static_cast<uint32_t>(p[2]) << 8) |
        static_cast<uint32_t>(p[3]);
}

bool ReadWholeFileBytes(const std::wstring& path, std::vector<uint8_t>& data) {
    data.clear();

    HANDLE h = CreateFileW(
        path.c_str(),
        GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        nullptr
    );

    if (h == INVALID_HANDLE_VALUE) {
        return false;
    }

    LARGE_INTEGER fileSize = {};

    if (!GetFileSizeEx(h, &fileSize) || fileSize.QuadPart < 0 ||
        static_cast<ULONGLONG>(fileSize.QuadPart) > static_cast<ULONGLONG>(SIZE_MAX)) {
        CloseHandle(h);
        return false;
    }

    try {
        data.resize(static_cast<size_t>(fileSize.QuadPart));
    }
    catch (...) {
        CloseHandle(h);
        data.clear();
        return false;
    }

    uint8_t* p = data.data();
    size_t remaining = data.size();

    while (remaining > 0) {
        DWORD chunk = remaining > 0x40000000u ? 0x40000000u : static_cast<DWORD>(remaining);
        DWORD got = 0;

        if (!ReadFile(h, p, chunk, &got, nullptr) || got == 0) {
            CloseHandle(h);
            data.clear();
            return false;
        }

        p += got;
        remaining -= got;
    }

    CloseHandle(h);
    return true;
}

bool WriteWholeFileBytes(const std::wstring& path, const std::vector<uint8_t>& data) {
    HANDLE h = CreateFileW(
        path.c_str(),
        GENERIC_WRITE,
        0,
        nullptr,
        CREATE_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        nullptr
    );

    if (h == INVALID_HANDLE_VALUE) {
        return false;
    }

    const uint8_t* p = data.data();
    size_t remaining = data.size();

    while (remaining > 0) {
        DWORD chunk = remaining > 0x40000000u ? 0x40000000u : static_cast<DWORD>(remaining);
        DWORD written = 0;

        if (!WriteFile(h, p, chunk, &written, nullptr) || written != chunk) {
            CloseHandle(h);
            return false;
        }

        p += written;
        remaining -= written;
    }

    CloseHandle(h);
    return true;
}

bool LooksLikeTiffHeader(const uint8_t* p, size_t size) {
    if (!p || size < 8) {
        return false;
    }

    return
        (p[0] == 'I' && p[1] == 'I' && p[2] == 42 && p[3] == 0) ||
        (p[0] == 'M' && p[1] == 'M' && p[2] == 0 && p[3] == 42);
}

bool ExtractTiffFromHeifExif(
    const std::vector<uint8_t>& rawExif,
    std::vector<uint8_t>& tiff
) {
    tiff.clear();

    if (rawExif.empty()) {
        return false;
    }

    if (LooksLikeTiffHeader(rawExif.data(), rawExif.size())) {
        tiff = rawExif;
        return true;
    }

    if (rawExif.size() <= 4) {
        return false;
    }

    uint32_t offset = ReadBE32At(rawExif.data());
    size_t start = 4;

    if (offset <= rawExif.size() - 4) {
        start = 4 + static_cast<size_t>(offset);
    }

    if (start < rawExif.size() && LooksLikeTiffHeader(rawExif.data() + start, rawExif.size() - start)) {
        tiff.assign(rawExif.begin() + static_cast<ptrdiff_t>(start), rawExif.end());
        return true;
    }

    if (LooksLikeTiffHeader(rawExif.data() + 4, rawExif.size() - 4)) {
        tiff.assign(rawExif.begin() + 4, rawExif.end());
        return true;
    }

    return false;
}

void MakeJpegExifPayload(
    const std::vector<uint8_t>& tiff,
    std::vector<uint8_t>& payload
) {
    static const uint8_t kExifPrefix[] = { 'E', 'x', 'i', 'f', 0, 0 };

    payload.clear();
    payload.insert(payload.end(), kExifPrefix, kExifPrefix + sizeof(kExifPrefix));
    payload.insert(payload.end(), tiff.begin(), tiff.end());
}

void MakeJpegXmpPayload(
    const std::vector<uint8_t>& xmp,
    std::vector<uint8_t>& payload
) {
    static const char kXmpPrefix[] = "http://ns.adobe.com/xap/1.0/";

    payload.clear();
    payload.insert(
        payload.end(),
        reinterpret_cast<const uint8_t*>(kXmpPrefix),
        reinterpret_cast<const uint8_t*>(kXmpPrefix) + sizeof(kXmpPrefix)
    );
    payload.insert(payload.end(), xmp.begin(), xmp.end());
}

bool ReadBytesFromHandle(HANDLE h, void* buffer, size_t bytes) {
    uint8_t* p = static_cast<uint8_t*>(buffer);
    size_t remaining = bytes;

    while (remaining > 0) {
        DWORD chunk = remaining > 0x40000000u ? 0x40000000u : static_cast<DWORD>(remaining);
        DWORD got = 0;

        if (!ReadFile(h, p, chunk, &got, nullptr) || got != chunk) {
            return false;
        }

        p += got;
        remaining -= got;
    }

    return true;
}

bool ReadVectorFromHandle(HANDLE h, size_t bytes, std::vector<uint8_t>& data) {
    data.clear();

    try {
        data.resize(bytes);
    }
    catch (...) {
        data.clear();
        return false;
    }

    if (bytes == 0) {
        return true;
    }

    if (!ReadBytesFromHandle(h, data.data(), bytes)) {
        data.clear();
        return false;
    }

    return true;
}

bool SkipBytesInHandle(HANDLE h, uint64_t bytes) {
    LARGE_INTEGER move;

    while (bytes > 0) {
        uint64_t step = bytes > 0x7fffffffULL ? 0x7fffffffULL : bytes;
        move.QuadPart = static_cast<LONGLONG>(step);

        if (!SetFilePointerEx(h, move, nullptr, FILE_CURRENT)) {
            return false;
        }

        bytes -= step;
    }

    return true;
}

bool ExtractMetadataFromJpegFile(
    const std::wstring& path,
    ImageMetadata& metadata
) {
    HANDLE h = CreateFileW(
        path.c_str(),
        GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        nullptr
    );

    if (h == INVALID_HANDLE_VALUE) {
        return false;
    }

    unsigned char soi[2] = {};

    if (!ReadExact(h, soi, 2) || soi[0] != 0xFF || soi[1] != 0xD8) {
        CloseHandle(h);
        return false;
    }

    static const uint8_t kExifPrefix[] = { 'E', 'x', 'i', 'f', 0, 0 };
    static const char kXmpPrefix[] = "http://ns.adobe.com/xap/1.0/";

    for (;;) {
        unsigned char b = 0;

        if (!ReadExact(h, &b, 1)) {
            break;
        }

        if (b != 0xFF) {
            break;
        }

        do {
            if (!ReadExact(h, &b, 1)) {
                CloseHandle(h);
                return metadata.HasHeifMetadata() || metadata.HasJpegMetadata();
            }
        } while (b == 0xFF);

        uint8_t marker = b;

        if (marker == 0xDA || marker == 0xD9) {
            break;
        }

        if (marker == 0x01 || (marker >= 0xD0 && marker <= 0xD7)) {
            continue;
        }

        unsigned char lenBuf[2] = {};

        if (!ReadExact(h, lenBuf, 2)) {
            break;
        }

        uint16_t segmentLength = ReadBE16At(lenBuf);

        if (segmentLength < 2) {
            break;
        }

        size_t payloadSize = static_cast<size_t>(segmentLength) - 2;

        if (marker == 0xE1) {
            std::vector<uint8_t> payload;

            if (!ReadVectorFromHandle(h, payloadSize, payload)) {
                break;
            }

            if (StartsWithBytes(payload.data(), payload.size(), kExifPrefix, sizeof(kExifPrefix))) {
                if (metadata.heifExif.empty() && payload.size() > sizeof(kExifPrefix)) {
                    metadata.heifExif.assign(
                        payload.data() + sizeof(kExifPrefix),
                        payload.data() + payload.size()
                    );
                    metadata.jpegExifPayload = std::move(payload);
                }
            }
            else if (StartsWithBytes(payload.data(), payload.size(), kXmpPrefix, sizeof(kXmpPrefix))) {
                if (metadata.heifXmp.empty() && payload.size() > sizeof(kXmpPrefix)) {
                    metadata.heifXmp.assign(
                        payload.data() + sizeof(kXmpPrefix),
                        payload.data() + payload.size()
                    );
                    metadata.jpegXmpPayload = std::move(payload);
                }
            }
        }
        else if (!SkipBytesInHandle(h, payloadSize)) {
            break;
        }

        if (!metadata.heifExif.empty() && !metadata.heifXmp.empty()) {
            break;
        }
    }

    CloseHandle(h);
    return metadata.HasHeifMetadata() || metadata.HasJpegMetadata();
}

bool ExtractMetadataFromHeifFile(
    const std::wstring& path,
    ImageMetadata& metadata
) {
    std::vector<uint8_t> file;

    if (!ReadWholeFileBytes(path, file) || file.empty()) {
        return false;
    }

    struct heif_context* ctx = heif_context_alloc();

    if (!ctx) {
        return false;
    }

    struct heif_error err = heif_context_read_from_memory_without_copy(
        ctx,
        file.data(),
        file.size(),
        nullptr
    );

    if (err.code != heif_error_Ok) {
        heif_context_free(ctx);
        return false;
    }

    struct heif_image_handle* handle = nullptr;
    err = heif_context_get_primary_image_handle(ctx, &handle);

    if (err.code != heif_error_Ok || !handle) {
        heif_context_free(ctx);
        return false;
    }

    int count = heif_image_handle_get_number_of_metadata_blocks(handle, nullptr);

    if (count > 0) {
        std::vector<heif_item_id> ids(static_cast<size_t>(count));
        int actual = heif_image_handle_get_list_of_metadata_block_IDs(
            handle,
            nullptr,
            ids.data(),
            count
        );

        for (int i = 0; i < actual; ++i) {
            const char* type = heif_image_handle_get_metadata_type(handle, ids[i]);
            const char* contentType = heif_image_handle_get_metadata_content_type(handle, ids[i]);
            size_t size = heif_image_handle_get_metadata_size(handle, ids[i]);

            if (!type || size == 0 || size > static_cast<size_t>(INT_MAX)) {
                continue;
            }

            std::vector<uint8_t> raw(size);
            err = heif_image_handle_get_metadata(handle, ids[i], raw.data());

            if (err.code != heif_error_Ok) {
                continue;
            }

            if (std::strcmp(type, "Exif") == 0) {
                std::vector<uint8_t> tiff;

                if (metadata.heifExif.empty() && ExtractTiffFromHeifExif(raw, tiff)) {
                    metadata.heifExif = tiff;
                    MakeJpegExifPayload(tiff, metadata.jpegExifPayload);
                }
            }
            else if (contentType && std::strcmp(contentType, "application/rdf+xml") == 0) {
                if (metadata.heifXmp.empty()) {
                    metadata.heifXmp = raw;
                    MakeJpegXmpPayload(raw, metadata.jpegXmpPayload);
                }
            }
        }
    }

    heif_image_handle_release(handle);
    heif_context_free(ctx);

    return metadata.HasHeifMetadata() || metadata.HasJpegMetadata();
}

bool ExtractMetadataFromPngFile(
    const std::wstring& path,
    ImageMetadata& metadata
) {
    HANDLE h = CreateFileW(
        path.c_str(),
        GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        nullptr
    );

    if (h == INVALID_HANDLE_VALUE) {
        return false;
    }

    static const uint8_t kPngSignature[] = {
        0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'
    };

    uint8_t sig[sizeof(kPngSignature)] = {};

    if (!ReadBytesFromHandle(h, sig, sizeof(sig)) ||
        std::memcmp(sig, kPngSignature, sizeof(kPngSignature)) != 0) {
        CloseHandle(h);
        return false;
    }

    for (;;) {
        unsigned char header[8] = {};

        if (!ReadExact(h, header, 8)) {
            break;
        }

        uint32_t length = ReadBE32At(header);
        const uint8_t* type = header + 4;
        bool readChunk =
            (std::memcmp(type, "eXIf", 4) == 0 && length > 0 && metadata.heifExif.empty()) ||
            (std::memcmp(type, "iTXt", 4) == 0 && length > 0 && metadata.heifXmp.empty());

        if (readChunk) {
            std::vector<uint8_t> chunk;

            if (!ReadVectorFromHandle(h, static_cast<size_t>(length), chunk)) {
                break;
            }

            if (std::memcmp(type, "eXIf", 4) == 0 && metadata.heifExif.empty()) {
                metadata.heifExif = chunk;
                MakeJpegExifPayload(metadata.heifExif, metadata.jpegExifPayload);
            }
            else if (std::memcmp(type, "iTXt", 4) == 0 && metadata.heifXmp.empty()) {
                static const char kXmpKeyword[] = "XML:com.adobe.xmp";
                size_t chunkSize = chunk.size();
                size_t keywordEnd = 0;

                while (keywordEnd < chunkSize && chunk[keywordEnd] != 0) {
                    ++keywordEnd;
                }

                if (keywordEnd < chunkSize && keywordEnd == sizeof(kXmpKeyword) - 1 &&
                    std::memcmp(chunk.data(), kXmpKeyword, sizeof(kXmpKeyword) - 1) == 0) {
                    size_t p = keywordEnd + 1;

                    if (p + 2 <= chunkSize && chunk[p] == 0) {
                        p += 2;

                        while (p < chunkSize && chunk[p] != 0) {
                            ++p;
                        }

                        if (p < chunkSize) {
                            ++p;

                            while (p < chunkSize && chunk[p] != 0) {
                                ++p;
                            }

                            if (p < chunkSize) {
                                ++p;

                                if (p < chunkSize) {
                                    metadata.heifXmp.assign(chunk.data() + p, chunk.data() + chunkSize);
                                    MakeJpegXmpPayload(metadata.heifXmp, metadata.jpegXmpPayload);
                                }
                            }
                        }
                    }
                }
            }
        }
        else if (!SkipBytesInHandle(h, static_cast<uint64_t>(length))) {
            break;
        }

        if (!SkipBytesInHandle(h, 4)) {
            break;
        }

        if (std::memcmp(type, "IEND", 4) == 0 ||
            (!metadata.heifExif.empty() && !metadata.heifXmp.empty())) {
            break;
        }
    }

    CloseHandle(h);
    return metadata.HasHeifMetadata() || metadata.HasJpegMetadata();
}

bool ExtractPortableMetadata(
    const std::wstring& path,
    ImageMetadata& metadata
) {
    metadata = ImageMetadata();

    std::wstring ext = GetExtLower(path);

    if (ext == L".jpg" || ext == L".jpeg") {
        return ExtractMetadataFromJpegFile(path, metadata);
    }

    if (ext == L".heic" || ext == L".heif") {
        return ExtractMetadataFromHeifFile(path, metadata);
    }

    if (ext == L".png") {
        return ExtractMetadataFromPngFile(path, metadata);
    }

    return false;
}

bool IsJpegApp1MetadataPayload(const uint8_t* payload, size_t payloadSize) {
    static const uint8_t kExifPrefix[] = { 'E', 'x', 'i', 'f', 0, 0 };
    static const char kXmpPrefix[] = "http://ns.adobe.com/xap/1.0/";

    return
        StartsWithBytes(payload, payloadSize, kExifPrefix, sizeof(kExifPrefix)) ||
        StartsWithBytes(payload, payloadSize, kXmpPrefix, sizeof(kXmpPrefix));
}

void AppendJpegApp1Segment(
    std::vector<uint8_t>& out,
    const std::vector<uint8_t>& payload
) {
    if (payload.empty() || payload.size() > 65533u) {
        return;
    }

    uint16_t length = static_cast<uint16_t>(payload.size() + 2);

    out.push_back(0xFF);
    out.push_back(0xE1);
    out.push_back(static_cast<uint8_t>((length >> 8) & 0xFF));
    out.push_back(static_cast<uint8_t>(length & 0xFF));
    out.insert(out.end(), payload.begin(), payload.end());
}

bool HasInsertableJpegMetadata(const ImageMetadata& metadata) {
    return
        (!metadata.jpegExifPayload.empty() && metadata.jpegExifPayload.size() <= 65533u) ||
        (!metadata.jpegXmpPayload.empty() && metadata.jpegXmpPayload.size() <= 65533u);
}

bool WriteBytesToHandle(HANDLE h, const void* buffer, size_t bytes) {
    const uint8_t* p = static_cast<const uint8_t*>(buffer);
    size_t remaining = bytes;

    while (remaining > 0) {
        DWORD chunk = remaining > 0x40000000u ? 0x40000000u : static_cast<DWORD>(remaining);
        DWORD written = 0;

        if (!WriteFile(h, p, chunk, &written, nullptr) || written != chunk) {
            return false;
        }

        p += written;
        remaining -= written;
    }

    return true;
}

bool CopyRemainingBytes(HANDLE source, HANDLE dest) {
    std::vector<uint8_t> buffer;

    try {
        buffer.resize(1024 * 1024);
    }
    catch (...) {
        return false;
    }

    for (;;) {
        DWORD got = 0;

        if (!ReadFile(source, buffer.data(), static_cast<DWORD>(buffer.size()), &got, nullptr)) {
            return false;
        }

        if (got == 0) {
            return true;
        }

        if (!WriteBytesToHandle(dest, buffer.data(), got)) {
            return false;
        }
    }
}

bool WriteJpegApp1SegmentToHandle(
    HANDLE h,
    const std::vector<uint8_t>& payload
) {
    if (payload.empty() || payload.size() > 65533u) {
        return true;
    }

    uint16_t length = static_cast<uint16_t>(payload.size() + 2);
    uint8_t header[4] = {
        0xFF,
        0xE1,
        static_cast<uint8_t>((length >> 8) & 0xFF),
        static_cast<uint8_t>(length & 0xFF)
    };

    return
        WriteBytesToHandle(h, header, sizeof(header)) &&
        WriteBytesToHandle(h, payload.data(), payload.size());
}

bool WriteJpegMetadataSegmentsToHandle(
    HANDLE h,
    const ImageMetadata& metadata
) {
    return
        WriteJpegApp1SegmentToHandle(h, metadata.jpegExifPayload) &&
        WriteJpegApp1SegmentToHandle(h, metadata.jpegXmpPayload);
}

bool RestoreJpegMetadataIfPresent(
    const std::wstring& outputPath,
    const ImageMetadata& metadata
) {
    if (!HasInsertableJpegMetadata(metadata)) {
        return true;
    }

    HANDLE in = CreateFileW(
        outputPath.c_str(),
        GENERIC_READ,
        FILE_SHARE_READ,
        nullptr,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        nullptr
    );

    if (in == INVALID_HANDLE_VALUE) {
        return false;
    }

    std::wstring tempPath = outputPath;
    tempPath += L".meta.";
    tempPath += std::to_wstring(GetCurrentProcessId());
    tempPath += L".";
    tempPath += std::to_wstring(GetCurrentThreadId());
    tempPath += L".tmp";

    HANDLE out = CreateFileW(
        tempPath.c_str(),
        GENERIC_WRITE,
        0,
        nullptr,
        CREATE_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        nullptr
    );

    if (out == INVALID_HANDLE_VALUE) {
        CloseHandle(in);
        return false;
    }

    bool ok = true;
    bool inserted = false;
    unsigned char soi[2] = {};

    if (!ReadExact(in, soi, 2) || soi[0] != 0xFF || soi[1] != 0xD8 ||
        !WriteBytesToHandle(out, soi, 2)) {
        ok = false;
    }

    while (ok) {
        unsigned char b = 0;

        if (!ReadExact(in, &b, 1)) {
            if (!inserted) {
                ok = WriteJpegMetadataSegmentsToHandle(out, metadata);
                inserted = true;
            }
            break;
        }

        if (b != 0xFF) {
            if (!inserted) {
                ok = WriteJpegMetadataSegmentsToHandle(out, metadata);
                inserted = true;
            }

            if (ok) {
                ok = WriteBytesToHandle(out, &b, 1) && CopyRemainingBytes(in, out);
            }
            break;
        }

        bool haveMarker = false;

        do {
            if (!ReadExact(in, &b, 1)) {
                if (!inserted) {
                    ok = WriteJpegMetadataSegmentsToHandle(out, metadata);
                    inserted = true;
                }
                break;
            }

            if (b != 0xFF) {
                haveMarker = true;
                break;
            }
        } while (true);

        if (!ok || !haveMarker) {
            break;
        }

        uint8_t marker = b;

        if (marker == 0xDA || marker == 0xD9) {
            if (!inserted) {
                ok = WriteJpegMetadataSegmentsToHandle(out, metadata);
                inserted = true;
            }

            uint8_t markerBytes[2] = { 0xFF, marker };

            if (ok) {
                ok = WriteBytesToHandle(out, markerBytes, sizeof(markerBytes)) &&
                    CopyRemainingBytes(in, out);
            }
            break;
        }

        if (marker == 0x01 || (marker >= 0xD0 && marker <= 0xD7)) {
            uint8_t markerBytes[2] = { 0xFF, marker };
            ok = WriteBytesToHandle(out, markerBytes, sizeof(markerBytes));
            continue;
        }

        unsigned char lenBuf[2] = {};

        if (!ReadExact(in, lenBuf, 2)) {
            if (!inserted) {
                ok = WriteJpegMetadataSegmentsToHandle(out, metadata);
                inserted = true;
            }
            break;
        }

        uint16_t segmentLength = ReadBE16At(lenBuf);

        if (segmentLength < 2) {
            if (!inserted) {
                ok = WriteJpegMetadataSegmentsToHandle(out, metadata);
                inserted = true;
            }

            uint8_t markerBytes[2] = { 0xFF, marker };

            if (ok) {
                ok = WriteBytesToHandle(out, markerBytes, sizeof(markerBytes)) &&
                    WriteBytesToHandle(out, lenBuf, sizeof(lenBuf)) &&
                    CopyRemainingBytes(in, out);
            }
            break;
        }

        std::vector<uint8_t> payload;
        size_t payloadSize = static_cast<size_t>(segmentLength) - 2;

        if (!ReadVectorFromHandle(in, payloadSize, payload)) {
            if (!inserted) {
                ok = WriteJpegMetadataSegmentsToHandle(out, metadata);
                inserted = true;
            }
            break;
        }

        bool skip = marker == 0xE1 && IsJpegApp1MetadataPayload(payload.data(), payload.size());

        if (!inserted && marker != 0xE0) {
            ok = WriteJpegMetadataSegmentsToHandle(out, metadata);
            inserted = true;
        }

        if (!ok) {
            break;
        }

        if (!skip) {
            uint8_t markerBytes[2] = { 0xFF, marker };
            ok =
                WriteBytesToHandle(out, markerBytes, sizeof(markerBytes)) &&
                WriteBytesToHandle(out, lenBuf, sizeof(lenBuf)) &&
                WriteBytesToHandle(out, payload.data(), payload.size());
        }
    }

    CloseHandle(out);
    CloseHandle(in);

    if (!ok) {
        DeleteFileW(tempPath.c_str());
        return false;
    }

    if (!MoveFileExW(tempPath.c_str(), outputPath.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        DeleteFileW(tempPath.c_str());
        return false;
    }

    return true;
}

HRESULT SetFrameProperties(
    IWICBitmapFrameDecode* frameDecode,
    IWICBitmapFrameEncode* frameEncode,
    WICPixelFormatGUID* actualPixelFormat
) {
    UINT width = 0;
    UINT height = 0;

    HRESULT hr = frameDecode->GetSize(&width, &height);

    if (FAILED(hr)) return hr;

    hr = frameEncode->SetSize(width, height);

    if (FAILED(hr)) return hr;

    double dpiX = 96.0;
    double dpiY = 96.0;

    if (SUCCEEDED(frameDecode->GetResolution(&dpiX, &dpiY))) {
        frameEncode->SetResolution(dpiX, dpiY);
    }

    WICPixelFormatGUID requested = GUID_WICPixelFormat24bppBGR;

    hr = frameEncode->SetPixelFormat(&requested);

    if (FAILED(hr)) return hr;

    *actualPixelFormat = requested;
    return S_OK;
}

bool HeifErrorOk(const struct heif_error& e) {
    return e.code == heif_error_Ok;
}

const char* X265PresetFromQuality(int q) {
    if (q <= 18) return "ultrafast";
    if (q <= 30) return "superfast";
    if (q <= 45) return "veryfast";
    if (q <= 60) return "faster";
    if (q <= 75) return "fast";
    if (q <= 88) return "medium";
    return "slow";
}

int NormalizeX265ThreadLimit(int n) {
    if (n < 1) n = 1;
    if (n > 64) n = 64;
    return n;
}

bool SetHeifEncoderStringParameter(
    struct heif_encoder* encoder,
    const char* name,
    const char* value
) {
    if (!encoder || !name || !value) {
        return false;
    }

    struct heif_error err = heif_encoder_set_parameter_string(encoder, name, value);
    return HeifErrorOk(err);
}

bool SetX265StringParameter(
    struct heif_encoder* encoder,
    const char* name,
    const char* value
) {
    std::string prefixedName = "x265:";
    prefixedName += name;

    if (SetHeifEncoderStringParameter(encoder, prefixedName.c_str(), value)) {
        return true;
    }

    return SetHeifEncoderStringParameter(encoder, name, value);
}

bool ApplyX265SettingsFromQuality(
    struct heif_encoder* encoder,
    int q,
    int x265ThreadLimit,
    bool optimalSize
) {
    if (!encoder) return false;

    if (!SetHeifEncoderStringParameter(
        encoder,
        "preset",
        optimalSize ? "slow" : X265PresetFromQuality(q)
    )) {
        return false;
    }

    x265ThreadLimit = NormalizeX265ThreadLimit(x265ThreadLimit);

    if (!SetX265StringParameter(encoder, "frame-threads", "1")) {
        return false;
    }

    if (x265ThreadLimit <= 1) {
        if (!SetX265StringParameter(encoder, "pools", "none")) {
            return false;
        }
    }
    else {
        std::string poolThreads = std::to_string(x265ThreadLimit);

        if (!SetX265StringParameter(encoder, "pools", poolThreads.c_str())) {
            return false;
        }
    }

    const char* rd = "4";
    const char* subme = "4";
    const char* ref = "4";

    if (q <= 25) {
        rd = "1";
        subme = "1";
        ref = "1";
    }
    else if (q <= 50) {
        rd = "2";
        subme = "2";
        ref = "2";
    }
    else if (q <= 75) {
        rd = "3";
        subme = "3";
        ref = "3";
    }

    return
        SetX265StringParameter(encoder, "rd", rd) &&
        SetX265StringParameter(encoder, "subme", subme) &&
        SetX265StringParameter(encoder, "ref", ref);
}


double IccS15Fixed16ToDouble(uint32_t raw) {
    return static_cast<double>(static_cast<int32_t>(raw)) / 65536.0;
}

bool IccGetTagData(
    const std::vector<uint8_t>& icc,
    const char signature[4],
    const uint8_t** data,
    size_t* size
) {
    if (data) {
        *data = nullptr;
    }

    if (size) {
        *size = 0;
    }

    if (!signature || !data || !size || icc.size() < 132) {
        return false;
    }

    uint32_t tagCount = ReadBE32At(icc.data() + 128);
    size_t tableOffset = 132;
    size_t recordSize = 12;

    if (tagCount > (icc.size() - tableOffset) / recordSize) {
        return false;
    }

    for (uint32_t i = 0; i < tagCount; ++i) {
        const uint8_t* record = icc.data() + tableOffset + static_cast<size_t>(i) * recordSize;

        if (std::memcmp(record, signature, 4) != 0) {
            continue;
        }

        uint32_t offset = ReadBE32At(record + 4);
        uint32_t bytes = ReadBE32At(record + 8);

        if (offset > icc.size() || bytes > icc.size() - offset) {
            return false;
        }

        *data = icc.data() + offset;
        *size = bytes;
        return true;
    }

    return false;
}

bool IccReadXyzTag(
    const std::vector<uint8_t>& icc,
    const char signature[4],
    double& x,
    double& y,
    double& z
) {
    x = 0.0;
    y = 0.0;
    z = 0.0;

    const uint8_t* data = nullptr;
    size_t size = 0;

    if (!IccGetTagData(icc, signature, &data, &size) || !data || size < 20) {
        return false;
    }

    if (std::memcmp(data, "XYZ ", 4) != 0) {
        return false;
    }

    x = IccS15Fixed16ToDouble(ReadBE32At(data + 8));
    y = IccS15Fixed16ToDouble(ReadBE32At(data + 12));
    z = IccS15Fixed16ToDouble(ReadBE32At(data + 16));
    return true;
}

bool NearlyEqualDouble(double a, double b, double tolerance) {
    double d = a - b;
    if (d < 0.0) {
        d = -d;
    }

    return d <= tolerance;
}


struct RgbChromaticities {
    double rx = 0.0;
    double ry = 0.0;
    double gx = 0.0;
    double gy = 0.0;
    double bx = 0.0;
    double by = 0.0;
};

bool XyzToXy(double x, double y, double z, double& outX, double& outY) {
    outX = 0.0;
    outY = 0.0;

    double sum = x + y + z;

    if (sum <= 0.0) {
        return false;
    }

    outX = x / sum;
    outY = y / sum;
    return true;
}

bool IccReadRgbChromaticities(
    const std::vector<uint8_t>& icc,
    RgbChromaticities& c
) {
    c = RgbChromaticities();

    double rx = 0.0;
    double ry = 0.0;
    double rz = 0.0;
    double gx = 0.0;
    double gy = 0.0;
    double gz = 0.0;
    double bx = 0.0;
    double by = 0.0;
    double bz = 0.0;

    if (!IccReadXyzTag(icc, "rXYZ", rx, ry, rz) ||
        !IccReadXyzTag(icc, "gXYZ", gx, gy, gz) ||
        !IccReadXyzTag(icc, "bXYZ", bx, by, bz)) {
        return false;
    }

    return
        XyzToXy(rx, ry, rz, c.rx, c.ry) &&
        XyzToXy(gx, gy, gz, c.gx, c.gy) &&
        XyzToXy(bx, by, bz, c.bx, c.by);
}

bool ChromaticityPairNear(
    double ax,
    double ay,
    double bx,
    double by,
    double tolerance
) {
    return NearlyEqualDouble(ax, bx, tolerance) && NearlyEqualDouble(ay, by, tolerance);
}

bool RgbChromaticitiesNear(
    const RgbChromaticities& c,
    double rx,
    double ry,
    double gx,
    double gy,
    double bx,
    double by,
    double tolerance
) {
    return
        ChromaticityPairNear(c.rx, c.ry, rx, ry, tolerance) &&
        ChromaticityPairNear(c.gx, c.gy, gx, gy, tolerance) &&
        ChromaticityPairNear(c.bx, c.by, bx, by, tolerance);
}

bool MatchRgbChromaticitiesToNclxPrimaries(
    const RgbChromaticities& c,
    enum heif_color_primaries& primaries
) {
    const double tolerance = 0.01;

    if (RgbChromaticitiesNear(c, 0.680, 0.320, 0.265, 0.690, 0.150, 0.060, tolerance)) {
        primaries = static_cast<enum heif_color_primaries>(12);  // SMPTE EG 432-1 / Display P3
        return true;
    }

    if (RgbChromaticitiesNear(c, 0.640, 0.330, 0.300, 0.600, 0.150, 0.060, tolerance)) {
        primaries = static_cast<enum heif_color_primaries>(1);   // BT.709 / sRGB
        return true;
    }

    if (RgbChromaticitiesNear(c, 0.708, 0.292, 0.170, 0.797, 0.131, 0.046, tolerance)) {
        primaries = static_cast<enum heif_color_primaries>(9);   // BT.2020
        return true;
    }

    return false;
}

struct HeifNclxSpec {
    enum heif_color_primaries colorPrimaries;
    enum heif_transfer_characteristics transferCharacteristics;
    enum heif_matrix_coefficients matrixCoefficients;
    uint8_t fullRangeFlag;
};

HeifNclxSpec MakeFallbackHeifNclxSpec() {
    HeifNclxSpec spec = {};
    spec.colorPrimaries = static_cast<enum heif_color_primaries>(1);
    spec.transferCharacteristics = static_cast<enum heif_transfer_characteristics>(13);
    spec.matrixCoefficients = static_cast<enum heif_matrix_coefficients>(1);
    spec.fullRangeFlag = 1;
    return spec;
}

enum heif_matrix_coefficients SelectYcbcrMatrixForOutput(
    enum heif_color_primaries primaries,
    enum heif_matrix_coefficients sourceMatrix
) {
    int sourceMatrixValue = static_cast<int>(sourceMatrix);

    if (sourceMatrixValue != 0 && sourceMatrixValue != 2) {
        return sourceMatrix;
    }

    int primariesValue = static_cast<int>(primaries);

    if (primariesValue == 9) {
        return static_cast<enum heif_matrix_coefficients>(9);
    }

    return static_cast<enum heif_matrix_coefficients>(1);
}

bool ExtractPngMetadataAndCicpSpec(
    const std::wstring& path,
    ImageMetadata& metadata,
    HeifNclxSpec& spec,
    bool& hasCicp
) {
    metadata = ImageMetadata();
    spec = HeifNclxSpec();
    hasCicp = false;

    if (GetExtLower(path) != L".png") {
        return false;
    }

    HANDLE h = CreateFileW(
        path.c_str(),
        GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        nullptr
    );

    if (h == INVALID_HANDLE_VALUE) {
        return false;
    }

    static const uint8_t kPngSignature[] = {
        0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'
    };

    uint8_t sig[sizeof(kPngSignature)] = {};

    if (!ReadBytesFromHandle(h, sig, sizeof(sig)) ||
        std::memcmp(sig, kPngSignature, sizeof(kPngSignature)) != 0) {
        CloseHandle(h);
        return false;
    }

    for (;;) {
        unsigned char header[8] = {};

        if (!ReadExact(h, header, 8)) {
            break;
        }

        uint32_t length = ReadBE32At(header);
        const uint8_t* type = header + 4;
        bool isCicp = std::memcmp(type, "cICP", 4) == 0;
        bool isExif = std::memcmp(type, "eXIf", 4) == 0;
        bool isItxt = std::memcmp(type, "iTXt", 4) == 0;
        bool readChunk =
            (isCicp && length >= 4 && !hasCicp) ||
            (isExif && length > 0 && metadata.heifExif.empty()) ||
            (isItxt && length > 0 && metadata.heifXmp.empty());

        if (readChunk) {
            std::vector<uint8_t> chunk;

            if (!ReadVectorFromHandle(h, static_cast<size_t>(length), chunk)) {
                break;
            }

            if (isCicp && chunk.size() >= 4 && !hasCicp) {
                spec.colorPrimaries = static_cast<enum heif_color_primaries>(chunk[0]);
                spec.transferCharacteristics = static_cast<enum heif_transfer_characteristics>(chunk[1]);
                spec.matrixCoefficients = SelectYcbcrMatrixForOutput(
                    spec.colorPrimaries,
                    static_cast<enum heif_matrix_coefficients>(chunk[2])
                );
                spec.fullRangeFlag = chunk[3] ? 1 : 0;
                hasCicp = true;
            }
            else if (isExif && metadata.heifExif.empty()) {
                metadata.heifExif = chunk;
                MakeJpegExifPayload(metadata.heifExif, metadata.jpegExifPayload);
            }
            else if (isItxt && metadata.heifXmp.empty()) {
                static const char kXmpKeyword[] = "XML:com.adobe.xmp";
                size_t chunkSize = chunk.size();
                size_t keywordEnd = 0;

                while (keywordEnd < chunkSize && chunk[keywordEnd] != 0) {
                    ++keywordEnd;
                }

                if (keywordEnd < chunkSize && keywordEnd == sizeof(kXmpKeyword) - 1 &&
                    std::memcmp(chunk.data(), kXmpKeyword, sizeof(kXmpKeyword) - 1) == 0) {
                    size_t p = keywordEnd + 1;

                    if (p + 2 <= chunkSize && chunk[p] == 0) {
                        p += 2;

                        while (p < chunkSize && chunk[p] != 0) {
                            ++p;
                        }

                        if (p < chunkSize) {
                            ++p;

                            while (p < chunkSize && chunk[p] != 0) {
                                ++p;
                            }

                            if (p < chunkSize) {
                                ++p;

                                if (p < chunkSize) {
                                    metadata.heifXmp.assign(chunk.data() + p, chunk.data() + chunkSize);
                                    MakeJpegXmpPayload(metadata.heifXmp, metadata.jpegXmpPayload);
                                }
                            }
                        }
                    }
                }
            }
        }
        else if (!SkipBytesInHandle(h, static_cast<uint64_t>(length))) {
            break;
        }

        if (!SkipBytesInHandle(h, 4)) {
            break;
        }

        if (std::memcmp(type, "IEND", 4) == 0 ||
            (hasCicp && !metadata.heifExif.empty() && !metadata.heifXmp.empty())) {
            break;
        }
    }

    CloseHandle(h);
    return hasCicp || metadata.HasHeifMetadata() || metadata.HasJpegMetadata();
}


bool MakeHeifNclxSpecFromIcc(
    const std::vector<uint8_t>& icc,
    HeifNclxSpec& spec
) {
    spec = HeifNclxSpec();

    if (icc.empty()) {
        return false;
    }

    RgbChromaticities chroma;

    if (!IccReadRgbChromaticities(icc, chroma) ||
        !MatchRgbChromaticitiesToNclxPrimaries(chroma, spec.colorPrimaries)) {
        return false;
    }

    spec.transferCharacteristics = static_cast<enum heif_transfer_characteristics>(13);
    spec.matrixCoefficients = SelectYcbcrMatrixForOutput(
        spec.colorPrimaries,
        static_cast<enum heif_matrix_coefficients>(0)
    );
    spec.fullRangeFlag = 1;
    return true;
}


bool ExtractHeifMetadataAndNclxSpec(
    const std::wstring& path,
    ImageMetadata& metadata,
    HeifNclxSpec& spec,
    bool& hasNclx
) {
    metadata = ImageMetadata();
    spec = HeifNclxSpec();
    hasNclx = false;

    std::wstring ext = GetExtLower(path);

    if (ext != L".heic" && ext != L".heif") {
        return false;
    }

    std::vector<uint8_t> file;

    if (!ReadWholeFileBytes(path, file) || file.empty()) {
        return false;
    }

    struct heif_context* ctx = heif_context_alloc();

    if (!ctx) {
        return false;
    }

    struct heif_error err = heif_context_read_from_memory_without_copy(
        ctx,
        file.data(),
        file.size(),
        nullptr
    );

    if (err.code != heif_error_Ok) {
        heif_context_free(ctx);
        return false;
    }

    struct heif_image_handle* handle = nullptr;
    err = heif_context_get_primary_image_handle(ctx, &handle);

    if (err.code != heif_error_Ok || !handle) {
        heif_context_free(ctx);
        return false;
    }

#if LIBHEIF_HAVE_VERSION(1, 4, 0)
    struct heif_color_profile_nclx* sourceNclx = nullptr;
    err = heif_image_handle_get_nclx_color_profile(handle, &sourceNclx);

    if (err.code == heif_error_Ok && sourceNclx) {
        spec.colorPrimaries = sourceNclx->color_primaries;
        spec.transferCharacteristics = sourceNclx->transfer_characteristics;
        spec.matrixCoefficients = SelectYcbcrMatrixForOutput(
            spec.colorPrimaries,
            sourceNclx->matrix_coefficients
        );
        spec.fullRangeFlag = sourceNclx->full_range_flag ? 1 : 0;
        hasNclx = true;
        heif_nclx_color_profile_free(sourceNclx);
    }
#endif

    int count = heif_image_handle_get_number_of_metadata_blocks(handle, nullptr);

    if (count > 0) {
        std::vector<heif_item_id> ids(static_cast<size_t>(count));
        int actual = heif_image_handle_get_list_of_metadata_block_IDs(
            handle,
            nullptr,
            ids.data(),
            count
        );

        for (int i = 0; i < actual; ++i) {
            const char* type = heif_image_handle_get_metadata_type(handle, ids[i]);
            const char* contentType = heif_image_handle_get_metadata_content_type(handle, ids[i]);
            size_t size = heif_image_handle_get_metadata_size(handle, ids[i]);

            if (!type || size == 0 || size > static_cast<size_t>(INT_MAX)) {
                continue;
            }

            std::vector<uint8_t> raw(size);
            err = heif_image_handle_get_metadata(handle, ids[i], raw.data());

            if (err.code != heif_error_Ok) {
                continue;
            }

            if (std::strcmp(type, "Exif") == 0) {
                std::vector<uint8_t> tiff;

                if (metadata.heifExif.empty() && ExtractTiffFromHeifExif(raw, tiff)) {
                    metadata.heifExif = tiff;
                    MakeJpegExifPayload(tiff, metadata.jpegExifPayload);
                }
            }
            else if (contentType && std::strcmp(contentType, "application/rdf+xml") == 0) {
                if (metadata.heifXmp.empty()) {
                    metadata.heifXmp = raw;
                    MakeJpegXmpPayload(raw, metadata.jpegXmpPayload);
                }
            }
        }
    }

    heif_image_handle_release(handle);
    heif_context_free(ctx);

    return hasNclx || metadata.HasHeifMetadata() || metadata.HasJpegMetadata();
}

struct SourceImageInfo {
    ImageMetadata metadata;
    HeifNclxSpec nclxSpec;
    bool hasNclxSpec = false;
    std::vector<uint8_t> icc;
};

void ExtractSourceImageInfo(
    IWICImagingFactory* factory,
    IWICBitmapFrameDecode* frame,
    const std::wstring& inputPath,
    SourceImageInfo& info
) {
    info = SourceImageInfo();

    if (factory && frame) {
        ExtractIccProfile(factory, frame, info.icc);
    }

    std::wstring ext = GetExtLower(inputPath);

    if (ext == L".png") {
        bool hasPngCicp = false;
        ExtractPngMetadataAndCicpSpec(inputPath, info.metadata, info.nclxSpec, hasPngCicp);
        info.hasNclxSpec = hasPngCicp;
    }
    else if (ext == L".heic" || ext == L".heif") {
        bool hasHeifNclx = false;
        ExtractHeifMetadataAndNclxSpec(inputPath, info.metadata, info.nclxSpec, hasHeifNclx);
        info.hasNclxSpec = hasHeifNclx;
    }
    else {
        ExtractPortableMetadata(inputPath, info.metadata);
    }

    if (!info.hasNclxSpec && MakeHeifNclxSpecFromIcc(info.icc, info.nclxSpec)) {
        info.hasNclxSpec = true;
    }

    if (!info.hasNclxSpec) {
        info.nclxSpec = MakeFallbackHeifNclxSpec();
        info.hasNclxSpec = true;
    }
}

struct heif_error CreateHeifNclxColorProfile(
    const HeifNclxSpec& spec,
    struct heif_color_profile_nclx** outProfile
) {
    if (outProfile) {
        *outProfile = nullptr;
    }

    if (!outProfile) {
        struct heif_error e = {
            heif_error_Encoding_error,
            heif_suberror_Unspecified,
            "invalid NCLX output pointer"
        };
        return e;
    }

    struct heif_color_profile_nclx* nclx = heif_nclx_color_profile_alloc();

    if (!nclx) {
        struct heif_error e = {
            heif_error_Memory_allocation_error,
            heif_suberror_Unspecified,
            "heif_nclx_color_profile_alloc failed"
        };
        return e;
    }

    nclx->version = 1;
    nclx->color_primaries = spec.colorPrimaries;
    nclx->transfer_characteristics = spec.transferCharacteristics;
    nclx->matrix_coefficients = spec.matrixCoefficients;
    nclx->full_range_flag = spec.fullRangeFlag;

    *outProfile = nclx;

    struct heif_error ok = {
        heif_error_Ok,
        heif_suberror_Unspecified,
        ""
    };
    return ok;
}

bool ApplyX265ColorDescriptionFromNclx(
    struct heif_encoder* encoder,
    const struct heif_color_profile_nclx* nclx
) {
    if (!encoder || !nclx) {
        return false;
    }

    std::string colorPrimaries = std::to_string(static_cast<int>(nclx->color_primaries));
    std::string transfer = std::to_string(static_cast<int>(nclx->transfer_characteristics));
    std::string matrix = std::to_string(static_cast<int>(nclx->matrix_coefficients));

    return
        SetX265StringParameter(encoder, "colorprim", colorPrimaries.c_str()) &&
        SetX265StringParameter(encoder, "transfer", transfer.c_str()) &&
        SetX265StringParameter(encoder, "colormatrix", matrix.c_str()) &&
        SetX265StringParameter(encoder, "range", nclx->full_range_flag ? "full" : "limited");
}



uint32_t ReadBE32FromVector(const std::vector<uint8_t>& data, size_t pos) {
    if (pos + 4 > data.size()) {
        return 0;
    }

    return
        (static_cast<uint32_t>(data[pos]) << 24) |
        (static_cast<uint32_t>(data[pos + 1]) << 16) |
        (static_cast<uint32_t>(data[pos + 2]) << 8) |
        static_cast<uint32_t>(data[pos + 3]);
}

uint64_t ReadBEIntegerFromVector(const std::vector<uint8_t>& data, size_t pos, int bytes) {
    if (bytes <= 0) {
        return 0;
    }

    if (bytes > 8 || pos + static_cast<size_t>(bytes) > data.size()) {
        return 0;
    }

    uint64_t v = 0;

    for (int i = 0; i < bytes; ++i) {
        v = (v << 8) | data[pos + static_cast<size_t>(i)];
    }

    return v;
}

void WriteBE32ToVector(std::vector<uint8_t>& data, size_t pos, uint32_t value) {
    if (pos + 4 > data.size()) {
        return;
    }

    data[pos] = static_cast<uint8_t>((value >> 24) & 0xff);
    data[pos + 1] = static_cast<uint8_t>((value >> 16) & 0xff);
    data[pos + 2] = static_cast<uint8_t>((value >> 8) & 0xff);
    data[pos + 3] = static_cast<uint8_t>(value & 0xff);
}

void WriteBEIntegerToVector(std::vector<uint8_t>& data, size_t pos, int bytes, uint64_t value) {
    if (bytes <= 0 || bytes > 8 || pos + static_cast<size_t>(bytes) > data.size()) {
        return;
    }

    for (int i = bytes - 1; i >= 0; --i) {
        data[pos + static_cast<size_t>(i)] = static_cast<uint8_t>(value & 0xff);
        value >>= 8;
    }
}

bool BoxTypeEquals(const std::vector<uint8_t>& data, size_t boxStart, const char type[4]) {
    return
        boxStart + 8 <= data.size() &&
        data[boxStart + 4] == static_cast<uint8_t>(type[0]) &&
        data[boxStart + 5] == static_cast<uint8_t>(type[1]) &&
        data[boxStart + 6] == static_cast<uint8_t>(type[2]) &&
        data[boxStart + 7] == static_cast<uint8_t>(type[3]);
}

bool FindChildBox(
    const std::vector<uint8_t>& data,
    size_t rangeStart,
    size_t rangeEnd,
    const char type[4],
    size_t& boxStart,
    size_t& boxEnd
) {
    boxStart = 0;
    boxEnd = 0;

    size_t pos = rangeStart;

    while (pos + 8 <= rangeEnd && pos + 8 <= data.size()) {
        uint32_t size32 = ReadBE32FromVector(data, pos);

        if (size32 < 8) {
            break;
        }

        size_t end = pos + static_cast<size_t>(size32);

        if (end <= pos || end > rangeEnd || end > data.size()) {
            break;
        }

        if (BoxTypeEquals(data, pos, type)) {
            boxStart = pos;
            boxEnd = end;
            return true;
        }

        pos = end;
    }

    return false;
}

bool AddToBoxSize32(std::vector<uint8_t>& data, size_t boxStart, uint32_t delta) {
    if (boxStart + 8 > data.size()) {
        return false;
    }

    uint32_t size32 = ReadBE32FromVector(data, boxStart);

    if (size32 < 8 || size32 > 0xffffffffu - delta) {
        return false;
    }

    WriteBE32ToVector(data, boxStart, size32 + delta);
    return true;
}

bool PatchIlocOffsetsForInsertedBytes(
    std::vector<uint8_t>& data,
    size_t ilocStart,
    size_t ilocEnd,
    size_t insertionPoint,
    uint64_t delta
) {
    if (ilocStart + 16 > data.size() || ilocEnd > data.size() || ilocStart + 12 > ilocEnd) {
        return false;
    }

    size_t p = ilocStart + 8;
    uint8_t version = data[p];
    p += 4;

    if (p >= ilocEnd) {
        return false;
    }

    uint8_t sizeByte = data[p++];
    int offsetSize = (sizeByte >> 4) & 0x0f;
    int lengthSize = sizeByte & 0x0f;
    int baseOffsetSize = 0;
    int indexSize = 0;

    if (version == 1 || version == 2) {
        if (p >= ilocEnd) {
            return false;
        }

        uint8_t sizeByte2 = data[p++];
        baseOffsetSize = (sizeByte2 >> 4) & 0x0f;
        indexSize = sizeByte2 & 0x0f;
    }
    else if (version == 0) {
        if (p >= ilocEnd) {
            return false;
        }

        uint8_t sizeByte2 = data[p++];
        baseOffsetSize = (sizeByte2 >> 4) & 0x0f;
    }
    else {
        return true;
    }

    uint32_t itemCount = 0;

    if (version < 2) {
        if (p + 2 > ilocEnd) return false;
        itemCount = static_cast<uint32_t>(ReadBEIntegerFromVector(data, p, 2));
        p += 2;
    }
    else {
        if (p + 4 > ilocEnd) return false;
        itemCount = ReadBE32FromVector(data, p);
        p += 4;
    }

    for (uint32_t item = 0; item < itemCount; ++item) {
        if (version < 2) {
            if (p + 2 > ilocEnd) return false;
            p += 2;
        }
        else {
            if (p + 4 > ilocEnd) return false;
            p += 4;
        }

        uint16_t constructionMethod = 0;

        if (version == 1 || version == 2) {
            if (p + 2 > ilocEnd) return false;
            constructionMethod = static_cast<uint16_t>(ReadBEIntegerFromVector(data, p, 2) & 0x000f);
            p += 2;
        }

        if (p + 2 > ilocEnd) return false;
        p += 2;

        size_t baseOffsetPos = p;
        uint64_t baseOffset = ReadBEIntegerFromVector(data, p, baseOffsetSize);
        p += static_cast<size_t>(baseOffsetSize);

        if (p + 2 > ilocEnd) return false;
        uint32_t extentCount = static_cast<uint32_t>(ReadBEIntegerFromVector(data, p, 2));
        p += 2;

        bool baseOffsetAdjusted = false;

        if (constructionMethod == 0 && baseOffsetSize > 0 && baseOffset >= static_cast<uint64_t>(insertionPoint)) {
            WriteBEIntegerToVector(data, baseOffsetPos, baseOffsetSize, baseOffset + delta);
            baseOffsetAdjusted = true;
        }

        for (uint32_t extent = 0; extent < extentCount; ++extent) {
            if ((version == 1 || version == 2) && indexSize > 0) {
                if (p + static_cast<size_t>(indexSize) > ilocEnd) return false;
                p += static_cast<size_t>(indexSize);
            }

            size_t extentOffsetPos = p;
            uint64_t extentOffset = ReadBEIntegerFromVector(data, p, offsetSize);
            p += static_cast<size_t>(offsetSize);

            if (p + static_cast<size_t>(lengthSize) > ilocEnd) return false;
            p += static_cast<size_t>(lengthSize);

            if (constructionMethod == 0 && !baseOffsetAdjusted && offsetSize > 0 &&
                extentOffset >= static_cast<uint64_t>(insertionPoint)) {
                WriteBEIntegerToVector(data, extentOffsetPos, offsetSize, extentOffset + delta);
            }
        }
    }

    return true;
}

bool PatchHeifPixiDepthToThreeChannels(std::vector<uint8_t>& fileBytes, std::wstring& detail) {
    detail.clear();

    size_t metaStart = 0;
    size_t metaEnd = 0;

    if (!FindChildBox(fileBytes, 0, fileBytes.size(), "meta", metaStart, metaEnd)) {
        detail = L"找不到 meta box";
        return false;
    }

    if (metaStart + 12 > metaEnd) {
        detail = L"meta box 过短";
        return false;
    }

    size_t metaChildrenStart = metaStart + 12;

    size_t ilocStart = 0;
    size_t ilocEnd = 0;
    bool hasIloc = FindChildBox(fileBytes, metaChildrenStart, metaEnd, "iloc", ilocStart, ilocEnd);

    size_t iprpStart = 0;
    size_t iprpEnd = 0;

    if (!FindChildBox(fileBytes, metaChildrenStart, metaEnd, "iprp", iprpStart, iprpEnd)) {
        detail = L"找不到 iprp box";
        return false;
    }

    size_t ipcoStart = 0;
    size_t ipcoEnd = 0;

    if (!FindChildBox(fileBytes, iprpStart + 8, iprpEnd, "ipco", ipcoStart, ipcoEnd)) {
        detail = L"找不到 ipco box";
        return false;
    }

    size_t pixiStart = 0;
    size_t pixiEnd = 0;

    if (!FindChildBox(fileBytes, ipcoStart + 8, ipcoEnd, "pixi", pixiStart, pixiEnd)) {
        detail = L"找不到 pixi box";
        return false;
    }

    uint32_t pixiSize = ReadBE32FromVector(fileBytes, pixiStart);

    if (pixiSize < 10 || pixiStart + pixiSize > fileBytes.size()) {
        detail = L"pixi box 尺寸异常";
        return false;
    }

    // HEIF 的 pixi 属性常见结构是 size/type 后直接跟 num_channels 和 bits_per_channel。
    // 部分实现会按 FullBox 风格多出 version/flags。这里同时兼容两种布局。
    size_t channelCountPos = pixiStart + 8;
    size_t firstDepthPos = pixiStart + 9;

    if (fileBytes[channelCountPos] != 1 && pixiSize >= 14 && pixiStart + 14 <= pixiEnd) {
        channelCountPos = pixiStart + 12;
        firstDepthPos = pixiStart + 13;
    }

    if (firstDepthPos >= pixiEnd) {
        detail = L"pixi box 内容过短";
        return false;
    }

    uint8_t channelCount = fileBytes[channelCountPos];
    uint8_t firstDepth = fileBytes[firstDepthPos];

    if (channelCount == 3) {
        detail = L"pixi 已经是 3 个通道";
        return true;
    }

    if (channelCount != 1 || firstDepth == 0) {
        detail = L"pixi 不是预期的单通道位深结构";
        return false;
    }

    const uint32_t delta = 2;
    size_t insertionPoint = firstDepthPos + 1;

    if (hasIloc && !PatchIlocOffsetsForInsertedBytes(fileBytes, ilocStart, ilocEnd, insertionPoint, delta)) {
        detail = L"更新 iloc 偏移失败";
        return false;
    }

    if (!AddToBoxSize32(fileBytes, pixiStart, delta) ||
        !AddToBoxSize32(fileBytes, ipcoStart, delta) ||
        !AddToBoxSize32(fileBytes, iprpStart, delta) ||
        !AddToBoxSize32(fileBytes, metaStart, delta)) {
        detail = L"更新 box 尺寸失败";
        return false;
    }

    fileBytes[channelCountPos] = 3;
    fileBytes.insert(fileBytes.begin() + static_cast<ptrdiff_t>(insertionPoint), 2, firstDepth);
    detail = L"已将 pixi 从 1x 位深修正为 3x 位深";
    return true;
}


struct HeifMemoryWriter {
    std::vector<uint8_t>* bytes = nullptr;
};

static struct heif_error MakeHeifWriterError(const char* message) {
    struct heif_error e = {
        heif_error_Encoding_error,
        heif_suberror_Unspecified,
        message ? message : "writer error"
    };
    return e;
}

static struct heif_error MakeHeifWriterOk() {
    struct heif_error ok = {
        heif_error_Ok,
        heif_suberror_Unspecified,
        ""
    };
    return ok;
}

static struct heif_error HeifMemoryWriteCallback(
    struct heif_context*,
    const void* data,
    size_t size,
    void* userdata
) {
    HeifMemoryWriter* state = reinterpret_cast<HeifMemoryWriter*>(userdata);

    if (!state || !state->bytes || (size > 0 && !data)) {
        return MakeHeifWriterError("invalid memory writer state");
    }

    if (size == 0) {
        return MakeHeifWriterOk();
    }

    const uint8_t* p = static_cast<const uint8_t*>(data);
    const size_t maxSize = static_cast<size_t>(-1);

    if (size > maxSize - state->bytes->size()) {
        return MakeHeifWriterError("memory writer size overflow");
    }

    try {
        state->bytes->insert(state->bytes->end(), p, p + size);
    }
    catch (...) {
        return MakeHeifWriterError("memory writer allocation failed");
    }

    return MakeHeifWriterOk();
}


int ConvertToHeicByLibheif(
    IWICImagingFactory* factory,
    const std::wstring& inputPath,
    const std::wstring& outputPath,
    float quality,
    HANDLE cancelEvent,
    bool skipMultiFrameCheck,
    int x265ThreadLimit,
    bool optimalSize
) {
    if (IsCancelRequested(cancelEvent)) {
        return 130;
    }

    ComPtr<IWICBitmapDecoder> decoder;
    std::wstring decoderDetail;
    HRESULT hr = CreateWicDecoderFromFileLenient(factory, inputPath, &decoder, &decoderDetail);

    if (FAILED(hr) || !decoder) {
        std::wstring detail = HResultToText(hr);

        if (!decoderDetail.empty()) {
            detail += L" | attempts=";
            detail += decoderDetail;
        }

        return DebugReturnFailure(L"创建 WIC 解码器", inputPath, outputPath, 102, detail);
    }

    if (!skipMultiFrameCheck && IsAnimatedOrMultiFrameForConvert(inputPath, decoder.Get())) {
        return DebugReturnFailure(L"检查动图或多帧", inputPath, outputPath, 112, L"输入文件是动图或多帧图片");
    }

    ComPtr<IWICBitmapFrameDecode> frameDecode;
    hr = decoder->GetFrame(0, &frameDecode);

    if (FAILED(hr)) return DebugReturnHResult(L"读取第 0 帧", inputPath, outputPath, 103, hr);

    UINT width = 0;
    UINT height = 0;
    hr = frameDecode->GetSize(&width, &height);

    if (FAILED(hr) || width == 0 || height == 0) {
        return DebugReturnHResult(L"读取图片尺寸", inputPath, outputPath, 113, hr);
    }

    if (IsCancelRequested(cancelEvent)) {
        return 130;
    }

    ComPtr<IWICFormatConverter> converter;
    hr = factory->CreateFormatConverter(&converter);

    if (FAILED(hr)) return DebugReturnHResult(L"WIC 像素转换或写入", inputPath, outputPath, 109, hr);

    hr = converter->Initialize(
        frameDecode.Get(),
        GUID_WICPixelFormat24bppRGB,
        WICBitmapDitherTypeNone,
        nullptr,
        0.0,
        WICBitmapPaletteTypeCustom
    );

    if (FAILED(hr)) return DebugReturnHResult(L"WIC 像素转换或写入", inputPath, outputPath, 109, hr);

    if (width > static_cast<UINT>(INT_MAX) || height > static_cast<UINT>(INT_MAX)) {
        return DebugReturnFailure(L"检查图片尺寸", inputPath, outputPath, 120, L"宽度或高度超过 INT_MAX");
    }

    const size_t maxSize = static_cast<size_t>(-1);

    if (static_cast<size_t>(width) > maxSize / 3u) {
        return DebugReturnFailure(L"计算像素行大小", inputPath, outputPath, 120, L"stride 溢出");
    }

    const size_t strideSize = static_cast<size_t>(width) * 3u;

    if (strideSize > static_cast<size_t>(UINT_MAX)) {
        return DebugReturnFailure(L"检查 WIC CopyPixels 参数", inputPath, outputPath, 120, L"stride 超过 UINT_MAX");
    }

    SourceImageInfo sourceInfo;
    ExtractSourceImageInfo(factory, frameDecode.Get(), inputPath, sourceInfo);

    ImageMetadata metadata = std::move(sourceInfo.metadata);
    HeifNclxSpec colorSpec = sourceInfo.nclxSpec;

    if (IsCancelRequested(cancelEvent)) {
        return 130;
    }

    struct heif_context* ctx = heif_context_alloc();

    if (!ctx) return DebugReturnFailure(L"创建 HEIF 上下文", inputPath, outputPath, 121, L"heif_context_alloc 返回空指针");

    struct heif_encoder* encoder = nullptr;
    struct heif_image* image = nullptr;

    struct heif_error err = heif_context_get_encoder_for_format(
        ctx,
        heif_compression_HEVC,
        &encoder
    );

    if (!HeifErrorOk(err) || !encoder) {
        heif_context_free(ctx);
        return DebugReturnHeif(L"获取 HEVC 编码器", inputPath, outputPath, 105, err);
    }

    int q = static_cast<int>(quality * 100.0f + 0.5f);

    if (q < 10) q = 10;
    if (q > 100) q = 100;

    if (!ApplyX265SettingsFromQuality(encoder, q, x265ThreadLimit, optimalSize)) {
        heif_encoder_release(encoder);
        heif_context_free(ctx);
        return DebugReturnFailure(L"设置 x265 参数", inputPath, outputPath, 108, L"ApplyX265SettingsFromQuality 返回 false");
    }

    err = heif_encoder_set_lossy_quality(encoder, q);

    if (!HeifErrorOk(err)) {
        heif_encoder_release(encoder);
        heif_context_free(ctx);
        return DebugReturnHeif(L"设置 HEIC 质量", inputPath, outputPath, 108, err);
    }

    err = heif_image_create(
        static_cast<int>(width),
        static_cast<int>(height),
        heif_colorspace_RGB,
        heif_chroma_interleaved_RGB,
        &image
    );

    if (!HeifErrorOk(err) || !image) {
        heif_encoder_release(encoder);
        heif_context_free(ctx);
        return DebugReturnHeif(L"创建 HEIF RGB 图像", inputPath, outputPath, 121, err);
    }

    err = heif_image_add_plane(
        image,
        heif_channel_interleaved,
        static_cast<int>(width),
        static_cast<int>(height),
        24
    );

    if (!HeifErrorOk(err)) {
        heif_image_release(image);
        heif_encoder_release(encoder);
        heif_context_free(ctx);
        return DebugReturnHeif(L"创建 HEIF RGB 图像平面", inputPath, outputPath, 121, err);
    }

    int heifStride = 0;
    uint8_t* dst = heif_image_get_plane(image, heif_channel_interleaved, &heifStride);

    if (!dst || heifStride <= 0 || static_cast<size_t>(heifStride) < strideSize) {
        heif_image_release(image);
        heif_encoder_release(encoder);
        heif_context_free(ctx);
        return DebugReturnFailure(L"获取 HEIF RGB 图像平面", inputPath, outputPath, 121, L"heif_image_get_plane 返回无效平面或 stride 不足");
    }

    const size_t heifStrideSize = static_cast<size_t>(heifStride);

    if (height != 0 && heifStrideSize > maxSize / static_cast<size_t>(height)) {
        heif_image_release(image);
        heif_encoder_release(encoder);
        heif_context_free(ctx);
        return DebugReturnFailure(L"计算 HEIF RGB 图像平面大小", inputPath, outputPath, 120, L"HEIF 平面大小溢出");
    }

    const size_t heifBufferSize = heifStrideSize * static_cast<size_t>(height);

    if (heifStrideSize > static_cast<size_t>(UINT_MAX) || heifBufferSize > static_cast<size_t>(UINT_MAX)) {
        heif_image_release(image);
        heif_encoder_release(encoder);
        heif_context_free(ctx);
        return DebugReturnFailure(L"检查 WIC CopyPixels 参数", inputPath, outputPath, 120, L"HEIF stride 或平面大小超过 UINT_MAX");
    }

    hr = converter->CopyPixels(
        nullptr,
        static_cast<UINT>(heifStrideSize),
        static_cast<UINT>(heifBufferSize),
        dst
    );

    if (FAILED(hr)) {
        heif_image_release(image);
        heif_encoder_release(encoder);
        heif_context_free(ctx);
        return DebugReturnHResult(L"WIC 像素转换或写入 HEIF 平面", inputPath, outputPath, 109, hr);
    }

    struct heif_color_profile_nclx* nclxProfile = nullptr;
    err = CreateHeifNclxColorProfile(colorSpec, &nclxProfile);

    if (!HeifErrorOk(err) || !nclxProfile) {
        heif_image_release(image);
        heif_encoder_release(encoder);
        heif_context_free(ctx);
        return DebugReturnHeif(L"创建 HEIC nclx 色彩描述", inputPath, outputPath, 108, err);
    }

    err = heif_image_set_nclx_color_profile(image, nclxProfile);

    if (!HeifErrorOk(err)) {
        heif_nclx_color_profile_free(nclxProfile);
        heif_image_release(image);
        heif_encoder_release(encoder);
        heif_context_free(ctx);
        return DebugReturnHeif(L"设置 HEIC nclx 色彩描述", inputPath, outputPath, 108, err);
    }

    if (!ApplyX265ColorDescriptionFromNclx(encoder, nclxProfile)) {
        heif_nclx_color_profile_free(nclxProfile);
        heif_image_release(image);
        heif_encoder_release(encoder);
        heif_context_free(ctx);
        return DebugReturnFailure(L"设置 x265 色彩参数", inputPath, outputPath, 108, L"无法设置 colorprim/transfer/colormatrix/range");
    }

    // HEIF/libheif 的图像级颜色配置和编码选项都显式写入 nclx。
    // 同时设置 x265 VUI 色彩参数，避免解码器只依赖缺省矩阵或缺省范围。

    if (IsCancelRequested(cancelEvent)) {
        heif_nclx_color_profile_free(nclxProfile);
        heif_image_release(image);
        heif_encoder_release(encoder);
        heif_context_free(ctx);
        return 130;
    }

    struct heif_encoding_options* encodingOptions = heif_encoding_options_alloc();

    if (!encodingOptions) {
        heif_nclx_color_profile_free(nclxProfile);
        heif_image_release(image);
        heif_encoder_release(encoder);
        heif_context_free(ctx);
        return DebugReturnFailure(L"创建 HEIC 编码选项", inputPath, outputPath, 121, L"heif_encoding_options_alloc 返回空指针");
    }

#if LIBHEIF_HAVE_VERSION(1, 11, 0)
    encodingOptions->output_nclx_profile = nclxProfile;
#endif

    struct heif_image_handle* encodedHandle = nullptr;
    err = heif_context_encode_image(ctx, image, encoder, encodingOptions, &encodedHandle);

    heif_encoding_options_free(encodingOptions);
    heif_nclx_color_profile_free(nclxProfile);
    heif_image_release(image);
    heif_encoder_release(encoder);

    if (!HeifErrorOk(err)) {
        if (encodedHandle) {
            heif_image_handle_release(encodedHandle);
        }

        heif_context_free(ctx);
        return DebugReturnHeif(L"HEIC 编码", inputPath, outputPath, 109, err);
    }

    if (encodedHandle && metadata.HasHeifMetadata()) {
        if (!metadata.heifExif.empty()) {
            if (metadata.heifExif.size() > static_cast<size_t>(INT_MAX)) {
                heif_image_handle_release(encodedHandle);
                heif_context_free(ctx);
                return DebugReturnFailure(L"写入 HEIC EXIF 元数据", inputPath, outputPath, 111, L"EXIF 元数据超过 INT_MAX");
            }

            err = heif_context_add_exif_metadata(
                ctx,
                encodedHandle,
                metadata.heifExif.data(),
                static_cast<int>(metadata.heifExif.size())
            );

            if (!HeifErrorOk(err)) {
                heif_image_handle_release(encodedHandle);
                heif_context_free(ctx);
                return DebugReturnHeif(L"写入 HEIC EXIF 元数据", inputPath, outputPath, 111, err);
            }
        }

        if (!metadata.heifXmp.empty()) {
            if (metadata.heifXmp.size() > static_cast<size_t>(INT_MAX)) {
                heif_image_handle_release(encodedHandle);
                heif_context_free(ctx);
                return DebugReturnFailure(L"写入 HEIC XMP 元数据", inputPath, outputPath, 111, L"XMP 元数据超过 INT_MAX");
            }

            err = heif_context_add_XMP_metadata(
                ctx,
                encodedHandle,
                metadata.heifXmp.data(),
                static_cast<int>(metadata.heifXmp.size())
            );

            if (!HeifErrorOk(err)) {
                heif_image_handle_release(encodedHandle);
                heif_context_free(ctx);
                return DebugReturnHeif(L"写入 HEIC XMP 元数据", inputPath, outputPath, 111, err);
            }
        }
    }

    if (encodedHandle) {
        heif_image_handle_release(encodedHandle);
    }

    if (IsCancelRequested(cancelEvent)) {
        heif_context_free(ctx);
        return 130;
    }

    std::vector<uint8_t> heicBytes;

    try {
        heicBytes.reserve(1024 * 1024);
    }
    catch (...) {
    }

    HeifMemoryWriter writerState;
    writerState.bytes = &heicBytes;

    struct heif_writer writer = {};
    writer.writer_api_version = 1;
    writer.write = HeifMemoryWriteCallback;

    err = heif_context_write(ctx, &writer, &writerState);

    heif_context_free(ctx);

    if (!HeifErrorOk(err)) {
        return DebugReturnHeif(L"写入 HEIC 容器到内存", inputPath, outputPath, 111, err);
    }

    if (heicBytes.size() < 32) {
        return DebugReturnFailure(L"写入 HEIC 容器到内存", inputPath, outputPath, 111, L"HEIC 内存输出过短");
    }

    std::wstring pixiPatchDetail;

    if (!PatchHeifPixiDepthToThreeChannels(heicBytes, pixiPatchDetail)) {
        return DebugReturnFailure(L"修正 HEIC pixi 像素位深属性", inputPath, outputPath, 111, pixiPatchDetail);
    }

    if (!WriteWholeFileBytes(outputPath, heicBytes)) {
        DeleteFileW(outputPath.c_str());
        return DebugReturnFailure(L"写入 HEIC 输出文件", inputPath, outputPath, 111, L"写入修正后的 HEIC 内存数据失败");
    }

    return 0;
}

int ConvertToJpegByWic(
    IWICImagingFactory* factory,
    const std::wstring& inputPath,
    const std::wstring& outputPath,
    float quality,
    HANDLE cancelEvent,
    bool skipMultiFrameCheck
) {
    if (IsCancelRequested(cancelEvent)) {
        return 130;
    }

    ComPtr<IWICBitmapDecoder> decoder;
    std::wstring decoderDetail;
    HRESULT hr = CreateWicDecoderFromFileLenient(factory, inputPath, &decoder, &decoderDetail);

    if (FAILED(hr) || !decoder) {
        std::wstring detail = HResultToText(hr);

        if (!decoderDetail.empty()) {
            detail += L" | attempts=";
            detail += decoderDetail;
        }

        return DebugReturnFailure(L"创建 WIC 解码器", inputPath, outputPath, 102, detail);
    }

    if (!skipMultiFrameCheck && IsAnimatedOrMultiFrameForConvert(inputPath, decoder.Get())) {
        return DebugReturnFailure(L"检查动图或多帧", inputPath, outputPath, 112, L"输入文件是动图或多帧图片");
    }

    ComPtr<IWICBitmapFrameDecode> frameDecode;
    hr = decoder->GetFrame(0, &frameDecode);
    if (FAILED(hr)) return DebugReturnHResult(L"读取第 0 帧", inputPath, outputPath, 103, hr);

    ImageMetadata metadata;
    ExtractPortableMetadata(inputPath, metadata);

    ComPtr<IWICStream> stream;
    hr = factory->CreateStream(&stream);
    if (FAILED(hr)) return DebugReturnHResult(L"创建或打开输出文件", inputPath, outputPath, 104, hr);

    hr = stream->InitializeFromFilename(outputPath.c_str(), GENERIC_WRITE);
    if (FAILED(hr)) return DebugReturnHResult(L"创建或打开输出文件", inputPath, outputPath, 104, hr);

    ComPtr<IWICBitmapEncoder> encoder;
    hr = factory->CreateEncoder(GUID_ContainerFormatJpeg, nullptr, &encoder);
    if (FAILED(hr)) return DebugReturnHResult(L"创建编码器", inputPath, outputPath, 105, hr);

    hr = encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache);
    if (FAILED(hr)) return DebugReturnHResult(L"初始化编码器", inputPath, outputPath, 106, hr);

    ComPtr<IWICBitmapFrameEncode> frameEncode;
    ComPtr<IPropertyBag2> bag;

    hr = encoder->CreateNewFrame(&frameEncode, &bag);
    if (FAILED(hr)) return DebugReturnHResult(L"创建编码帧", inputPath, outputPath, 107, hr);

    if (quality >= 0.0f && quality <= 1.0f && bag) {
        PROPBAG2 option = {};
        wchar_t propName[] = L"ImageQuality";
        option.pstrName = propName;

        VARIANT v;
        VariantInit(&v);
        v.vt = VT_R4;
        v.fltVal = quality;

        hr = bag->Write(1, &option, &v);
        VariantClear(&v);

        if (FAILED(hr)) return DebugReturnHResult(L"设置编码参数", inputPath, outputPath, 108, hr);
    }

    hr = frameEncode->Initialize(bag.Get());
    if (FAILED(hr)) return DebugReturnHResult(L"设置编码参数", inputPath, outputPath, 108, hr);

    WICPixelFormatGUID targetPixelFormat = GUID_WICPixelFormatDontCare;
    hr = SetFrameProperties(frameDecode.Get(), frameEncode.Get(), &targetPixelFormat);
    if (FAILED(hr)) return DebugReturnHResult(L"读取尺寸或设置帧属性", inputPath, outputPath, 113, hr);

    UINT cColors = 0;

    if (SUCCEEDED(frameDecode->GetColorContexts(0, nullptr, &cColors)) && cColors > 0) {
        std::vector<ComPtr<IWICColorContext>> contexts(cColors);
        std::vector<IWICColorContext*> raw(cColors, nullptr);

        bool created = true;

        for (UINT i = 0; i < cColors; ++i) {
            if (FAILED(factory->CreateColorContext(contexts[i].GetAddressOf()))) {
                created = false;
                break;
            }

            raw[i] = contexts[i].Get();
        }

        if (created) {
            UINT actual = 0;

            if (SUCCEEDED(frameDecode->GetColorContexts(cColors, raw.data(), &actual))) {
                frameEncode->SetColorContexts(actual, raw.data());
            }
        }
    }

    CopyMetadataSmart(frameDecode.Get(), frameEncode.Get(), true);

    WICPixelFormatGUID srcPixelFormat = GUID_WICPixelFormatDontCare;
    frameDecode->GetPixelFormat(&srcPixelFormat);

    IWICBitmapSource* source = frameDecode.Get();
    ComPtr<IWICFormatConverter> converter;

    if (!IsEqualGUID(srcPixelFormat, targetPixelFormat)) {
        hr = factory->CreateFormatConverter(&converter);
        if (FAILED(hr)) return DebugReturnHResult(L"WIC 像素转换或写入", inputPath, outputPath, 109, hr);

        BOOL canConvert = FALSE;
        hr = converter->CanConvert(srcPixelFormat, targetPixelFormat, &canConvert);
        if (FAILED(hr) || !canConvert) return DebugReturnHResult(L"检查像素格式转换能力", inputPath, outputPath, 109, hr);

        hr = converter->Initialize(
            frameDecode.Get(),
            targetPixelFormat,
            WICBitmapDitherTypeNone,
            nullptr,
            0.0,
            WICBitmapPaletteTypeCustom
        );

        if (FAILED(hr)) return DebugReturnHResult(L"WIC 像素转换或写入", inputPath, outputPath, 109, hr);

        source = converter.Get();
    }

    if (IsCancelRequested(cancelEvent)) {
        return 130;
    }

    hr = frameEncode->WriteSource(source, nullptr);
    if (FAILED(hr)) return DebugReturnHResult(L"WIC 像素转换或写入", inputPath, outputPath, 109, hr);

    hr = frameEncode->Commit();
    if (FAILED(hr)) return DebugReturnHResult(L"提交编码帧", inputPath, outputPath, 110, hr);

    hr = encoder->Commit();
    if (FAILED(hr)) return DebugReturnHResult(L"提交容器", inputPath, outputPath, 111, hr);

    source = nullptr;
    converter.Reset();
    frameEncode.Reset();
    bag.Reset();
    encoder.Reset();
    stream.Reset();
    frameDecode.Reset();
    decoder.Reset();

    RestoreJpegMetadataIfPresent(outputPath, metadata);

    return 0;
}

int ConvertImageInProcess(
    IWICImagingFactory* factory,
    const std::wstring& inputPath,
    const std::wstring& outputPath,
    float quality,
    bool toJpeg,
    HANDLE cancelEvent,
    bool skipMultiFrameCheck,
    int x265ThreadLimit,
    bool optimalSize
) {
    if (toJpeg) {
        return ConvertToJpegByWic(factory, inputPath, outputPath, quality, cancelEvent, skipMultiFrameCheck);
    }

    return ConvertToHeicByLibheif(
        factory,
        inputPath,
        outputPath,
        quality,
        cancelEvent,
        skipMultiFrameCheck,
        x265ThreadLimit,
        optimalSize
    );
}

bool CheckHeicEncoderAvailability() {
    struct heif_context* ctx = heif_context_alloc();

    if (!ctx) return false;

    struct heif_encoder* encoder = nullptr;
    struct heif_error err = heif_context_get_encoder_for_format(
        ctx,
        heif_compression_HEVC,
        &encoder
    );

    bool ok = HeifErrorOk(err) && encoder != nullptr;

    if (encoder) {
        heif_encoder_release(encoder);
    }

    heif_context_free(ctx);

    return ok;
}

void SetStatus(const std::wstring& s) {
    if (g_status) {
        SendMessageW(g_status, SB_SETTEXTW, SB_SIMPLEID, reinterpret_cast<LPARAM>(s.c_str()));
    }
}

void FlushStatusNow() {
    if (g_status) {
        UpdateWindow(g_status);
    }

    if (g_progress) {
        UpdateWindow(g_progress);
    }
}

void ResetProgressBar() {
    if (!g_progress) return;

    SendMessageW(g_progress, PBM_SETMARQUEE, FALSE, 0);

    LONG_PTR style = GetWindowLongPtrW(g_progress, GWL_STYLE);
    SetWindowLongPtrW(g_progress, GWL_STYLE, style & ~PBS_MARQUEE);

    SendMessageW(g_progress, PBM_SETRANGE32, 0, 100);
    SendMessageW(g_progress, PBM_SETPOS, 0, 0);
    InvalidateRect(g_progress, nullptr, TRUE);
    UpdateWindow(g_progress);
}

void SetProgressMarquee(bool on) {
    LONG_PTR style = GetWindowLongPtrW(g_progress, GWL_STYLE);

    if (on) {
        SetWindowLongPtrW(g_progress, GWL_STYLE, style | PBS_MARQUEE);
        SendMessageW(g_progress, PBM_SETMARQUEE, TRUE, 30);
    }
    else {
        SendMessageW(g_progress, PBM_SETMARQUEE, FALSE, 0);
        SetWindowLongPtrW(g_progress, GWL_STYLE, style & ~PBS_MARQUEE);
        SendMessageW(g_progress, PBM_SETPOS, 0, 0);
    }

    InvalidateRect(g_progress, nullptr, TRUE);
}

bool IsListReadOnlyMode() {
    return g_listReadOnly || InterlockedCompareExchange(&g_converting, 0, 0) != 0;
}

void SetListReadOnly(bool readOnly) {
    g_listReadOnly = readOnly;

    if (g_list && readOnly) {
        EnableWindow(g_list, TRUE);
    }

    if (g_list) {
        InvalidateRect(g_list, nullptr, TRUE);
    }
}

void EnableMainControls(bool enable, bool keepListScrollable = false) {
    BOOL e = enable ? TRUE : FALSE;
    BOOL listEnabled = (enable || keepListScrollable) ? TRUE : FALSE;

    EnableWindow(g_btnAddFile, e);
    EnableWindow(g_btnAddDir, e);
    EnableWindow(g_btnDelete, e);
    EnableWindow(g_list, listEnabled);
    EnableWindow(g_track, e);
    EnableWindow(g_editQ, e);
    EnableWindow(g_chkOptimalSize, e);
    EnableWindow(g_editOut, e);
    EnableWindow(g_btnBrowse, e);
    EnableWindow(g_btnStart, e);
}

void ApplyCapabilityState() {
    g_capabilityOk = CheckHeicEncoderAvailability();

    if (g_capabilityOk) {
        EnableMainControls(TRUE);
        EnableWindow(g_btnCancel, FALSE);
        SetStatus(L"就绪。当前项目：0 个");
    }
    else {
        EnableMainControls(FALSE);
        EnableWindow(g_btnCancel, FALSE);
        SetStatus(L"错误：未检测到libheif的x265 HEIC编码器。");
    }
}

void RecomputeMode() {
    g_mode = MODE_UNKNOWN;

    if (!g_items.empty()) {
        g_mode = g_items.front().isHeic ? MODE_TO_JPEG : MODE_TO_HEIC;
    }
}

WorkMode PreferredModeForDirectoryItems(const std::vector<FileItem>& items) {
    bool hasHeic = false;
    bool hasOther = false;

    for (const auto& item : items) {
        if (item.isHeic) {
            hasHeic = true;
        }
        else {
            hasOther = true;
        }
    }

    if (hasOther) {
        return MODE_TO_HEIC;
    }

    if (hasHeic) {
        return MODE_TO_JPEG;
    }

    return MODE_UNKNOWN;
}

void UpdateListColumnWidth() {
    if (!g_list) {
        return;
    }

    RECT rc = {};

    if (!GetClientRect(g_list, &rc)) {
        return;
    }

    int width = rc.right - rc.left;

    if (width < S(80)) {
        width = S(80);
    }

    SendMessageW(g_list, LVM_SETCOLUMNWIDTH, 0, width);
}

void RefreshListCount() {
    if (!g_list) {
        return;
    }

    SendMessageW(g_list, LVM_SETITEMCOUNT, static_cast<WPARAM>(g_items.size()), 0);
    UpdateListColumnWidth();
    RedrawWindow(g_list, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_UPDATENOW);
}

void AddItemsToList(
    const std::vector<FileItem>& items,
    int skippedAnimated = 0,
    bool preferToHeicForDirectory = false
) {
    int added = 0;
    int skippedDup = 0;
    int skippedMode = 0;
    int skippedLimit = 0;

    if (!items.empty() && g_items.size() < MAX_ITEMS) {
        size_t canAdd = std::min(
            items.size(),
            static_cast<size_t>(MAX_ITEMS) - g_items.size()
        );
        g_items.reserve(g_items.size() + canAdd);
        g_seen.reserve(g_seen.size() + canAdd);
    }

    if (preferToHeicForDirectory && g_mode == MODE_UNKNOWN) {
        WorkMode preferredMode = PreferredModeForDirectoryItems(items);

        if (preferredMode != MODE_UNKNOWN) {
            g_mode = preferredMode;
        }
    }

    if (!items.empty()) {
        std::wstring s = L"正在整理发现结果，本批 ";
        s += std::to_wstring(items.size());
        s += L" 个，当前列表 ";
        s += std::to_wstring(g_items.size());
        s += L" 个...";
        SetStatus(s);
        FlushStatusNow();
    }

    for (size_t n = 0; n < items.size(); ++n) {
        auto item = items[n];

        if (g_items.size() >= MAX_ITEMS) {
            ++skippedLimit;
            continue;
        }

        item.path = FullPathOf(item.path);

        std::wstring key = NormalizeKey(item.path);

        if (g_seen.find(key) != g_seen.end()) {
            ++skippedDup;
            continue;
        }

        WorkMode m = item.isHeic ? MODE_TO_JPEG : MODE_TO_HEIC;

        if (g_mode == MODE_UNKNOWN) {
            g_mode = m;
        }

        if (g_mode != m) {
            ++skippedMode;
            continue;
        }

        g_seen.insert(key);
        g_items.push_back(item);
        ++added;

        if ((n + 1) % 512 == 0) {
            std::wstring s = L"正在整理结果，本批 ";
            s += std::to_wstring(n + 1);
            s += L"/";
            s += std::to_wstring(items.size());
            s += L"，当前列表 ";
            s += std::to_wstring(g_items.size());
            s += L" 个...";
            SetStatus(s);
            FlushStatusNow();
        }
    }

    RefreshListCount();

    std::wstring msg = L"当前项目：";
    msg += std::to_wstring(g_items.size());
    msg += L" 个";

    if (added || skippedAnimated || skippedDup || skippedMode || skippedLimit) {
        msg += L"。本次添加 ";
        msg += std::to_wstring(added);
        msg += L" 个";

        if (skippedAnimated) {
            msg += L"，跳过动图/多帧 ";
            msg += std::to_wstring(skippedAnimated);
            msg += L" 个";
        }

        if (skippedDup) {
            msg += L"，跳过重复 ";
            msg += std::to_wstring(skippedDup);
            msg += L" 个";
        }

        if (skippedMode) {
            msg += L"，跳过格式方向不一致 ";
            msg += std::to_wstring(skippedMode);
            msg += L" 个";
        }

        if (skippedLimit) {
            msg += L"，达到列表上限";
        }
    }

    SetStatus(msg);
}

void SetListViewSelectionState(int index, bool selected, bool focused) {
    if (!g_list) {
        return;
    }

    LVITEMW item = {};
    item.stateMask = LVIS_SELECTED | LVIS_FOCUSED;
    item.state = selected ? LVIS_SELECTED : 0;

    if (focused) {
        item.state |= LVIS_FOCUSED;
    }

    SendMessageW(g_list, LVM_SETITEMSTATE, static_cast<WPARAM>(index), reinterpret_cast<LPARAM>(&item));

    if (selected && index >= 0) {
        SendMessageW(g_list, LVM_ENSUREVISIBLE, static_cast<WPARAM>(index), FALSE);
    }
}

void SelectAllListViewItems(HWND hwnd) {
    if (!hwnd) {
        return;
    }

    LVITEMW item = {};
    item.stateMask = LVIS_SELECTED;
    item.state = LVIS_SELECTED;

    SendMessageW(hwnd, LVM_SETITEMSTATE, static_cast<WPARAM>(-1), reinterpret_cast<LPARAM>(&item));
}

void DeleteSelectedItems() {
    if (InterlockedCompareExchange(&g_scanning, 0, 0) ||
        InterlockedCompareExchange(&g_converting, 0, 0)) {
        return;
    }

    int count = static_cast<int>(SendMessageW(g_list, LVM_GETSELECTEDCOUNT, 0, 0));

    if (count <= 0) return;

    std::vector<int> indexes;
    indexes.reserve(static_cast<size_t>(count));

    int index = -1;

    while ((index = static_cast<int>(SendMessageW(g_list, LVM_GETNEXTITEM, static_cast<WPARAM>(index), LVNI_SELECTED))) != -1) {
        indexes.push_back(index);
    }

    const size_t itemCount = g_items.size();

    indexes.erase(
        std::remove_if(
            indexes.begin(),
            indexes.end(),
            [itemCount](int idx) {
                return idx < 0 || static_cast<size_t>(idx) >= itemCount;
            }
        ),
        indexes.end()
    );

    if (indexes.empty()) {
        return;
    }

    std::sort(indexes.begin(), indexes.end());
    indexes.erase(std::unique(indexes.begin(), indexes.end()), indexes.end());

    int nextSelection = indexes.front();

    SetListViewSelectionState(-1, false, false);

    size_t write = 0;
    size_t selectedPos = 0;

    for (size_t read = 0; read < itemCount; ++read) {
        bool selected = selectedPos < indexes.size() && indexes[selectedPos] == static_cast<int>(read);

        if (selected) {
            g_seen.erase(NormalizeKey(g_items[read].path));
            ++selectedPos;
            continue;
        }

        if (write != read) {
            g_items[write] = std::move(g_items[read]);
        }

        ++write;
    }

    g_items.resize(write);

    RecomputeMode();
    RefreshListCount();

    if (!g_items.empty()) {
        if (nextSelection >= static_cast<int>(g_items.size())) {
            nextSelection = static_cast<int>(g_items.size()) - 1;
        }

        SetListViewSelectionState(nextSelection, true, true);
    }

    std::wstring msg = L"当前项目：";
    msg += std::to_wstring(g_items.size());
    msg += L" 个";
    SetStatus(msg);
}

void CommitQualityEdit() {
    wchar_t buf[16] = {};
    GetWindowTextW(g_editQ, buf, 16);

    int v = _wtoi(buf);

    if (v < 10) v = 10;
    if (v > 100) v = 100;

    g_quality = v;

    SendMessageW(g_track, TBM_SETPOS, TRUE, v);

    wchar_t out[16];
    wsprintfW(out, L"%d", v);
    SetWindowTextW(g_editQ, out);
}

LRESULT CALLBACK ListSubclassProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (IsListReadOnlyMode()) {
        switch (msg) {
        case WM_KEYDOWN:
        case WM_SYSKEYDOWN:
        case WM_CHAR:
        case WM_LBUTTONDOWN:
        case WM_LBUTTONDBLCLK:
        case WM_RBUTTONDOWN:
        case WM_RBUTTONDBLCLK:
        case WM_MBUTTONDOWN:
        case WM_MBUTTONDBLCLK:
        case WM_CONTEXTMENU:
            return 0;
        }
    }

    if (msg == WM_KEYDOWN && wp == L'A' && (GetKeyState(VK_CONTROL) & 0x8000)) {
        SelectAllListViewItems(hwnd);
        return 0;
    }

    if (msg == WM_KEYDOWN && (wp == VK_DELETE || wp == VK_BACK)) {
        DeleteSelectedItems();
        return 0;
    }

    return CallWindowProcW(g_oldListProc, hwnd, msg, wp, lp);
}

LRESULT CALLBACK QualityEditSubclassProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_KEYDOWN && wp == VK_RETURN) {
        CommitQualityEdit();
        return 0;
    }

    if (msg == WM_KILLFOCUS) {
        CommitQualityEdit();
    }

    return CallWindowProcW(g_oldQualityEditProc, hwnd, msg, wp, lp);
}

void CreateGuiFont() {
    if (g_font) {
        DeleteObject(g_font);
        g_font = nullptr;
    }

    LOGFONTW lf = {};
    lf.lfHeight = -MulDiv(9, g_dpi, 72);
    wcscpy_s(lf.lfFaceName, L"Segoe UI");

    g_font = CreateFontIndirectW(&lf);
}

void SetControlFont(HWND h) {
    if (h) {
        SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(g_font), TRUE);
    }
}

int MeasureWindowTextWidth(HWND hwnd) {
    if (!hwnd) {
        return 0;
    }

    wchar_t text[128] = {};
    GetWindowTextW(hwnd, text, static_cast<int>(sizeof(text) / sizeof(text[0])));

    HDC dc = GetDC(hwnd);
    if (!dc) {
        return 0;
    }

    HFONT font = g_font;
    if (!font) {
        font = reinterpret_cast<HFONT>(SendMessageW(hwnd, WM_GETFONT, 0, 0));
    }

    HGDIOBJ oldFont = nullptr;
    if (font) {
        oldFont = SelectObject(dc, font);
    }

    SIZE size = {};
    GetTextExtentPoint32W(dc, text, lstrlenW(text), &size);

    if (oldFont) {
        SelectObject(dc, oldFont);
    }

    ReleaseDC(hwnd, dc);
    return size.cx;
}

int GetOptimalSizeCheckboxWidth() {
    int checkWidth = GetSystemMetrics(SM_CXMENUCHECK);
    if (checkWidth <= 0) {
        checkWidth = S(14);
    }

    int w = checkWidth + S(6) + MeasureWindowTextWidth(g_chkOptimalSize) + S(2);

    if (w < S(72)) {
        w = S(72);
    }

    return w;
}

void LayoutControls(HWND hwnd) {
    RECT rc;
    GetClientRect(hwnd, &rc);

    int margin = S(14);
    int gap = S(8);

    int btnH = S(24);
    int btnW = S(96);
    int delW = S(70);

    int y = margin;

    MoveWindow(g_btnAddFile, margin, y, btnW, btnH, TRUE);
    MoveWindow(g_btnAddDir, margin + btnW + gap, y, btnW, btnH, TRUE);
    MoveWindow(g_btnDelete, rc.right - margin - delW, y, delW, btnH, TRUE);

    y += S(36);

    MoveWindow(g_labelFileList, margin, y, rc.right - margin * 2, S(22), TRUE);

    y += S(24);

    int statusH = S(24);
    int statusY = rc.bottom - statusH;

    MoveWindow(g_status, 0, statusY, rc.right, statusH, TRUE);

    int progressH = S(16);
    int progressY = statusY - S(12) - progressH;

    MoveWindow(g_progress, margin, progressY, rc.right - margin * 2, progressH, TRUE);

    int actionH = S(26);
    int actionY = progressY - S(12) - actionH;
    int actionW = (rc.right - margin * 2 - gap) / 2;

    MoveWindow(g_btnStart, margin, actionY, actionW, actionH, TRUE);
    MoveWindow(g_btnCancel, margin + actionW + gap, actionY, actionW, actionH, TRUE);

    int outputY = actionY - S(36);

    MoveWindow(g_labelOutput, margin, outputY + S(3), S(70), S(22), TRUE);
    MoveWindow(g_btnBrowse, rc.right - margin - S(70), outputY, S(70), S(24), TRUE);
    MoveWindow(
        g_editOut,
        margin + S(72),
        outputY,
        rc.right - margin * 2 - S(72) - S(78),
        S(24),
        TRUE
    );

    int qualityY = outputY - S(36);

    int optW = GetOptimalSizeCheckboxWidth();
    int editW = S(58);
    int optX = rc.right - margin - optW;
    int editX = optX - gap - editW;
    int trackX = margin + S(52);
    int trackW = editX - gap - trackX;

    if (trackW < S(80)) {
        trackW = S(80);
    }

    MoveWindow(g_labelQuality, margin, qualityY + S(3), S(50), S(22), TRUE);
    MoveWindow(g_chkOptimalSize, optX, qualityY + S(2), optW, S(22), TRUE);
    MoveWindow(g_editQ, editX, qualityY + S(1), editW, S(24), TRUE);
    MoveWindow(
        g_track,
        trackX,
        qualityY,
        trackW,
        S(28),
        TRUE
    );

    int listBottom = qualityY - S(12);
    int listH = listBottom - y;

    if (listH < S(160)) {
        listH = S(160);
    }

    MoveWindow(g_list, margin, y, rc.right - margin * 2, listH, TRUE);
    UpdateListColumnWidth();
}

void UpdateFontsForAll(HWND hwnd) {
    HWND controls[] = {
        g_btnAddFile,
        g_btnAddDir,
        g_btnDelete,
        g_labelFileList,
        g_list,
        g_labelQuality,
        g_track,
        g_editQ,
        g_chkOptimalSize,
        g_labelOutput,
        g_editOut,
        g_btnBrowse,
        g_btnStart,
        g_btnCancel,
        g_status,
        g_progress
    };

    for (HWND h : controls) {
        SetControlFont(h);
    }
}

bool ShowFolderDialog(const wchar_t* title, std::wstring& outPath) {
    outPath.clear();

    ComPtr<IFileOpenDialog> dlg;
    HRESULT hr = CoCreateInstance(
        CLSID_FileOpenDialog,
        nullptr,
        CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(&dlg)
    );

    if (FAILED(hr) || !dlg) {
        MessageBoxW(g_hwnd, L"无法创建目录选择对话框。", L"错误", MB_ICONERROR);
        return false;
    }

    DWORD opt = 0;
    if (FAILED(dlg->GetOptions(&opt))) {
        opt = 0;
    }

    dlg->SetOptions(opt | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
    dlg->SetTitle(title);

    hr = dlg->Show(g_hwnd);
    if (FAILED(hr)) return false;

    ComPtr<IShellItem> item;
    if (FAILED(dlg->GetResult(&item)) || !item) return false;

    PWSTR p = nullptr;
    if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &p))) {
        outPath = p;
        CoTaskMemFree(p);
        return !outPath.empty();
    }

    return false;
}

bool ShowFilesDialog(std::vector<std::wstring>& paths) {
    paths.clear();

    ComPtr<IFileOpenDialog> dlg;
    HRESULT hr = CoCreateInstance(
        CLSID_FileOpenDialog,
        nullptr,
        CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(&dlg)
    );

    if (FAILED(hr) || !dlg) {
        MessageBoxW(g_hwnd, L"无法创建文件选择对话框。", L"错误", MB_ICONERROR);
        return false;
    }

    DWORD opt = 0;
    if (FAILED(dlg->GetOptions(&opt))) {
        opt = 0;
    }

    dlg->SetOptions(opt | FOS_ALLOWMULTISELECT | FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST);

    COMDLG_FILTERSPEC filters[] = {
        { L"支持的图片", L"*.jpg;*.jpeg;*.png;*.bmp;*.tiff;*.gif;*.heic;*.heif" },
        { L"所有文件", L"*.*" }
    };

    dlg->SetFileTypes(2, filters);
    dlg->SetFileTypeIndex(1);
    dlg->SetTitle(L"添加文件");

    hr = dlg->Show(g_hwnd);
    if (FAILED(hr)) return false;

    ComPtr<IShellItemArray> arr;
    if (FAILED(dlg->GetResults(&arr)) || !arr) return false;

    DWORD count = 0;
    arr->GetCount(&count);

    for (DWORD i = 0; i < count; ++i) {
        ComPtr<IShellItem> item;

        if (SUCCEEDED(arr->GetItemAt(i, &item)) && item) {
            PWSTR p = nullptr;

            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &p))) {
                paths.push_back(p);
                CoTaskMemFree(p);
            }
        }
    }

    return !paths.empty();
}

void SelectOutputFolder() {
    std::wstring path;

    if (ShowFolderDialog(L"选择输出位置", path)) {
        SetWindowTextW(g_editOut, path.c_str());
    }
}

void AddFileItemsFromPaths(const std::vector<std::wstring>& paths) {
    ComPtr<IWICImagingFactory> factory;

    HRESULT hr = CoCreateInstance(
        CLSID_WICImagingFactory,
        nullptr,
        CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(&factory)
    );

    std::vector<FileItem> items;
    int skippedAnimated = 0;

    for (const auto& p0 : paths) {
        std::wstring p = FullPathOf(p0);

        if (!IsSupportedInputFile(p)) continue;

        bool isAnimated = false;
        bool frameChecked = false;

        if (SUCCEEDED(hr) && factory) {
            frameChecked = true;
            isAnimated = IsAnimatedOrMultiFrameForAdd(factory.Get(), p);
        }

        if (isAnimated) {
            ++skippedAnimated;
            continue;
        }

        FileItem item;
        item.path = p;
        item.relDir.clear();
        item.fromDir = false;
        item.isHeic = IsHeicFile(p);
        item.frameChecked = frameChecked;
        item.isAnimatedOrMultiFrame = isAnimated;
        items.push_back(item);
    }

    AddItemsToList(items, skippedAnimated);
}

void ShowAddFilesDialog() {
    std::vector<std::wstring> paths;

    if (ShowFilesDialog(paths)) {
        AddFileItemsFromPaths(paths);
    }
}

void PostScanProgressIfNeeded(ScanParam* param, bool force) {
    ULONGLONG now = GetTickCount64();
    int checked = 0;
    int found = 0;
    int skippedAnimated = 0;
    bool shouldPost = false;

    EnterCriticalSection(&param->progressLock);

    if (force || now - param->lastPostTick >= 200) {
        param->lastPostTick = now;
        checked = static_cast<int>(ReadInterlockedLong(&param->checked));
        found = static_cast<int>(ReadInterlockedLong(&param->found));
        skippedAnimated = static_cast<int>(ReadInterlockedLong(&param->skippedAnimated));
        shouldPost = true;
    }

    LeaveCriticalSection(&param->progressLock);

    if (!shouldPost) {
        return;
    }

    ScanProgress* p = new ScanProgress;
    p->checked = checked;
    p->found = found;
    p->skippedAnimated = skippedAnimated;
    p->wasCanceled = IsCancelRequested(param->cancelEvent);

    PostOwnedPointerMessage(WM_APP_SCAN_PROGRESS, 0, p);
}

void PostScanBatch(ScanBatch& batch) {
    if (batch.items.empty() && batch.skippedAnimated == 0) {
        return;
    }

    ScanBatch* send = new ScanBatch;
    send->items.swap(batch.items);
    send->skippedAnimated = batch.skippedAnimated;
    batch.skippedAnimated = 0;
    PostOwnedPointerMessage(WM_APP_ADD_BATCH, 0, send);
}

bool ScanItemLimitReached(ScanParam* param) {
    if (!param || param->maxFound <= 0) {
        return true;
    }

    if (ReadInterlockedLong(&param->reachedLimit) != 0) {
        return true;
    }

    if (ReadInterlockedLong(&param->accepted) >= param->maxFound) {
        InterlockedExchange(&param->reachedLimit, 1);
        return true;
    }

    return false;
}

bool TryReserveScanFoundSlot(ScanParam* param) {
    if (!param || param->maxFound <= 0) {
        return false;
    }

    LONG accepted = InterlockedIncrement(&param->accepted);

    if (accepted > param->maxFound) {
        InterlockedDecrement(&param->accepted);
        InterlockedExchange(&param->reachedLimit, 1);
        return false;
    }

    if (accepted == param->maxFound) {
        InterlockedExchange(&param->reachedLimit, 1);
    }

    return true;
}

bool EnqueueScanWork(ScanWorkQueue* queue, const std::wstring& path) {
    ScanParam* param = queue->param;

    EnterCriticalSection(&queue->lock);

    while (queue->items.size() >= SCAN_QUEUE_LIMIT &&
        !IsCancelRequested(param->cancelEvent) &&
        !ScanItemLimitReached(param)) {
        SleepConditionVariableCS(&queue->cv, &queue->lock, 50);
    }

    if (IsCancelRequested(param->cancelEvent) || ScanItemLimitReached(param)) {
        LeaveCriticalSection(&queue->lock);
        return false;
    }

    ScanWorkItem item;
    item.path = path;
    queue->items.push_back(std::move(item));

    WakeConditionVariable(&queue->cv);
    LeaveCriticalSection(&queue->lock);

    return true;
}

bool ScanDirectoryRecursive(
    ScanParam* param,
    ScanWorkQueue* queue,
    const std::wstring& dir,
    int depth
) {
    if (IsCancelRequested(param->cancelEvent)) {
        return false;
    }

    if (ScanItemLimitReached(param)) {
        return true;
    }

    std::wstring search = JoinPath(dir, L"*");

    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(search.c_str(), &fd);

    if (h == INVALID_HANDLE_VALUE) return true;

    do {
        if (IsCancelRequested(param->cancelEvent)) {
            FindClose(h);
            return false;
        }

        if (ScanItemLimitReached(param)) {
            break;
        }

        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) {
            continue;
        }

        std::wstring full = JoinPath(dir, fd.cFileName);

        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (depth < 3) {
                if (!ScanDirectoryRecursive(param, queue, full, depth + 1)) {
                    FindClose(h);
                    return false;
                }
            }
        }
        else {
            InterlockedIncrement(&param->checked);
            PostScanProgressIfNeeded(param, false);

            if (!IsSupportedInputFile(full)) continue;

            if (!EnqueueScanWork(queue, FullPathOf(full))) {
                FindClose(h);
                return ScanItemLimitReached(param);
            }
        }
    } while (FindNextFileW(h, &fd));

    FindClose(h);
    return true;
}

DWORD WINAPI ScanCheckWorkerThreadProc(LPVOID paramRaw) {
    ScanWorkQueue* queue = reinterpret_cast<ScanWorkQueue*>(paramRaw);
    ScanParam* param = queue->param;

    ComInitScope com(COINIT_MULTITHREADED);

    ComPtr<IWICImagingFactory> factory;

    if (com.ok()) {
        CoCreateInstance(
            CLSID_WICImagingFactory,
            nullptr,
            CLSCTX_INPROC_SERVER,
            IID_PPV_ARGS(&factory)
        );
    }

    ScanBatch batch;

    for (;;) {
        if (IsCancelRequested(param->cancelEvent) || ScanItemLimitReached(param)) {
            break;
        }

        ScanWorkItem work;
        bool hasWork = false;

        EnterCriticalSection(&queue->lock);

        for (;;) {
            if (IsCancelRequested(param->cancelEvent) || ScanItemLimitReached(param)) {
                break;
            }

            if (!queue->items.empty()) {
                work = std::move(queue->items.front());
                queue->items.pop_front();
                WakeConditionVariable(&queue->cv);
                hasWork = true;
                break;
            }

            if (queue->enumerationDone) {
                break;
            }

            SleepConditionVariableCS(&queue->cv, &queue->lock, 50);
        }

        LeaveCriticalSection(&queue->lock);

        if (!hasWork) {
            break;
        }

        bool frameChecked = false;
        bool isAnimated = false;

        if (factory) {
            frameChecked = true;
            isAnimated = IsAnimatedOrMultiFrameForAdd(factory.Get(), work.path);
        }

        if (isAnimated) {
            batch.skippedAnimated++;
            InterlockedIncrement(&param->skippedAnimated);
            PostScanProgressIfNeeded(param, false);
            continue;
        }

        if (!TryReserveScanFoundSlot(param)) {
            WakeAllConditionVariable(&queue->cv);
            break;
        }

        FileItem item;
        item.path = work.path;
        item.fromDir = true;
        item.relDir = MakeRelativeDir(param->root, item.path);
        item.isHeic = IsHeicFile(item.path);
        item.frameChecked = frameChecked;
        item.isAnimatedOrMultiFrame = isAnimated;
        batch.items.push_back(std::move(item));
        InterlockedIncrement(&param->found);
        PostScanProgressIfNeeded(param, false);

        if (ScanItemLimitReached(param)) {
            WakeAllConditionVariable(&queue->cv);
        }

        if (batch.items.size() >= 256) {
            PostScanBatch(batch);
        }
    }

    PostScanBatch(batch);
    return 0;
}

DWORD WINAPI ScanThreadProc(LPVOID paramRaw) {
    ScanParam* param = reinterpret_cast<ScanParam*>(paramRaw);

    InitializeCriticalSection(&param->progressLock);

    ScanWorkQueue queue;
    queue.param = param;
    InitializeCriticalSection(&queue.lock);

    PostScanProgressIfNeeded(param, true);

    int workerCount = param->workerCount;

    if (workerCount < 1) workerCount = 1;
    if (workerCount > 64) workerCount = 64;

    std::vector<HANDLE> threads;
    threads.reserve(workerCount);

    for (int i = 0; i < workerCount; ++i) {
        HANDLE h = CreateThread(nullptr, 0, ScanCheckWorkerThreadProc, &queue, 0, nullptr);

        if (h) {
            threads.push_back(h);
        }
    }

    bool completed = true;

    if (threads.empty()) {
        completed = ScanDirectoryRecursive(param, &queue, param->root, 0);

        EnterCriticalSection(&queue.lock);
        queue.enumerationDone = true;
        WakeAllConditionVariable(&queue.cv);
        LeaveCriticalSection(&queue.lock);

        ScanCheckWorkerThreadProc(&queue);
    }
    else {
        completed = ScanDirectoryRecursive(param, &queue, param->root, 0);

        EnterCriticalSection(&queue.lock);
        queue.enumerationDone = true;
        WakeAllConditionVariable(&queue.cv);
        LeaveCriticalSection(&queue.lock);

        WaitForMultipleObjects(static_cast<DWORD>(threads.size()), threads.data(), TRUE, INFINITE);

        for (HANDLE h : threads) {
            CloseHandle(h);
        }
    }

    PostScanProgressIfNeeded(param, true);

    bool canceled = !completed || IsCancelRequested(param->cancelEvent);
    PostMessageW(g_hwnd, WM_APP_SCAN_DONE, canceled ? 1 : 0, 0);

    DeleteCriticalSection(&queue.lock);
    DeleteCriticalSection(&param->progressLock);

    CloseHandleIfValid(param->cancelEvent);
    delete param;
    return 0;
}

void StartScanDirectory(const std::wstring& root) {
    if (InterlockedCompareExchange(&g_scanning, 1, 0) != 0) return;

    if (g_items.size() >= static_cast<size_t>(MAX_ITEMS)) {
        InterlockedExchange(&g_scanning, 0);
        SetStatus(L"当前列表已达到上限，无法继续添加目录。");
        return;
    }

    g_scanBufferedItems.clear();
    g_scanBufferedSkippedAnimated = 0;
    g_closeAfterScan = false;

    CloseHandleIfValid(g_scanCancelEvent);

    g_scanCancelEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);

    if (!g_scanCancelEvent) {
        InterlockedExchange(&g_scanning, 0);
        MessageBoxW(g_hwnd, L"无法创建取消事件。", L"错误", MB_ICONERROR);
        return;
    }

    int scanWorkerCount = GetOptimalWorkerCount();

    EnableMainControls(false);
    EnableWindow(g_btnCancel, TRUE);
    SetStatus(L"正在发现项，准备扫描目录...");
    SetProgressMarquee(true);

    HANDLE workerCancelEvent = nullptr;

    if (!DuplicateHandleForWorker(g_scanCancelEvent, &workerCancelEvent)) {
        CloseHandleIfValid(g_scanCancelEvent);
        InterlockedExchange(&g_scanning, 0);
        EnableMainControls(g_capabilityOk);
        EnableWindow(g_btnCancel, FALSE);
        ResetProgressBar();
        SetStatus(L"无法复制取消事件句柄。");
        return;
    }

    ScanParam* p = new ScanParam;
    p->root = root;
    p->cancelEvent = workerCancelEvent;
    p->lastPostTick = 0;
    p->workerCount = scanWorkerCount;
    p->maxFound = static_cast<LONG>(MAX_ITEMS - g_items.size());

    HANDLE h = CreateThread(nullptr, 0, ScanThreadProc, p, 0, nullptr);

    if (h) {
        CloseHandle(h);
    }
    else {
        CloseHandleIfValid(p->cancelEvent);
        delete p;

        CloseHandleIfValid(g_scanCancelEvent);

        InterlockedExchange(&g_scanning, 0);
        EnableMainControls(g_capabilityOk);
        EnableWindow(g_btnCancel, FALSE);
        ResetProgressBar();
        SetStatus(L"无法启动发现线程。");
    }
}

void ShowAddFolderDialog() {
    std::wstring path;

    if (ShowFolderDialog(L"添加目录", path)) {
        StartScanDirectory(FullPathOf(path));
    }
}

std::wstring MakeOutputPath(
    const FileItem& item,
    const std::wstring& outRoot
) {
    std::wstring outDir = outRoot;

    if (item.fromDir && !item.relDir.empty()) {
        outDir = JoinPath(outDir, item.relDir);
    }

    if (!EnsureDirectory(outDir)) return L"";

    std::wstring name = FileNameOf(item.path);
    std::wstring ext = item.isHeic ? L".jpg" : L".heic";

    return JoinPath(outDir, ReplaceExtensionSimple(name, ext));
}

std::wstring MakeUniqueOutputPath(
    const std::wstring& desiredPath,
    std::unordered_set<std::wstring>& usedPaths,
    bool* wasRenamed = nullptr
) {
    if (wasRenamed) {
        *wasRenamed = false;
    }

    if (desiredPath.empty()) {
        return L"";
    }

    std::wstring key = NormalizeKey(desiredPath);

    if (usedPaths.insert(key).second) {
        return desiredPath;
    }

    std::wstring dir = DirectoryOf(desiredPath);
    std::wstring name = FileNameOf(desiredPath);
    std::wstring ext = GetExtLower(name);
    std::wstring base = name;

    if (!ext.empty() && base.size() > ext.size()) {
        base.erase(base.size() - ext.size());
    }

    for (int i = 1; i <= 999999; ++i) {
        std::wstring candidateName = base;
        candidateName += L" (";
        candidateName += std::to_wstring(i);
        candidateName += L")";
        candidateName += ext;

        std::wstring candidate = dir.empty() ? candidateName : JoinPath(dir, candidateName);
        std::wstring candidateKey = NormalizeKey(candidate);

        if (usedPaths.insert(candidateKey).second) {
            if (wasRenamed) {
                *wasRenamed = true;
            }

            return candidate;
        }
    }

    return L"";
}

std::wstring MakeTempPath(const std::wstring& finalPath, int index) {
    return finalPath +
        L"." + std::to_wstring(GetCurrentProcessId()) +
        L"." + std::to_wstring(GetCurrentThreadId()) +
        L"." + std::to_wstring(index) +
        L".tmp";
}

std::string WideToUtf8(const std::wstring& s) {
    if (s.empty()) {
        return std::string();
    }

    int bytes = WideCharToMultiByte(
        CP_UTF8,
        0,
        s.c_str(),
        static_cast<int>(s.size()),
        nullptr,
        0,
        nullptr,
        nullptr
    );

    if (bytes <= 0) {
        return std::string();
    }

    std::string out(static_cast<size_t>(bytes), '\0');

    int written = WideCharToMultiByte(
        CP_UTF8,
        0,
        s.c_str(),
        static_cast<int>(s.size()),
        &out[0],
        bytes,
        nullptr,
        nullptr
    );

    if (written != bytes) {
        return std::string();
    }

    return out;
}

bool WriteUtf8TextFile(const std::wstring& path, const std::wstring& text) {
    HANDLE h = CreateFileW(
        path.c_str(),
        GENERIC_WRITE,
        0,
        nullptr,
        CREATE_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        nullptr
    );

    if (h == INVALID_HANDLE_VALUE) {
        return false;
    }

    static const unsigned char bom[] = { 0xEF, 0xBB, 0xBF };
    DWORD written = 0;

    if (!WriteFile(h, bom, static_cast<DWORD>(sizeof(bom)), &written, nullptr) ||
        written != static_cast<DWORD>(sizeof(bom))) {
        CloseHandle(h);
        return false;
    }

    std::string utf8 = WideToUtf8(text);

    if (!text.empty() && utf8.empty()) {
        CloseHandle(h);
        return false;
    }

    const char* p = utf8.data();
    size_t remaining = utf8.size();

    while (remaining > 0) {
        DWORD chunk = remaining > 0x40000000u ? 0x40000000u : static_cast<DWORD>(remaining);
        written = 0;

        if (!WriteFile(h, p, chunk, &written, nullptr) || written != chunk) {
            CloseHandle(h);
            return false;
        }

        p += written;
        remaining -= written;
    }

    CloseHandle(h);
    return true;
}

bool WriteFailedItemsReport(
    const std::wstring& outRoot,
    const std::vector<FileItem>& failedItems,
    std::wstring& reportPath
) {
    reportPath = JoinPath(outRoot, L"失败项目.txt");

    std::wstring text;

#if defined(_DEBUG) || defined(HEIC_ENABLE_FAILURE_LOG)
    text.reserve(256 + failedItems.size() * 256);

    if (failedItems.empty()) {
        text += L"无失败项目。\r\n";
    }
    else {
        for (const auto& item : failedItems) {
            text += item.path;
            text += L"\r\n";

            if (!item.failureLogLine.empty()) {
                text += item.failureLogLine;
            }
            else {
                text += L"stage=未知 | code=0 | reason=没有捕获到详细失败日志";
            }

            text += L"\r\n\r\n";
        }
    }
#else
    text.reserve(256 + failedItems.size() * 128);
    text += L"转换失败源文件列表\r\n";
    text += L"失败数量：";
    text += std::to_wstring(failedItems.size());
    text += L"\r\n\r\n";

    if (failedItems.empty()) {
        text += L"无失败项目。\r\n";
    }
    else {
        for (const auto& item : failedItems) {
            text += item.path;
            text += L"\r\n";
        }
    }
#endif

    return WriteUtf8TextFile(reportPath, text);
}
struct ConvertParam {
    std::vector<FileItem> sourceItems;
    std::wstring outRoot;

    std::vector<ConvertTask> parallelTasks;
    std::vector<ConvertTask> serialTasks;

    int totalCount = 0;
    int quality = 90;
    bool optimalSize = false;
    int workerCount = 1;
    int prepareWorkerCount = 1;
    int x265ThreadLimit = 1;
    WorkMode mode = MODE_UNKNOWN;
    HANDLE cancelEvent = nullptr;

    volatile LONG prepareNextIndex = 0;
    volatile LONG prepareDone = 0;
    volatile LONG prepareLarge = 0;
    volatile LONG nextIndex = 0;
    volatile LONG done = 0;
    volatile LONG success = 0;
    volatile LONG fail = 0;
    volatile LONG lastConvertPostedDone = 0;
    ULONGLONG lastConvertPostTick = 0;

    std::vector<ConvertTask> preparedTasks;
    std::vector<unsigned char> preparedFlags;
    bool prepareFailed = false;

    CRITICAL_SECTION failedLock = {};
    bool failedLockReady = false;
    CRITICAL_SECTION progressLock = {};
    bool progressLockReady = false;
    std::vector<FileItem> failedItems;
};

void PostPrepareProgress(ConvertParam* p, int done, bool wasCanceled) {
    PrepareProgress* prog = new PrepareProgress;
    prog->done = done;
    prog->total = static_cast<int>(p->sourceItems.size());
    prog->large = static_cast<int>(InterlockedCompareExchange(&p->prepareLarge, 0, 0));
    prog->wasCanceled = wasCanceled;

    PostOwnedPointerMessage(WM_APP_PREPARE_PROGRESS, 0, prog);
}

void PostConvertProgress(ConvertParam* p, bool wasCanceled, bool force = false) {
    LONG doneNow = ReadInterlockedLong(&p->done);
    LONG successNow = ReadInterlockedLong(&p->success);
    LONG failNow = ReadInterlockedLong(&p->fail);
    bool shouldPost = force || wasCanceled || doneNow >= p->totalCount;

    if (p->progressLockReady) {
        ULONGLONG now = GetTickCount64();

        EnterCriticalSection(&p->progressLock);

        LONG lastDone = ReadInterlockedLong(&p->lastConvertPostedDone);

        if (!shouldPost && (doneNow - lastDone >= 32 || now - p->lastConvertPostTick >= 200)) {
            shouldPost = true;
        }

        if (shouldPost) {
            p->lastConvertPostTick = now;
            InterlockedExchange(&p->lastConvertPostedDone, doneNow);
        }

        LeaveCriticalSection(&p->progressLock);
    }

    if (!shouldPost) {
        return;
    }

    ConvertProgress* prog = new ConvertProgress;
    prog->done = static_cast<int>(doneNow);
    prog->total = p->totalCount;
    prog->success = static_cast<int>(successNow);
    prog->fail = static_cast<int>(failNow);
    prog->wasCanceled = wasCanceled;

    PostOwnedPointerMessage(WM_APP_CONVERT_PROGRESS, 0, prog);
}

FileItem MakeFailedSourceItem(const FileItem& item) {
    FileItem failed = item;
    failed.path = FullPathOf(item.path);
    failed.isHeic = IsHeicFile(failed.path);

    if (!failed.fromDir) {
        failed.relDir.clear();
    }

    return failed;
}

void AddFailedItem(
    ConvertParam* p,
    const FileItem& item,
    const std::wstring& failureLogLine = std::wstring()
) {
    if (!p || !p->failedLockReady) {
        return;
    }

    FileItem failed = MakeFailedSourceItem(item);
    failed.failureLogLine = failureLogLine;

    EnterCriticalSection(&p->failedLock);

    try {
        p->failedItems.push_back(std::move(failed));
    }
    catch (...) {
    }

    LeaveCriticalSection(&p->failedLock);
}

void BuildOneConvertTask(
    ConvertParam* p,
    IWICImagingFactory* factory,
    int index,
    ConvertTask& task
) {
    const FileItem& item = p->sourceItems[index];

    task = ConvertTask();
    task.item = item;
    task.finalPath = MakeOutputPath(item, p->outRoot);

    if (task.finalPath.empty()) {
        task.prepareFailureReason = L"无法创建输出目录或生成输出路径";
    }

    UINT w = 0;
    UINT h = 0;

    if (GetImageSizeFast(factory, item.path, w, h)) {
        task.width = w;
        task.height = h;

        uint64_t pixels = static_cast<uint64_t>(w) * static_cast<uint64_t>(h);

        if (pixels >= LARGE_IMAGE_PIXELS) {
            task.serialLarge = true;
        }
    }
}

void PrepareConvertTasksOnCurrentThread(ConvertParam* p, IWICImagingFactory* factory) {
    const int total = static_cast<int>(p->sourceItems.size());

    for (;;) {
        if (IsCancelRequested(p->cancelEvent)) {
            break;
        }

        LONG idx = InterlockedIncrement(&p->prepareNextIndex) - 1;

        if (idx >= total) {
            break;
        }

        ConvertTask task;
        BuildOneConvertTask(p, factory, static_cast<int>(idx), task);

        if (task.serialLarge) {
            InterlockedIncrement(&p->prepareLarge);
        }

        p->preparedTasks[static_cast<size_t>(idx)] = std::move(task);
        p->preparedFlags[static_cast<size_t>(idx)] = 1;

        LONG doneNow = InterlockedIncrement(&p->prepareDone);

        if ((doneNow % 64) == 0 || doneNow == total) {
            PostPrepareProgress(p, static_cast<int>(doneNow), false);
        }
    }
}

DWORD WINAPI PrepareConvertTaskThreadProc(LPVOID param) {
    ConvertParam* p = reinterpret_cast<ConvertParam*>(param);

    ComInitScope com(COINIT_MULTITHREADED);

    if (!com.ok()) {
        return 0;
    }

    ComPtr<IWICImagingFactory> factory;

    HRESULT hr = CoCreateInstance(
        CLSID_WICImagingFactory,
        nullptr,
        CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(&factory)
    );

    if (FAILED(hr) || !factory) {
        return 0;
    }

    PrepareConvertTasksOnCurrentThread(p, factory.Get());
    return 0;
}

void BuildConvertTasksInBackground(ConvertParam* p) {
    const int total = static_cast<int>(p->sourceItems.size());

    p->parallelTasks.clear();
    p->serialTasks.clear();
    p->preparedTasks.clear();
    p->preparedFlags.clear();
    p->prepareFailed = false;

    p->prepareNextIndex = 0;
    p->prepareDone = 0;
    p->prepareLarge = 0;

    if (total <= 0) {
        PostPrepareProgress(p, 0, false);
        return;
    }

    try {
        p->preparedTasks.resize(static_cast<size_t>(total));
        p->preparedFlags.assign(static_cast<size_t>(total), 0);
    }
    catch (...) {
        p->prepareFailed = true;
        PostPrepareProgress(p, 0, false);
        return;
    }

    PostPrepareProgress(p, 0, false);

    int workerCount = p->prepareWorkerCount;

    if (workerCount < 1) workerCount = 1;
    if (workerCount > total) workerCount = total;
    if (workerCount > 64) workerCount = 64;

    std::vector<HANDLE> threads;
    threads.reserve(static_cast<size_t>(workerCount));

    for (int i = 0; i < workerCount; ++i) {
        HANDLE h = CreateThread(nullptr, 0, PrepareConvertTaskThreadProc, p, 0, nullptr);

        if (h) {
            threads.push_back(h);
        }
    }

    if (!threads.empty()) {
        WaitForMultipleObjects(static_cast<DWORD>(threads.size()), threads.data(), TRUE, INFINITE);

        for (HANDLE h : threads) {
            CloseHandle(h);
        }
    }
    else {
        ComInitScope com(COINIT_MULTITHREADED);
        ComPtr<IWICImagingFactory> factory;

        if (com.ok()) {
            CoCreateInstance(
                CLSID_WICImagingFactory,
                nullptr,
                CLSCTX_INPROC_SERVER,
                IID_PPV_ARGS(&factory)
            );
        }

        if (factory) {
            PrepareConvertTasksOnCurrentThread(p, factory.Get());
        }
    }

    LONG doneNow = InterlockedCompareExchange(&p->prepareDone, 0, 0);

    if (!IsCancelRequested(p->cancelEvent) && doneNow < total) {
        ComInitScope com(COINIT_MULTITHREADED);
        ComPtr<IWICImagingFactory> factory;

        if (com.ok()) {
            CoCreateInstance(
                CLSID_WICImagingFactory,
                nullptr,
                CLSCTX_INPROC_SERVER,
                IID_PPV_ARGS(&factory)
            );
        }

        if (factory) {
            for (int i = 0; i < total; ++i) {
                if (IsCancelRequested(p->cancelEvent)) {
                    break;
                }

                if (p->preparedFlags[static_cast<size_t>(i)]) {
                    continue;
                }

                ConvertTask task;
                BuildOneConvertTask(p, factory.Get(), i, task);

                if (task.serialLarge) {
                    InterlockedIncrement(&p->prepareLarge);
                }

                p->preparedTasks[static_cast<size_t>(i)] = std::move(task);
                p->preparedFlags[static_cast<size_t>(i)] = 1;

                doneNow = InterlockedIncrement(&p->prepareDone);

                if ((doneNow % 64) == 0 || doneNow == total) {
                    PostPrepareProgress(p, static_cast<int>(doneNow), false);
                }
            }
        }
    }

    doneNow = InterlockedCompareExchange(&p->prepareDone, 0, 0);

    if (IsCancelRequested(p->cancelEvent)) {
        PostPrepareProgress(p, static_cast<int>(doneNow), true);
        return;
    }

    try {
        p->parallelTasks.reserve(static_cast<size_t>(total));
        p->serialTasks.reserve(static_cast<size_t>(InterlockedCompareExchange(&p->prepareLarge, 0, 0)));

        std::unordered_set<std::wstring> outputPaths;
        outputPaths.reserve(static_cast<size_t>(total));

        for (int i = 0; i < total; ++i) {
            if (!p->preparedFlags[static_cast<size_t>(i)]) {
                p->prepareFailed = true;
                continue;
            }

            ConvertTask& task = p->preparedTasks[static_cast<size_t>(i)];

            if (!task.finalPath.empty()) {
                std::wstring desiredPath = task.finalPath;
                bool renamed = false;
                task.finalPath = MakeUniqueOutputPath(desiredPath, outputPaths, &renamed);

                if (task.finalPath.empty()) {
                    task.prepareFailureReason = L"输出路径重复且无法自动生成唯一文件名：";
                    task.prepareFailureReason += desiredPath;
                    task.serialLarge = false;
                }
                else if (renamed) {
                    DebugLogLine(
                        L"[HEIC Converter][输出改名] %s -> %s",
                        desiredPath.c_str(),
                        task.finalPath.c_str()
                    );
                }
            }

            if (task.serialLarge) {
                p->serialTasks.push_back(std::move(task));
            }
            else {
                p->parallelTasks.push_back(std::move(task));
            }
        }
    }
    catch (...) {
        p->prepareFailed = true;
        p->parallelTasks.clear();
        p->serialTasks.clear();
    }

    p->preparedTasks.clear();
    p->preparedTasks.shrink_to_fit();
    p->preparedFlags.clear();
    p->preparedFlags.shrink_to_fit();
}

bool ProcessOneConvertTask(
    ConvertParam* p,
    IWICImagingFactory* factory,
    const ConvertTask& task,
    int tempIndex,
    int x265ThreadLimit
) {
    if (IsCancelRequested(p->cancelEvent)) {
        return false;
    }

    if (task.finalPath.empty()) {
        std::wstring detail = task.prepareFailureReason.empty() ? L"finalPath 为空" : task.prepareFailureReason;

        DebugLogConvertFailure(
            L"准备转换任务",
            task.item.path,
            task.finalPath,
            L"",
            104,
            detail
        );

        AddFailedItem(
            p,
            task.item,
            DebugBuildFailureLogLine(L"准备转换任务", task.finalPath, L"", 104, detail)
        );
        InterlockedIncrement(&p->fail);
        InterlockedIncrement(&p->done);
        PostConvertProgress(p, false);
        return true;
    }

    std::wstring tempPath = MakeTempPath(task.finalPath, tempIndex);
    DeleteFileW(tempPath.c_str());

    int ret = ConvertImageInProcess(
        factory,
        task.item.path,
        tempPath,
        static_cast<float>(p->quality) / 100.0f,
        task.item.isHeic,
        p->cancelEvent,
        task.item.frameChecked && !task.item.isAnimatedOrMultiFrame,
        x265ThreadLimit,
        p->optimalSize
    );

    if (ret == 0) {
        if (IsCancelRequested(p->cancelEvent)) {
            DeleteFileW(tempPath.c_str());
        }
        else if (MoveFileExW(
            tempPath.c_str(),
            task.finalPath.c_str(),
            MOVEFILE_REPLACE_EXISTING
        )) {
            InterlockedIncrement(&p->success);
        }
        else {
            DWORD moveError = GetLastError();

            std::wstring detail = Win32ErrorToText(moveError);

            DebugLogConvertFailure(
                L"移动临时文件到最终路径",
                task.item.path,
                task.finalPath,
                tempPath,
                104,
                detail
            );

            DeleteFileW(tempPath.c_str());
            AddFailedItem(
                p,
                task.item,
                DebugBuildFailureLogLine(L"移动临时文件到最终路径", task.finalPath, tempPath, 104, detail)
            );
            InterlockedIncrement(&p->fail);
        }
    }
    else if (ret == 130) {
        DeleteFileW(tempPath.c_str());
    }
    else {
        std::wstring failureLogLine = DebugTakeLastFailureLogLine();

        if (failureLogLine.empty()) {
            failureLogLine = DebugBuildFailureLogLine(
                L"转换图片",
                task.finalPath,
                tempPath,
                ret,
                L"ConvertImageInProcess 返回失败"
            );
        }

        DebugLogConvertFailure(
            L"转换图片",
            task.item.path,
            task.finalPath,
            tempPath,
            ret,
            L"ConvertImageInProcess 返回失败"
        );

        DeleteFileW(tempPath.c_str());
        AddFailedItem(p, task.item, failureLogLine);
        InterlockedIncrement(&p->fail);
    }

    InterlockedIncrement(&p->done);

    bool canceledNow = IsCancelRequested(p->cancelEvent);
    PostConvertProgress(p, canceledNow);

    return !canceledNow;
}

DWORD WINAPI ConvertWorkerThreadProc(LPVOID param) {
    ConvertParam* p = reinterpret_cast<ConvertParam*>(param);

    ComInitScope com(COINIT_MULTITHREADED);
    if (!com.ok()) {
        return 0;
    }

    ComPtr<IWICImagingFactory> factory;

    HRESULT hr = CoCreateInstance(
        CLSID_WICImagingFactory,
        nullptr,
        CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(&factory)
    );

    if (FAILED(hr) || !factory) {
        return 0;
    }

    int total = static_cast<int>(p->parallelTasks.size());

    for (;;) {
        if (IsCancelRequested(p->cancelEvent)) {
            break;
        }

        LONG idx = InterlockedIncrement(&p->nextIndex) - 1;

        if (idx >= total) {
            break;
        }

        const ConvertTask& task = p->parallelTasks[idx];

        if (!ProcessOneConvertTask(p, factory.Get(), task, static_cast<int>(idx), 1)) {
            break;
        }
    }

    return 0;
}

DWORD WINAPI ConvertManagerThreadProc(LPVOID param) {
    ConvertParam* p = reinterpret_cast<ConvertParam*>(param);

    int optimalCount = NormalizeX265ThreadLimit(GetOptimalWorkerCount());
    p->prepareWorkerCount = optimalCount;
    p->x265ThreadLimit = optimalCount;

    BuildConvertTasksInBackground(p);

    if (p->prepareFailed && !IsCancelRequested(p->cancelEvent)) {
        for (const auto& item : p->sourceItems) {
            AddFailedItem(
                p,
                item,
                DebugBuildFailureLogLine(L"准备转换队列", L"", L"", 104, L"准备转换队列失败")
            );
        }

        InterlockedExchange(&p->done, p->totalCount);
        InterlockedExchange(&p->fail, p->totalCount);
    }

    if (!IsCancelRequested(p->cancelEvent) && !p->prepareFailed) {
        int workerCount = optimalCount;

        if (workerCount > static_cast<int>(p->parallelTasks.size())) {
            workerCount = static_cast<int>(p->parallelTasks.size());
        }

        if (workerCount < 0) workerCount = 0;
        if (workerCount > 64) workerCount = 64;

        p->workerCount = workerCount;

        ConvertStartInfo* info = new ConvertStartInfo;
        info->total = p->totalCount;
        info->parallelCount = static_cast<int>(p->parallelTasks.size());
        info->serialCount = static_cast<int>(p->serialTasks.size());
        info->workerCount = workerCount;
        info->x265ThreadLimit = p->x265ThreadLimit;
        info->mode = p->mode;

        PostOwnedPointerMessage(WM_APP_CONVERT_START, 0, info);

        std::vector<HANDLE> threads;
        threads.reserve(workerCount);

        for (int i = 0; i < workerCount; ++i) {
            HANDLE h = CreateThread(nullptr, 0, ConvertWorkerThreadProc, p, 0, nullptr);

            if (h) {
                threads.push_back(h);
            }
        }

        if (!threads.empty()) {
            WaitForMultipleObjects(static_cast<DWORD>(threads.size()), threads.data(), TRUE, INFINITE);

            for (HANDLE h : threads) {
                CloseHandle(h);
            }
        }
        else if (!p->parallelTasks.empty()) {
            ComInitScope com(COINIT_MULTITHREADED);

            if (com.ok()) {
                ComPtr<IWICImagingFactory> factory;

                HRESULT hr = CoCreateInstance(
                    CLSID_WICImagingFactory,
                    nullptr,
                    CLSCTX_INPROC_SERVER,
                    IID_PPV_ARGS(&factory)
                );

                if (SUCCEEDED(hr) && factory) {
                    for (int i = 0; i < static_cast<int>(p->parallelTasks.size()); ++i) {
                        if (IsCancelRequested(p->cancelEvent)) {
                            break;
                        }

                        if (!ProcessOneConvertTask(p, factory.Get(), p->parallelTasks[i], i, 1)) {
                            break;
                        }
                    }
                }
            }
        }

        if (!IsCancelRequested(p->cancelEvent) && !p->serialTasks.empty()) {
            ComInitScope com(COINIT_MULTITHREADED);

            if (com.ok()) {
                ComPtr<IWICImagingFactory> factory;

                HRESULT hr = CoCreateInstance(
                    CLSID_WICImagingFactory,
                    nullptr,
                    CLSCTX_INPROC_SERVER,
                    IID_PPV_ARGS(&factory)
                );

                if (SUCCEEDED(hr) && factory) {
                    int baseIndex = static_cast<int>(p->parallelTasks.size());

                    for (int i = 0; i < static_cast<int>(p->serialTasks.size()); ++i) {
                        if (IsCancelRequested(p->cancelEvent)) {
                            break;
                        }

                        const ConvertTask& task = p->serialTasks[i];

                        if (!ProcessOneConvertTask(p, factory.Get(), task, baseIndex + i, p->x265ThreadLimit)) {
                            break;
                        }
                    }
                }
            }
        }
    }

    ConvertProgress* done = new ConvertProgress;
    done->done = static_cast<int>(ReadInterlockedLong(&p->done));
    done->total = p->totalCount;
    done->success = static_cast<int>(ReadInterlockedLong(&p->success));
    done->fail = static_cast<int>(ReadInterlockedLong(&p->fail));
    done->wasCanceled = IsCancelRequested(p->cancelEvent);

    if (p->failedLockReady) {
        EnterCriticalSection(&p->failedLock);
        done->failedItems = p->failedItems;
        LeaveCriticalSection(&p->failedLock);
    }

    if (!done->failedItems.empty()) {
        done->failedListWritten = WriteFailedItemsReport(
            p->outRoot,
            done->failedItems,
            done->failedListPath
        );
    }

    PostOwnedPointerMessage(WM_APP_CONVERT_DONE, 0, done);

    if (p->progressLockReady) {
        DeleteCriticalSection(&p->progressLock);
    }

    if (p->failedLockReady) {
        DeleteCriticalSection(&p->failedLock);
    }

    CloseHandleIfValid(p->cancelEvent);
    delete p;
    return 0;
}

void CancelCurrentOperation() {
    if (InterlockedCompareExchange(&g_scanning, 1, 1) == 1) {
        if (g_scanCancelEvent && !IsCancelRequested(g_scanCancelEvent)) {
            SetEvent(g_scanCancelEvent);
            EnableWindow(g_btnCancel, FALSE);
            SetStatus(L"正在取消发现项，请稍候...");
        }
        return;
    }

    if (InterlockedCompareExchange(&g_converting, 1, 1) == 1) {
        if (g_cancelEvent && !IsCancelRequested(g_cancelEvent)) {
            SetEvent(g_cancelEvent);
            EnableWindow(g_btnCancel, FALSE);
            ResetProgressBar();
            SetStatus(L"正在取消，当前正在处理的图片完成后停止...");
        }
    }
}

void StartConvert() {
    if (!g_capabilityOk) {
        SetStatus(L"转换功能不可用：未检测到 libheif 的 x265 HEIC 编码器。");
        return;
    }

    if (g_items.empty()) {
        MessageBoxW(g_hwnd, L"请先添加图片。", L"提示", MB_ICONINFORMATION);
        return;
    }

    std::vector<wchar_t> outBuf(32768);
    GetWindowTextW(g_editOut, outBuf.data(), static_cast<int>(outBuf.size()));

    std::wstring outText = outBuf.data();

    if (outText.find_first_not_of(L" \t\r\n") == std::wstring::npos) {
        MessageBoxW(g_hwnd, L"请选择输出位置。", L"提示", MB_ICONINFORMATION);
        return;
    }

    std::wstring outDir = FullPathOf(outText);

    if (outDir.empty()) {
        MessageBoxW(g_hwnd, L"请选择输出位置。", L"提示", MB_ICONINFORMATION);
        return;
    }

    if (!EnsureDirectory(outDir)) {
        MessageBoxW(g_hwnd, L"无法创建或访问输出位置。", L"错误", MB_ICONERROR);
        return;
    }

    if (InterlockedCompareExchange(&g_converting, 1, 0) != 0) {
        return;
    }

    g_closeAfterConvert = false;

    DebugBeginLogFile(outDir);

    CloseHandleIfValid(g_cancelEvent);

    g_cancelEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);

    if (!g_cancelEvent) {
        InterlockedExchange(&g_converting, 0);
        MessageBoxW(g_hwnd, L"无法创建取消事件。", L"错误", MB_ICONERROR);
        return;
    }

    SetListReadOnly(true);
    EnableMainControls(false, true);
    EnableWindow(g_btnCancel, TRUE);
    SetProgressMarquee(false);

    SendMessageW(g_progress, PBM_SETRANGE32, 0, static_cast<LPARAM>(g_items.size()));
    SendMessageW(g_progress, PBM_SETPOS, 0, 0);

    std::wstring s = L"正在检查第 0/";
    s += std::to_wstring(g_items.size());
    s += L" 个项目，正在准备转换队列...";
    SetStatus(s);

    ConvertParam* p = new ConvertParam;
    InitializeCriticalSection(&p->failedLock);
    p->failedLockReady = true;
    InitializeCriticalSection(&p->progressLock);
    p->progressLockReady = true;

    p->sourceItems = g_items;
    p->outRoot = outDir;
    p->totalCount = static_cast<int>(g_items.size());
    p->quality = g_quality;
    g_optimalSize = g_chkOptimalSize && SendMessageW(g_chkOptimalSize, BM_GETCHECK, 0, 0) == BST_CHECKED;
    p->optimalSize = g_optimalSize;
    p->mode = g_mode;

    if (!DuplicateHandleForWorker(g_cancelEvent, &p->cancelEvent)) {
        if (p->progressLockReady) {
            DeleteCriticalSection(&p->progressLock);
        }

        if (p->failedLockReady) {
            DeleteCriticalSection(&p->failedLock);
        }

        delete p;
        CloseHandleIfValid(g_cancelEvent);
        InterlockedExchange(&g_converting, 0);
        SetListReadOnly(false);
        EnableMainControls(g_capabilityOk);
        EnableWindow(g_btnCancel, FALSE);
        ResetProgressBar();
        SetStatus(L"无法复制取消事件句柄。");
        return;
    }

    HANDLE h = CreateThread(nullptr, 0, ConvertManagerThreadProc, p, 0, nullptr);

    if (h) {
        CloseHandle(h);
    }
    else {
        CloseHandleIfValid(p->cancelEvent);

        if (p->progressLockReady) {
            DeleteCriticalSection(&p->progressLock);
        }

        if (p->failedLockReady) {
            DeleteCriticalSection(&p->failedLock);
        }

        delete p;

        CloseHandleIfValid(g_cancelEvent);

        InterlockedExchange(&g_converting, 0);
        SetListReadOnly(false);
        EnableMainControls(g_capabilityOk);
        EnableWindow(g_btnCancel, FALSE);
        ResetProgressBar();
        SetStatus(L"无法启动转换线程。");
    }
}

#ifndef WM_DPICHANGED
#define WM_DPICHANGED 0x02E0
#endif

const UINT DEFAULT_SCREEN_DPI_COMPAT = 96;

UINT GetSystemDpiCompat() {
    HMODULE user32 = GetModuleHandleW(L"user32.dll");

    if (user32) {
        typedef UINT(WINAPI* GetDpiForSystemProc)();
        GetDpiForSystemProc pGetDpiForSystem = reinterpret_cast<GetDpiForSystemProc>(
            GetProcAddress(user32, "GetDpiForSystem")
            );

        if (pGetDpiForSystem) {
            UINT dpi = pGetDpiForSystem();

            if (dpi > 0) {
                return dpi;
            }
        }
    }

    HDC hdc = GetDC(nullptr);

    if (hdc) {
        int dpi = GetDeviceCaps(hdc, LOGPIXELSX);
        ReleaseDC(nullptr, hdc);

        if (dpi > 0) {
            return static_cast<UINT>(dpi);
        }
    }

    return DEFAULT_SCREEN_DPI_COMPAT;
}

UINT GetWindowDpiCompat(HWND hwnd) {
    HMODULE user32 = GetModuleHandleW(L"user32.dll");

    if (user32) {
        typedef UINT(WINAPI* GetDpiForWindowProc)(HWND);
        GetDpiForWindowProc pGetDpiForWindow = reinterpret_cast<GetDpiForWindowProc>(
            GetProcAddress(user32, "GetDpiForWindow")
            );

        if (pGetDpiForWindow) {
            UINT dpi = pGetDpiForWindow(hwnd);

            if (dpi > 0) {
                return dpi;
            }
        }
    }

    HDC hdc = GetDC(hwnd ? hwnd : nullptr);

    if (hdc) {
        int dpi = GetDeviceCaps(hdc, LOGPIXELSX);
        ReleaseDC(hwnd ? hwnd : nullptr, hdc);

        if (dpi > 0) {
            return static_cast<UINT>(dpi);
        }
    }

    return GetSystemDpiCompat();
}

void EnableDpiAwareness() {
    HMODULE user32 = GetModuleHandleW(L"user32.dll");

    if (user32) {
        typedef BOOL(WINAPI* SetProcessDpiAwarenessContextProc)(HANDLE);
        SetProcessDpiAwarenessContextProc pSetCtx = reinterpret_cast<SetProcessDpiAwarenessContextProc>(
            GetProcAddress(user32, "SetProcessDpiAwarenessContext")
            );

        if (pSetCtx) {
            const HANDLE dpiAwarenessContextPerMonitorAwareV2 = reinterpret_cast<HANDLE>(static_cast<INT_PTR>(-4));

            if (pSetCtx(dpiAwarenessContextPerMonitorAwareV2)) {
                return;
            }
        }
    }

    HMODULE shcore = LoadLibraryW(L"shcore.dll");

    if (shcore) {
        typedef HRESULT(WINAPI* SetProcessDpiAwarenessProc)(int);
        SetProcessDpiAwarenessProc pSetProcessDpiAwareness = reinterpret_cast<SetProcessDpiAwarenessProc>(
            GetProcAddress(shcore, "SetProcessDpiAwareness")
            );

        if (pSetProcessDpiAwareness) {
            const int processPerMonitorDpiAware = 2;

            if (SUCCEEDED(pSetProcessDpiAwareness(processPerMonitorDpiAware))) {
                FreeLibrary(shcore);
                return;
            }
        }

        FreeLibrary(shcore);
    }

    if (user32) {
        typedef BOOL(WINAPI* SetProcessDPIAwareProc)();
        SetProcessDPIAwareProc pSetProcessDPIAware = reinterpret_cast<SetProcessDPIAwareProc>(
            GetProcAddress(user32, "SetProcessDPIAware")
            );

        if (pSetProcessDPIAware) {
            pSetProcessDPIAware();
        }
    }
}

void CreateControls(HWND hwnd) {
    g_btnAddFile = CreateWindowExW(
        0, L"BUTTON", L"添加文件",
        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        0, 0, 0, 0,
        hwnd, reinterpret_cast<HMENU>(IDC_ADD_FILE), g_hInst, nullptr
    );

    g_btnAddDir = CreateWindowExW(
        0, L"BUTTON", L"添加目录",
        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        0, 0, 0, 0,
        hwnd, reinterpret_cast<HMENU>(IDC_ADD_DIR), g_hInst, nullptr
    );

    g_btnDelete = CreateWindowExW(
        0, L"BUTTON", L"删除",
        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        0, 0, 0, 0,
        hwnd, reinterpret_cast<HMENU>(IDC_DELETE), g_hInst, nullptr
    );

    g_labelFileList = CreateWindowExW(
        WS_EX_TRANSPARENT,
        L"STATIC", L"文件列表",
        WS_CHILD | WS_VISIBLE | SS_LEFT,
        0, 0, 0, 0,
        hwnd, reinterpret_cast<HMENU>(IDC_LABEL_FILE_LIST), g_hInst, nullptr
    );

    g_list = CreateWindowExW(
        WS_EX_CLIENTEDGE,
        WC_LISTVIEWW,
        nullptr,
        WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_TABSTOP |
        LVS_REPORT | LVS_OWNERDATA | LVS_SHOWSELALWAYS | LVS_NOCOLUMNHEADER,
        0, 0, 0, 0,
        hwnd, reinterpret_cast<HMENU>(IDC_LIST), g_hInst, nullptr
    );

    if (g_list) {
        SetWindowTheme(g_list, L"Explorer", nullptr);

        DWORD exStyle = LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_LABELTIP | LVS_EX_INFOTIP;
        SendMessageW(g_list, LVM_SETEXTENDEDLISTVIEWSTYLE, exStyle, exStyle);

        LVCOLUMNW column = {};
        column.mask = LVCF_FMT | LVCF_WIDTH | LVCF_TEXT;
        column.fmt = LVCFMT_LEFT;
        column.cx = S(400);
        column.pszText = const_cast<LPWSTR>(L"路径");
        SendMessageW(g_list, LVM_INSERTCOLUMNW, 0, reinterpret_cast<LPARAM>(&column));
        SendMessageW(g_list, LVM_SETITEMCOUNT, 0, 0);
    }

    g_labelQuality = CreateWindowExW(
        WS_EX_TRANSPARENT,
        L"STATIC", L"质量",
        WS_CHILD | WS_VISIBLE | SS_LEFT,
        0, 0, 0, 0,
        hwnd, reinterpret_cast<HMENU>(IDC_LABEL_QUALITY), g_hInst, nullptr
    );

    g_track = CreateWindowExW(
        0, TRACKBAR_CLASSW, nullptr,
        WS_CHILD | WS_VISIBLE | TBS_AUTOTICKS,
        0, 0, 0, 0,
        hwnd, reinterpret_cast<HMENU>(IDC_QUALITY_TRACK), g_hInst, nullptr
    );

    SendMessageW(g_track, TBM_SETRANGE, TRUE, MAKELPARAM(10, 100));
    SendMessageW(g_track, TBM_SETPOS, TRUE, g_quality);
    SendMessageW(g_track, TBM_SETTICFREQ, 10, 0);

    g_editQ = CreateWindowExW(
        WS_EX_CLIENTEDGE,
        L"EDIT",
        L"90",
        WS_CHILD | WS_VISIBLE | ES_NUMBER | ES_CENTER | ES_AUTOHSCROLL,
        0, 0, 0, 0,
        hwnd, reinterpret_cast<HMENU>(IDC_QUALITY_EDIT), g_hInst, nullptr
    );

    SendMessageW(g_editQ, EM_LIMITTEXT, 3, 0);

    g_chkOptimalSize = CreateWindowExW(
        0,
        L"BUTTON",
        L"最优体积",
        WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
        0, 0, 0, 0,
        hwnd, reinterpret_cast<HMENU>(IDC_OPTIMAL_SIZE_CHECK), g_hInst, nullptr
    );

    SendMessageW(g_chkOptimalSize, BM_SETCHECK, g_optimalSize ? BST_CHECKED : BST_UNCHECKED, 0);

    g_labelOutput = CreateWindowExW(
        WS_EX_TRANSPARENT,
        L"STATIC", L"输出位置",
        WS_CHILD | WS_VISIBLE | SS_LEFT,
        0, 0, 0, 0,
        hwnd, reinterpret_cast<HMENU>(IDC_LABEL_OUTPUT), g_hInst, nullptr
    );

    g_editOut = CreateWindowExW(
        WS_EX_CLIENTEDGE,
        L"EDIT",
        L"",
        WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
        0, 0, 0, 0,
        hwnd, reinterpret_cast<HMENU>(IDC_OUTPUT_EDIT), g_hInst, nullptr
    );

    g_btnBrowse = CreateWindowExW(
        0, L"BUTTON", L"选择",
        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        0, 0, 0, 0,
        hwnd, reinterpret_cast<HMENU>(IDC_OUTPUT_BROWSE), g_hInst, nullptr
    );

    g_btnStart = CreateWindowExW(
        0, L"BUTTON", L"开始转换",
        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        0, 0, 0, 0,
        hwnd, reinterpret_cast<HMENU>(IDC_START), g_hInst, nullptr
    );

    g_btnCancel = CreateWindowExW(
        0, L"BUTTON", L"取消",
        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | WS_DISABLED,
        0, 0, 0, 0,
        hwnd, reinterpret_cast<HMENU>(IDC_CANCEL), g_hInst, nullptr
    );

    g_status = CreateWindowExW(
        0,
        STATUSCLASSNAMEW,
        nullptr,
        WS_CHILD | WS_VISIBLE,
        0, 0, 0, 0,
        hwnd, reinterpret_cast<HMENU>(IDC_STATUS), g_hInst, nullptr
    );

    SendMessageW(g_status, SB_SIMPLE, TRUE, 0);
    SendMessageW(g_status, SB_SETTEXTW, SB_SIMPLEID, reinterpret_cast<LPARAM>(L"正在检测 libheif + x265..."));

    g_progress = CreateWindowExW(
        0, PROGRESS_CLASSW, nullptr,
        WS_CHILD | WS_VISIBLE,
        0, 0, 0, 0,
        hwnd, reinterpret_cast<HMENU>(IDC_PROGRESS), g_hInst, nullptr
    );

    g_oldListProc = reinterpret_cast<WNDPROC>(
        SetWindowLongPtrW(g_list, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(ListSubclassProc))
        );

    g_oldQualityEditProc = reinterpret_cast<WNDPROC>(
        SetWindowLongPtrW(g_editQ, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(QualityEditSubclassProc))
        );

    CreateGuiFont();
    UpdateFontsForAll(hwnd);
    LayoutControls(hwnd);
    ApplyCapabilityState();
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE:
        g_dpi = GetWindowDpiCompat(hwnd);

        if (!g_bgBrush) {
            g_bgBrush = CreateSolidBrush(GetSysColor(COLOR_WINDOW));
        }

        CreateControls(hwnd);
        return 0;

    case WM_DPICHANGED:
    {
        g_dpi = HIWORD(wp);

        RECT* suggested = reinterpret_cast<RECT*>(lp);

        SetWindowPos(
            hwnd,
            nullptr,
            suggested->left,
            suggested->top,
            suggested->right - suggested->left,
            suggested->bottom - suggested->top,
            SWP_NOZORDER | SWP_NOACTIVATE
        );

        CreateGuiFont();
        UpdateFontsForAll(hwnd);
        LayoutControls(hwnd);
        return 0;
    }

    case WM_SIZE:
        LayoutControls(hwnd);
        return 0;

    case WM_CTLCOLORSTATIC:
    {
        HDC hdc = reinterpret_cast<HDC>(wp);
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, GetSysColor(COLOR_WINDOWTEXT));
        return reinterpret_cast<LRESULT>(g_bgBrush);
    }

    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case IDC_ADD_FILE:
            ShowAddFilesDialog();
            return 0;

        case IDC_ADD_DIR:
            ShowAddFolderDialog();
            return 0;

        case IDC_DELETE:
            DeleteSelectedItems();
            return 0;

        case IDC_OUTPUT_BROWSE:
            SelectOutputFolder();
            return 0;

        case IDC_OPTIMAL_SIZE_CHECK:
            if (HIWORD(wp) == BN_CLICKED) {
                g_optimalSize = SendMessageW(g_chkOptimalSize, BM_GETCHECK, 0, 0) == BST_CHECKED;
            }
            return 0;

        case IDC_START:
            StartConvert();
            return 0;

        case IDC_CANCEL:
            CancelCurrentOperation();
            return 0;
        }
        break;

    case WM_HSCROLL:
        if (reinterpret_cast<HWND>(lp) == g_track) {
            int pos = static_cast<int>(SendMessageW(g_track, TBM_GETPOS, 0, 0));
            g_quality = pos;

            wchar_t buf[16];
            wsprintfW(buf, L"%d", pos);
            SetWindowTextW(g_editQ, buf);
            return 0;
        }
        break;

    case WM_NOTIFY:
    {
        NMHDR* hdr = reinterpret_cast<NMHDR*>(lp);

        if (hdr && hdr->hwndFrom == g_list && hdr->idFrom == IDC_LIST) {
            switch (hdr->code) {
            case LVN_GETDISPINFOW:
            {
                NMLVDISPINFOW* disp = reinterpret_cast<NMLVDISPINFOW*>(lp);
                int index = disp->item.iItem;

                if ((disp->item.mask & LVIF_TEXT) &&
                    disp->item.pszText &&
                    disp->item.cchTextMax > 0 &&
                    disp->item.iSubItem == 0 &&
                    index >= 0 &&
                    static_cast<size_t>(index) < g_items.size()) {
                    std::wstring displayPath = MakeListDisplayPath(g_items[index].path);
                    lstrcpynW(disp->item.pszText, displayPath.c_str(), disp->item.cchTextMax);
                }

                return 0;
            }

            case LVN_GETINFOTIPW:
            {
                NMLVGETINFOTIPW* tip = reinterpret_cast<NMLVGETINFOTIPW*>(lp);
                int index = tip->iItem;

                if (tip->pszText &&
                    tip->cchTextMax > 0 &&
                    index >= 0 &&
                    static_cast<size_t>(index) < g_items.size()) {
                    lstrcpynW(tip->pszText, g_items[index].path.c_str(), tip->cchTextMax);
                }

                return 0;
            }

            case LVN_ITEMCHANGING:
                if (IsListReadOnlyMode()) {
                    NMLISTVIEW* listView = reinterpret_cast<NMLISTVIEW*>(lp);

                    if ((listView->uChanged & LVIF_STATE) &&
                        ((listView->uNewState ^ listView->uOldState) & (LVIS_SELECTED | LVIS_FOCUSED))) {
                        return TRUE;
                    }
                }
                break;
            }
        }

        break;
    }

    case WM_APP_ADD_BATCH:
    {
        ScanBatch* batch = reinterpret_cast<ScanBatch*>(lp);

        if (batch) {
            if (!batch->items.empty()) {
                g_scanBufferedItems.insert(
                    g_scanBufferedItems.end(),
                    std::make_move_iterator(batch->items.begin()),
                    std::make_move_iterator(batch->items.end())
                );
            }

            g_scanBufferedSkippedAnimated += batch->skippedAnimated;
            delete batch;
        }

        return 0;
    }

    case WM_APP_SCAN_PROGRESS:
    {
        ScanProgress* p = reinterpret_cast<ScanProgress*>(lp);

        if (p) {
            std::wstring s;

            if (p->wasCanceled) {
                s = L"正在取消，已检查 ";
            }
            else {
                s = L"已检查 ";
            }

            s += std::to_wstring(p->checked);
            s += L" 项，已发现 ";
            s += std::to_wstring(p->found);
            s += L" 个，跳过 ";
            s += std::to_wstring(p->skippedAnimated);
            s += L" 个。";

            SetStatus(s);
            delete p;
        }

        return 0;
    }

    case WM_APP_SCAN_DONE:
    {
        bool wasCanceled = wp != 0;

        InterlockedExchange(&g_scanning, 0);

        CloseHandleIfValid(g_scanCancelEvent);

        SetStatus(L"正在刷新文件列表...");
        FlushStatusNow();

        ResetProgressBar();

        if (!g_scanBufferedItems.empty() || g_scanBufferedSkippedAnimated) {
            AddItemsToList(g_scanBufferedItems, g_scanBufferedSkippedAnimated, true);
            g_scanBufferedItems.clear();
            g_scanBufferedSkippedAnimated = 0;
        }
        else {
            RefreshListCount();
        }

        std::wstring s;

        if (wasCanceled) {
            s = L"已取消发现。当前项目：";
        }
        else {
            s = L"就绪。当前项目：";
        }

        s += std::to_wstring(g_items.size());
        s += L" 个";
        SetStatus(s);

        EnableMainControls(g_capabilityOk);
        EnableWindow(g_btnCancel, FALSE);

        if (g_closeAfterScan) {
            DestroyWindow(hwnd);
            return 0;
        }

        return 0;
    }

    case WM_APP_PREPARE_PROGRESS:
    {
        PrepareProgress* p = reinterpret_cast<PrepareProgress*>(lp);

        if (p) {
            if (p->wasCanceled) {
                ResetProgressBar();
            }
            else {
                SendMessageW(g_progress, PBM_SETRANGE32, 0, p->total);
                SendMessageW(g_progress, PBM_SETPOS, p->done, 0);
            }

            std::wstring s;

            if (p->wasCanceled) {
                s = L"正在取消，已检查 ";
            }
            else {
                s = L"正在检查第 ";
            }

            s += std::to_wstring(p->done);
            s += L"/";
            s += std::to_wstring(p->total);
            s += L" 个项目，64MP及以上大图 ";
            s += std::to_wstring(p->large);
            s += L" 个。";

            SetStatus(s);

            delete p;
        }

        return 0;
    }

    case WM_APP_CONVERT_START:
    {
        ConvertStartInfo* info = reinterpret_cast<ConvertStartInfo*>(lp);

        if (info) {
            SendMessageW(g_progress, PBM_SETRANGE32, 0, info->total);
            SendMessageW(g_progress, PBM_SETPOS, 0, 0);

            std::wstring s;

            if (info->mode == MODE_TO_HEIC) {
                s = L"开始转换为 HEIC。普通图片 ";
            }
            else {
                s = L"开始转换为 JPG。普通图片 ";
            }

            s += std::to_wstring(info->parallelCount);
            s += L" 个，并行线程 ";
            s += std::to_wstring(info->workerCount);
            s += L" 个；64MP及以上大图 ";
            s += std::to_wstring(info->serialCount);
            s += L" 个，将逐个转换";

            if (info->mode == MODE_TO_HEIC && info->serialCount > 0) {
                s += L"，单张x265线程上限 ";
                s += std::to_wstring(info->x265ThreadLimit);
                s += L" 个";
            }

            s += L"。";

            SetStatus(s);

            delete info;
        }

        return 0;
    }

    case WM_APP_CONVERT_PROGRESS:
    {
        ConvertProgress* p = reinterpret_cast<ConvertProgress*>(lp);

        if (p) {
            if (p->wasCanceled) {
                ResetProgressBar();
            }
            else {
                SendMessageW(g_progress, PBM_SETPOS, p->done, 0);
            }

            std::wstring s;

            if (p->wasCanceled) {
                s = L"正在取消转换 ";
            }
            else {
                s = L"正在转换 ";
            }

            s += std::to_wstring(p->done);
            s += L"/";
            s += std::to_wstring(p->total);
            s += L"。成功 ";
            s += std::to_wstring(p->success);
            s += L"，失败 ";
            s += std::to_wstring(p->fail);

            SetStatus(s);

            delete p;
        }

        return 0;
    }

    case WM_APP_CONVERT_DONE:
    {
        ConvertProgress* p = reinterpret_cast<ConvertProgress*>(lp);

        int total = 0;
        int done = 0;
        int success = 0;
        int fail = 0;
        bool wasCanceled = false;
        std::vector<FileItem> failedItems;
        std::wstring failedListPath;
        bool failedListWritten = false;

        if (p) {
            total = p->total;
            done = p->done;
            success = p->success;
            fail = p->fail;
            wasCanceled = p->wasCanceled;
            failedItems = std::move(p->failedItems);
            failedListPath = std::move(p->failedListPath);
            failedListWritten = p->failedListWritten;
            delete p;
        }

        InterlockedExchange(&g_converting, 0);

        CloseHandleIfValid(g_cancelEvent);

        if (wasCanceled) {
            ResetProgressBar();
        }
        else {
            SendMessageW(g_progress, PBM_SETPOS, done, 0);
        }

        SetListReadOnly(false);
        EnableMainControls(g_capabilityOk);
        EnableWindow(g_btnCancel, FALSE);

        if (!wasCanceled) {
            g_items.clear();
            g_seen.clear();

            for (auto& item : failedItems) {
                item.path = FullPathOf(item.path);
                std::wstring key = NormalizeKey(item.path);

                if (g_seen.insert(key).second) {
                    g_items.push_back(item);
                }
            }

            RecomputeMode();
        }

        RefreshListCount();

        int notProcessed = total - done;

        if (notProcessed < 0) {
            notProcessed = 0;
        }

        std::wstring statusText;

        if (wasCanceled) {
            statusText = L"已取消。成功 ";
            statusText += std::to_wstring(success);
            statusText += L" 个，失败 ";
            statusText += std::to_wstring(fail);
            statusText += L" 个，未处理 ";
            statusText += std::to_wstring(notProcessed);
            statusText += L" 个。";
        }
        else {
            statusText = L"转换完成。成功 ";
            statusText += std::to_wstring(success);
            statusText += L" 个，失败 ";
            statusText += std::to_wstring(fail);
            statusText += L" 个。";
        }

        std::wstring dialogText = statusText;

        if (!failedItems.empty()) {
            if (failedListWritten) {
                dialogText += L"\r\n\r\n失败源文件列表：";
                dialogText += failedListPath;
            }
            else {
                dialogText += L"\r\n\r\n失败项目文件写入失败。";
            }
        }

        SetStatus(statusText);

        if (g_closeAfterConvert) {
            DestroyWindow(hwnd);
            return 0;
        }

        MessageBoxW(g_hwnd, dialogText.c_str(), wasCanceled ? L"已取消" : L"完成", MB_ICONINFORMATION);
        return 0;
    }

    case WM_CLOSE:
        if (InterlockedCompareExchange(&g_scanning, 0, 0)) {
            g_closeAfterScan = true;
            CancelCurrentOperation();
            SetStatus(L"正在取消发现项，完成后关闭...");
            return 0;
        }

        if (InterlockedCompareExchange(&g_converting, 0, 0)) {
            g_closeAfterConvert = true;
            CancelCurrentOperation();
            SetStatus(L"正在取消，完成当前正在处理的图片后关闭...");
            return 0;
        }

        DestroyWindow(hwnd);
        return 0;

    case WM_DESTROY:
        if (g_scanCancelEvent) {
            SetEvent(g_scanCancelEvent);
            CloseHandleIfValid(g_scanCancelEvent);
        }

        if (g_cancelEvent) {
            SetEvent(g_cancelEvent);
            CloseHandleIfValid(g_cancelEvent);
        }

        if (g_font) {
            DeleteObject(g_font);
            g_font = nullptr;
        }

        if (g_bgBrush) {
            DeleteObject(g_bgBrush);
            g_bgBrush = nullptr;
        }

        PostQuitMessage(0);
        return 0;
    }

    return DefWindowProcW(hwnd, msg, wp, lp);
}

int APIENTRY wWinMain(HINSTANCE hInstance, HINSTANCE, LPWSTR, int nCmdShow) {
    EnableDpiAwareness();

    g_hInst = hInstance;

    OleInitScope ole;

    if (!ole.ok()) {
        MessageBoxW(nullptr, L"OleInitialize 初始化失败。", L"错误", MB_ICONERROR);
        return 1;
    }

    INITCOMMONCONTROLSEX icc = {};
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_BAR_CLASSES | ICC_PROGRESS_CLASS | ICC_STANDARD_CLASSES | ICC_LISTVIEW_CLASSES;
    InitCommonControlsEx(&icc);

    WNDCLASSW wc = {};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = L"HeicWin32GuiClass";
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);

    RegisterClassW(&wc);

    g_dpi = GetSystemDpiCompat();

    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    DWORD exStyle = 0;

    RECT wr = { 0, 0, S(480), S(640) };
    AdjustWindowRectEx(&wr, style, FALSE, exStyle);

    HWND hwnd = CreateWindowExW(
        exStyle,
        wc.lpszClassName,
        L"HEIC Converter",
        style,
        CW_USEDEFAULT,
        CW_USEDEFAULT,
        wr.right - wr.left,
        wr.bottom - wr.top,
        nullptr,
        nullptr,
        hInstance,
        nullptr
    );

    if (!hwnd) return 1;

    g_hwnd = hwnd;

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    MSG msg;

    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    return static_cast<int>(msg.wParam);
}
