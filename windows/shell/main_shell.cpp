#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <wrl.h>
#include "WebView2.h"

#include <atomic>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;

namespace {

constexpr UINT WM_TRAYICON = WM_APP + 1;
constexpr UINT WM_ENGINE_JSON = WM_APP + 2;
constexpr UINT ID_TRAY_SHOW = 1001;
constexpr UINT ID_TRAY_TOGGLE = 1002;
constexpr UINT ID_TRAY_QUIT = 1003;

constexpr wchar_t kClassName[] = L"DriftlessWinShellClass";
constexpr wchar_t kRunRegPath[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t kRunRegName[] = L"DriftlessAudioBridge";

HWND g_hwnd = nullptr;
ComPtr<ICoreWebView2Controller> g_controller;
ComPtr<ICoreWebView2> g_webview;
NOTIFYICONDATAW g_nid{};
bool g_tray_added = false;

std::mutex g_proc_mutex;
PROCESS_INFORMATION g_pi{};
HANDLE g_stdin_write = nullptr;
HANDLE g_stdout_read = nullptr;
std::atomic<bool> g_engine_running{false};
std::thread g_reader_thread;

// Runtime flags mirrored for daemon restarts
bool g_mute_pc = true;
bool g_enable_mic = true;
bool g_allow_fec = true;
bool g_private_mode = false;
int g_bitrate = 192000;
int g_mic_gain = 100;
std::string g_capture_device;
std::string g_mic_device;

std::wstring utf8_to_wide(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    if (n <= 1) return {};
    std::wstring out(static_cast<size_t>(n - 1), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, out.data(), n);
    return out;
}

std::string wide_to_utf8(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, nullptr, 0, nullptr, nullptr);
    if (n <= 1) return {};
    std::string out(static_cast<size_t>(n - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, out.data(), n, nullptr, nullptr);
    return out;
}

std::filesystem::path get_exe_dir() {
    wchar_t buf[MAX_PATH]{};
    GetModuleFileNameW(nullptr, buf, MAX_PATH);
    return std::filesystem::path(buf).parent_path();
}

std::filesystem::path get_wv2_data_dir() {
    PWSTR local_app = nullptr;
    std::filesystem::path dir;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &local_app))) {
        dir = std::filesystem::path(local_app) / L"driftless" / L"webview2";
        CoTaskMemFree(local_app);
    } else {
        dir = get_exe_dir() / L"webview2_data";
    }
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    return dir;
}

bool is_startup_enabled() {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunRegPath, 0, KEY_READ, &key) != ERROR_SUCCESS) {
        return false;
    }
    DWORD type = 0, size = 0;
    bool exists = (RegQueryValueExW(key, kRunRegName, nullptr, &type, nullptr, &size) == ERROR_SUCCESS);
    RegCloseKey(key);
    return exists;
}

void set_startup_enabled(bool enabled) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunRegPath, 0, KEY_SET_VALUE, &key) != ERROR_SUCCESS) {
        return;
    }
    if (enabled) {
        wchar_t exe[MAX_PATH]{};
        GetModuleFileNameW(nullptr, exe, MAX_PATH);
        std::wstring cmd = L"\"" + std::wstring(exe) + L"\"";
        RegSetValueExW(key, kRunRegName, 0, REG_SZ,
                       reinterpret_cast<const BYTE*>(cmd.c_str()),
                       static_cast<DWORD>((cmd.size() + 1) * sizeof(wchar_t)));
    } else {
        RegDeleteValueW(key, kRunRegName);
    }
    RegCloseKey(key);
}

void post_json_to_ui(const std::string& json) {
    if (!g_hwnd) return;
    auto* heap_str = new std::string(json);
    if (!PostMessageW(g_hwnd, WM_ENGINE_JSON, 0, reinterpret_cast<LPARAM>(heap_str))) {
        delete heap_str;
    }
}

void send_stdin_line(const std::string& line) {
    std::lock_guard<std::mutex> lock(g_proc_mutex);
    if (g_stdin_write) {
        std::string payload = line + "\n";
        DWORD written = 0;
        WriteFile(g_stdin_write, payload.c_str(), static_cast<DWORD>(payload.size()), &written, nullptr);
    }
}

void stop_engine() {
    bool was_running = g_engine_running.exchange(false);
    HANDLE h_proc = nullptr;
    {
        std::lock_guard<std::mutex> lock(g_proc_mutex);
        if (g_stdin_write && was_running) {
            const char* cmd = "stop\n";
            DWORD written = 0;
            WriteFile(g_stdin_write, cmd, 5, &written, nullptr);
        }
        h_proc = g_pi.hProcess;
        if (g_stdin_write) { CloseHandle(g_stdin_write); g_stdin_write = nullptr; }
    }
    if (h_proc) {
        if (WaitForSingleObject(h_proc, 2500) == WAIT_TIMEOUT) {
            TerminateProcess(h_proc, 0);
        }
    }
    if (g_reader_thread.joinable()) {
        g_reader_thread.join();
    }
    std::lock_guard<std::mutex> lock(g_proc_mutex);
    if (g_stdout_read) { CloseHandle(g_stdout_read); g_stdout_read = nullptr; }
    if (g_pi.hThread) { CloseHandle(g_pi.hThread); g_pi.hThread = nullptr; }
    if (g_pi.hProcess) { CloseHandle(g_pi.hProcess); g_pi.hProcess = nullptr; }
    post_json_to_ui("{\"event\":\"stopped\"}");
}

void query_devices_async() {
    std::thread([]() {
        auto exe = get_exe_dir() / L"driftless-pc.exe";
        if (!std::filesystem::exists(exe)) return;
        SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
        HANDLE r = nullptr, w = nullptr;
        if (!CreatePipe(&r, &w, &sa, 0)) return;
        SetHandleInformation(r, HANDLE_FLAG_INHERIT, 0);
        STARTUPINFOW si{};
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_HIDE;
        si.hStdOutput = w;
        si.hStdError = w;
        PROCESS_INFORMATION pi{};
        std::wstring cmd = L"\"" + exe.wstring() + L"\" --list-devices";
        if (CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
            CloseHandle(w);
            std::string out;
            char buf[1024];
            DWORD got = 0;
            while (ReadFile(r, buf, sizeof(buf), &got, nullptr) && got > 0) {
                out.append(buf, got);
            }
            WaitForSingleObject(pi.hProcess, 3000);
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
            size_t nl = out.find('\n');
            if (nl != std::string::npos) out.resize(nl);
            while (!out.empty() && out.back() == '\r') out.pop_back();
            if (!out.empty() && out.front() == '{') post_json_to_ui(out);
        } else {
            CloseHandle(w);
        }
        CloseHandle(r);
    }).detach();
}

void start_engine(bool rotate_token = false) {
    stop_engine();

    auto exe = get_exe_dir() / L"driftless-pc.exe";
    if (!std::filesystem::exists(exe)) {
        post_json_to_ui("{\"event\":\"error\",\"message\":\"driftless-pc.exe not found next to shell\"}");
        return;
    }

    std::wstring cmd = L"\"" + exe.wstring() + L"\" --json-status";
    cmd += L" --bitrate " + std::to_wstring(g_bitrate);
    cmd += L" --mic-gain " + std::to_wstring(g_mic_gain);
    if (!g_mute_pc) cmd += L" --no-virtual-sink";
    if (!g_enable_mic) cmd += L" --no-mic";
    if (!g_allow_fec) cmd += L" --no-fec";
    if (g_private_mode) cmd += L" --private";
    if (rotate_token) cmd += L" --rotate-token";
    if (!g_capture_device.empty()) cmd += L" --device \"" + utf8_to_wide(g_capture_device) + L"\"";
    if (!g_mic_device.empty()) cmd += L" --mic-device \"" + utf8_to_wide(g_mic_device) + L"\"";

    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    HANDLE out_r = nullptr, out_w = nullptr;
    HANDLE in_r = nullptr, in_w = nullptr;
    if (!CreatePipe(&out_r, &out_w, &sa, 0)) return;
    if (!CreatePipe(&in_r, &in_w, &sa, 0)) { CloseHandle(out_r); CloseHandle(out_w); return; }
    SetHandleInformation(out_r, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(in_w, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = out_w;
    si.hStdError = out_w;
    si.hStdInput = in_r;

    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        CloseHandle(out_r); CloseHandle(out_w);
        CloseHandle(in_r); CloseHandle(in_w);
        post_json_to_ui("{\"event\":\"error\",\"message\":\"Failed to launch driftless-pc.exe\"}");
        return;
    }

    CloseHandle(out_w);
    CloseHandle(in_r);

    {
        std::lock_guard<std::mutex> lock(g_proc_mutex);
        g_pi = pi;
        g_stdin_write = in_w;
        g_stdout_read = out_r;
    }
    g_engine_running.store(true);

    g_reader_thread = std::thread([out_r]() {
        std::string accum;
        char buf[2048];
        DWORD got = 0;
        while (ReadFile(out_r, buf, sizeof(buf), &got, nullptr) && got > 0) {
            accum.append(buf, got);
            size_t pos = 0;
            while ((pos = accum.find('\n')) != std::string::npos) {
                std::string line = accum.substr(0, pos);
                accum.erase(0, pos + 1);
                while (!line.empty() && line.back() == '\r') line.pop_back();
                if (!line.empty() && line.front() == '{') {
                    post_json_to_ui(line);
                }
            }
        }
    });
}

// Minimal JSON field extractors for tiny UI command payloads
std::string json_get_str(const std::string& json, const std::string& key) {
    std::string needle = "\"" + key + "\":\"";
    size_t pos = json.find(needle);
    if (pos == std::string::npos) return {};
    pos += needle.size();
    size_t end = json.find('"', pos);
    return end == std::string::npos ? std::string{} : json.substr(pos, end - pos);
}

bool json_get_bool(const std::string& json, const std::string& key, bool def) {
    std::string needle = "\"" + key + "\":";
    size_t pos = json.find(needle);
    if (pos == std::string::npos) return def;
    pos += needle.size();
    while (pos < json.size() && json[pos] == ' ') pos++;
    if (json.compare(pos, 4, "true") == 0) return true;
    if (json.compare(pos, 5, "false") == 0) return false;
    return def;
}

int json_get_int(const std::string& json, const std::string& key, int def) {
    std::string needle = "\"" + key + "\":";
    size_t pos = json.find(needle);
    if (pos == std::string::npos) return def;
    pos += needle.size();
    try { return std::stoi(json.substr(pos)); } catch (...) { return def; }
}

void handle_ui_command(const std::string& json) {
    std::string cmd = json_get_str(json, "cmd");
    if (cmd == "init") {
        post_json_to_ui(std::string("{\"event\":\"startup\",\"enabled\":") +
                        (is_startup_enabled() ? "true" : "false") + "}");
        query_devices_async();
        start_engine(false);
    } else if (cmd == "start") {
        start_engine(false);
    } else if (cmd == "stop") {
        stop_engine();
    } else if (cmd == "mute") {
        g_mute_pc = json_get_bool(json, "value", true);
        send_stdin_line(g_mute_pc ? "mute on" : "mute off");
    } else if (cmd == "mic") {
        g_enable_mic = json_get_bool(json, "value", true);
        send_stdin_line(g_enable_mic ? "mic on" : "mic off");
    } else if (cmd == "gain") {
        g_mic_gain = json_get_int(json, "value", 100);
        send_stdin_line("gain " + std::to_string(g_mic_gain));
    } else if (cmd == "set-fec") {
        g_allow_fec = json_get_bool(json, "value", true);
        if (g_engine_running.load()) start_engine(false);
    } else if (cmd == "set-bitrate") {
        g_bitrate = json_get_int(json, "value", 192000);
        if (g_engine_running.load()) start_engine(false);
    } else if (cmd == "set-private") {
        g_private_mode = json_get_bool(json, "value", false);
        if (g_engine_running.load()) start_engine(false);
    } else if (cmd == "rotate-token") {
        start_engine(true);
    } else if (cmd == "set-device") {
        g_capture_device = json_get_str(json, "value");
        if (g_engine_running.load()) start_engine(false);
    } else if (cmd == "set-mic-device") {
        g_mic_device = json_get_str(json, "value");
        if (g_engine_running.load()) start_engine(false);
    } else if (cmd == "set-startup") {
        set_startup_enabled(json_get_bool(json, "value", false));
    } else if (cmd == "minimize") {
        ShowWindow(g_hwnd, SW_MINIMIZE);
    } else if (cmd == "hide") {
        ShowWindow(g_hwnd, SW_HIDE);
    } else if (cmd == "drag") {
        ReleaseCapture();
        SendMessageW(g_hwnd, WM_NCLBUTTONDOWN, HTCAPTION, 0);
    }
}

void init_tray_icon(HWND hwnd, HINSTANCE hInst) {
    g_nid.cbSize = sizeof(g_nid);
    g_nid.hWnd = hwnd;
    g_nid.uID = 1;
    g_nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    g_nid.uCallbackMessage = WM_TRAYICON;
    g_nid.hIcon = static_cast<HICON>(LoadImageW(hInst, MAKEINTRESOURCEW(101), IMAGE_ICON,
                                                 GetSystemMetrics(SM_CXSMICON),
                                                 GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR));
    if (!g_nid.hIcon) g_nid.hIcon = LoadIconW(hInst, MAKEINTRESOURCEW(101));
    wcscpy_s(g_nid.szTip, L"Driftless — Windows Audio Bridge");
    if (Shell_NotifyIconW(NIM_ADD, &g_nid)) {
        g_tray_added = true;
    }
}

void show_tray_menu(HWND hwnd) {
    POINT pt{};
    GetCursorPos(&pt);
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, ID_TRAY_SHOW, L"Open Driftless Studio");
    AppendMenuW(menu, MF_STRING, ID_TRAY_TOGGLE,
                g_engine_running.load() ? L"Stop Audio Bridge" : L"Start Audio Bridge");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, ID_TRAY_QUIT, L"Quit");
    SetForegroundWindow(hwnd);
    TrackPopupMenu(menu, TPM_RIGHTBUTTON | TPM_BOTTOMALIGN, pt.x, pt.y, 0, hwnd, nullptr);
    DestroyMenu(menu);
}

void init_webview2(HWND hwnd) {
    auto data_dir = get_wv2_data_dir();
    CreateCoreWebView2EnvironmentWithOptions(
        nullptr, data_dir.c_str(), nullptr,
        Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
            [hwnd](HRESULT res, ICoreWebView2Environment* env) -> HRESULT {
                if (FAILED(res) || !env) return res;
                return env->CreateCoreWebView2Controller(
                    hwnd,
                    Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                        [hwnd](HRESULT cRes, ICoreWebView2Controller* controller) -> HRESULT {
                            if (FAILED(cRes) || !controller) return cRes;
                            g_controller = controller;
                            g_controller->get_CoreWebView2(&g_webview);

                            RECT rc{};
                            GetClientRect(hwnd, &rc);
                            g_controller->put_Bounds(rc);

                            // Transparent WebView2 background when supported
                            ComPtr<ICoreWebView2Controller2> ctrl2;
                            if (SUCCEEDED(g_controller.As(&ctrl2))) {
                                COREWEBVIEW2_COLOR bg{255, 11, 9, 20};
                                ctrl2->put_DefaultBackgroundColor(bg);
                            }

                            g_webview->add_WebMessageReceived(
                                Callback<ICoreWebView2WebMessageReceivedEventHandler>(
                                    [](ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* args) -> HRESULT {
                                        LPWSTR raw = nullptr;
                                        if (SUCCEEDED(args->TryGetWebMessageAsString(&raw)) && raw) {
                                            handle_ui_command(wide_to_utf8(raw));
                                            CoTaskMemFree(raw);
                                        }
                                        return S_OK;
                                    }).Get(),
                                nullptr);

                            auto ui_path = get_exe_dir() / L"ui" / L"index.html";
                            std::wstring url = L"file:///" + ui_path.wstring();
                            for (auto& ch : url) if (ch == L'\\') ch = L'/';
                            g_webview->Navigate(url.c_str());
                            return S_OK;
                        }).Get());
            }).Get());
}

LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_SIZE:
            if (g_controller) {
                RECT rc{};
                GetClientRect(hwnd, &rc);
                g_controller->put_Bounds(rc);
            }
            return 0;
        case WM_ENGINE_JSON: {
            auto* str = reinterpret_cast<std::string*>(lp);
            if (str) {
                if (g_webview) {
                    g_webview->PostWebMessageAsJson(utf8_to_wide(*str).c_str());
                }
                delete str;
            }
            return 0;
        }
        case WM_TRAYICON:
            if (lp == WM_LBUTTONUP || lp == WM_LBUTTONDBLCLK) {
                ShowWindow(hwnd, SW_RESTORE);
                ShowWindow(hwnd, SW_SHOW);
                SetForegroundWindow(hwnd);
            } else if (lp == WM_RBUTTONUP) {
                show_tray_menu(hwnd);
            }
            return 0;
        case WM_COMMAND:
            switch (LOWORD(wp)) {
                case ID_TRAY_SHOW:
                    ShowWindow(hwnd, SW_SHOW);
                    SetForegroundWindow(hwnd);
                    break;
                case ID_TRAY_TOGGLE:
                    if (g_engine_running.load()) stop_engine();
                    else start_engine(false);
                    break;
                case ID_TRAY_QUIT:
                    DestroyWindow(hwnd);
                    break;
            }
            return 0;
        case WM_DESTROY:
            stop_engine();
            if (g_tray_added) Shell_NotifyIconW(NIM_DELETE, &g_nid);
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = hInst;
    wc.lpszClassName = kClassName;
    wc.hIcon = LoadIconW(hInst, MAKEINTRESOURCEW(101));
    wc.hIconSm = static_cast<HICON>(LoadImageW(hInst, MAKEINTRESOURCEW(101), IMAGE_ICON,
                                               GetSystemMetrics(SM_CXSMICON),
                                               GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR));
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = CreateSolidBrush(RGB(11, 9, 20));
    RegisterClassExW(&wc);

    int w = 1080, h = 680;
    int sx = (GetSystemMetrics(SM_CXSCREEN) - w) / 2;
    int sy = (GetSystemMetrics(SM_CYSCREEN) - h) / 2;

    g_hwnd = CreateWindowExW(
        0, kClassName, L"Driftless",
        WS_POPUP | WS_MINIMIZEBOX | WS_VISIBLE,
        sx, sy, w, h, nullptr, nullptr, hInst, nullptr);

    // Apply Windows 11 rounded corners + dark immersive chrome (gracefully ignored on Win10)
    DWORD corner = 2; // DWMWCP_ROUND
    DwmSetWindowAttribute(g_hwnd, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &corner, sizeof(corner));
    BOOL dark = TRUE;
    DwmSetWindowAttribute(g_hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof(dark));

    init_tray_icon(g_hwnd, hInst);
    init_webview2(g_hwnd);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    CoUninitialize();
    return 0;
}
