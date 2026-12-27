/*
 * YtClip - download just a clip (start..end) of a YouTube video.
 * A small native Win32 front-end for yt-dlp + ffmpeg.
 *
 * License: MIT (see LICENSE)
 */
#define UNICODE
#define _UNICODE
#define WINVER 0x0601
#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <shlobj.h>
#include <shellapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#include "version.h"
#include "resource.h"

#ifndef EM_SETCUEBANNER
#define EM_SETCUEBANNER 0x1501
#endif

#define ID_URL     101
#define ID_START   102
#define ID_END     103
#define ID_FOLDER  104
#define ID_BROWSE  105
#define ID_GO      106
#define ID_OPEN    107
#define ID_UPDATE  108
#define ID_LOG     109

#define WM_LOGLINE (WM_APP + 1)
#define WM_DONE    (WM_APP + 2)

/* ---------- localisation (English / Hungarian) ---------- */

enum {
    S_URL, S_URL_HINT, S_START, S_END, S_RANGE_HINT, S_FOLDER, S_BROWSE,
    S_DOWNLOAD, S_CANCEL, S_OPEN, S_UPDATE, S_PICK_FOLDER,
    S_LOG_START, S_LOG_UPDATE, S_DONE, S_FAIL, S_CANCELLED,
    S_ERR_URL, S_ERR_TIME, S_ERR_RANGE, S_ERR_FOLDER, S_ERR_QUOTE,
    S_MISSING_TITLE, S_MISSING, S_LAUNCH_FAIL, S_COUNT
};

static const wchar_t *STR[S_COUNT][2] = {
    [S_URL]          = { L"YouTube link:", L"YouTube link:" },
    [S_URL_HINT]     = { L"Paste the video link here...", L"Illeszd be a videó linkjét..." },
    [S_START]        = { L"Start (e.g. 1:30)", L"Kezdet (pl. 1:30)" },
    [S_END]          = { L"End (e.g. 2:45)", L"Vég (pl. 2:45)" },
    [S_RANGE_HINT]   = { L"Leave both empty to download the whole video.",
                         L"Mindkettőt üresen hagyva az egész videó letöltődik." },
    [S_FOLDER]       = { L"Save to:", L"Célmappa:" },
    [S_BROWSE]       = { L"Browse...", L"Tallózás..." },
    [S_DOWNLOAD]     = { L"Download", L"Letöltés" },
    [S_CANCEL]       = { L"Cancel", L"Mégse" },
    [S_OPEN]         = { L"Open folder", L"Mappa megnyitása" },
    [S_UPDATE]       = { L"Update yt-dlp", L"yt-dlp frissítése" },
    [S_PICK_FOLDER]  = { L"Choose a folder", L"Válaszd ki a célmappát" },
    [S_LOG_START]    = { L"Starting download...", L"Letöltés indul..." },
    [S_LOG_UPDATE]   = { L"Checking for yt-dlp updates...", L"yt-dlp frissítések keresése..." },
    [S_DONE]         = { L"=== Done! ===", L"=== Kész! ===" },
    [S_FAIL]         = { L"=== Failed (exit code: %d) ===", L"=== Hiba (kilépési kód: %d) ===" },
    [S_CANCELLED]    = { L"=== Cancelled ===", L"=== Megszakítva ===" },
    [S_ERR_URL]      = { L"Please enter a valid link (http:// or https://).",
                         L"Adj meg egy érvényes linket (http:// vagy https://)." },
    [S_ERR_TIME]     = { L"Time format: SS, MM:SS or HH:MM:SS (e.g. 1:23 or 00:01:23).",
                         L"Az idő formátuma: SS, MM:SS vagy HH:MM:SS (pl. 1:23 vagy 00:01:23)." },
    [S_ERR_RANGE]    = { L"The end time must be later than the start time.",
                         L"A végének későbbinek kell lennie, mint a kezdetnek." },
    [S_ERR_FOLDER]   = { L"Please choose a destination folder.", L"Válassz célmappát." },
    [S_ERR_QUOTE]    = { L"The link and folder must not contain quotation marks.",
                         L"A link és a mappa nem tartalmazhat idézőjelet." },
    [S_MISSING_TITLE]= { L"Missing component", L"Hiányzó összetevő" },
    [S_MISSING]      = { L"Could not find %s.\n\nPlease reinstall YtClip, or place it in:\n%s",
                         L"Nem található: %s.\n\nTelepítsd újra a YtClip-et, vagy told ide:\n%s" },
    [S_LAUNCH_FAIL]  = { L"ERROR: cannot start yt-dlp (Windows error %lu).",
                         L"HIBA: a yt-dlp nem indítható (Windows hibakód: %lu)." },
};

static int g_hu;
#define T(id) (STR[id][g_hu])

/* ---------- globals ---------- */

static HWND g_url, g_start, g_end, g_folder, g_go, g_open, g_upd, g_log;
static HFONT g_font, g_mono;
static int g_dpi = 96;
#define S(x) MulDiv((x), g_dpi, 96)

static CRITICAL_SECTION g_cs;
static HANDLE g_job = NULL;           /* job object of the running process tree */
static volatile LONG g_cancel = 0;
static int g_busy = 0;                /* 0 idle, 1 downloading, 2 updating     */

/* ---------- helpers ---------- */

static void append_log(const wchar_t *s)
{
    int len = GetWindowTextLengthW(g_log);
    SendMessageW(g_log, EM_SETSEL, len, len);
    SendMessageW(g_log, EM_REPLACESEL, FALSE, (LPARAM)s);
    SendMessageW(g_log, EM_REPLACESEL, FALSE, (LPARAM)L"\r\n");
}

static void trim(wchar_t *s)
{
    size_t n = wcslen(s), i = 0;
    while (n > 0 && iswspace(s[n - 1])) s[--n] = 0;
    while (s[i] && iswspace(s[i])) i++;
    if (i) memmove(s, s + i, (wcslen(s + i) + 1) * sizeof(wchar_t));
}

/* SS, SS.mmm, MM:SS, HH:MM:SS - empty is allowed */
static int valid_time(const wchar_t *t)
{
    int colons = 0;
    if (!*t) return 1;
    for (; *t; t++) {
        if (*t == L':') colons++;
        else if (!((*t >= L'0' && *t <= L'9') || *t == L'.')) return 0;
    }
    return colons <= 2;
}

static double to_seconds(const wchar_t *t)
{
    double v = 0;
    const wchar_t *p = t;
    wchar_t *end;
    for (;;) {
        v = v * 60 + wcstod(p, &end);
        if (*end == L':') { p = end + 1; continue; }
        break;
    }
    return v;
}

static void exe_dir(wchar_t *out, size_t n)
{
    GetModuleFileNameW(NULL, out, (DWORD)n);
    wchar_t *p = wcsrchr(out, L'\\');
    if (p) *p = 0;
}

/* Look for a helper tool: <exe dir>\bin, <exe dir>, PATH, then "<prefix>*.exe" in those dirs. */
static int find_tool(const wchar_t *name, const wchar_t *prefix, wchar_t *out)
{
    wchar_t dir[MAX_PATH], bin[MAX_PATH];
    exe_dir(dir, MAX_PATH);
    _snwprintf(bin, MAX_PATH, L"%s\\bin", dir);
    bin[MAX_PATH - 1] = 0;
    const wchar_t *dirs[2] = { bin, dir };

    for (int i = 0; i < 2; i++)
        if (SearchPathW(dirs[i], name, NULL, MAX_PATH, out, NULL)) return 1;
    if (SearchPathW(NULL, name, NULL, MAX_PATH, out, NULL)) return 1;

    for (int i = 0; i < 2; i++) {
        wchar_t pat[MAX_PATH + 40];
        _snwprintf(pat, MAX_PATH + 40, L"%s\\%s*.exe", dirs[i], prefix);
        pat[MAX_PATH + 39] = 0;
        WIN32_FIND_DATAW fd;
        HANDLE h = FindFirstFileW(pat, &fd);
        if (h != INVALID_HANDLE_VALUE) {
            _snwprintf(out, MAX_PATH, L"%s\\%s", dirs[i], fd.cFileName);
            out[MAX_PATH - 1] = 0;
            FindClose(h);
            return 1;
        }
    }
    return 0;
}

/* remember the last used folder */
static void save_folder(const wchar_t *folder)
{
    HKEY k;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\" APP_NAME, 0, NULL, 0,
                        KEY_SET_VALUE, NULL, &k, NULL) == ERROR_SUCCESS) {
        RegSetValueExW(k, L"LastFolder", 0, REG_SZ, (const BYTE *)folder,
                       (DWORD)((wcslen(folder) + 1) * sizeof(wchar_t)));
        RegCloseKey(k);
    }
}

static int load_folder(wchar_t *out, DWORD cap)
{
    HKEY k;
    int ok = 0;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\" APP_NAME, 0, KEY_QUERY_VALUE, &k) == ERROR_SUCCESS) {
        DWORD sz = cap * sizeof(wchar_t), type = 0;
        if (RegQueryValueExW(k, L"LastFolder", NULL, &type, (BYTE *)out, &sz) == ERROR_SUCCESS
            && type == REG_SZ && out[0]) ok = 1;
        RegCloseKey(k);
    }
    return ok;
}

/* ---------- background thread: run yt-dlp ---------- */

static void emit_line(HWND hwnd, const char *buf, int len)
{
    if (len <= 0) return;
    int wl = MultiByteToWideChar(CP_UTF8, 0, buf, len, NULL, 0);
    wchar_t *w = (wchar_t *)malloc((wl + 1) * sizeof(wchar_t));
    if (!w) return;
    MultiByteToWideChar(CP_UTF8, 0, buf, len, w, wl);
    w[wl] = 0;
    PostMessageW(hwnd, WM_LOGLINE, 0, (LPARAM)w);   /* receiver frees it */
}

typedef struct { HWND hwnd; wchar_t *cmd; } Job;

static DWORD WINAPI worker(LPVOID param)
{
    Job *job = (Job *)param;
    HWND hwnd = job->hwnd;
    DWORD exitCode = (DWORD)-1;
    HANDLE rd = NULL, wr = NULL, nul = INVALID_HANDLE_VALUE, jobObj = NULL;

    SECURITY_ATTRIBUTES sa = { sizeof sa, NULL, TRUE };
    if (!CreatePipe(&rd, &wr, &sa, 0)) goto done;
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    nul = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                      &sa, OPEN_EXISTING, 0, NULL);

    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof si);
    ZeroMemory(&pi, sizeof pi);
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdInput = nul;
    si.hStdOutput = wr;
    si.hStdError = wr;

    if (!CreateProcessW(NULL, job->cmd, NULL, NULL, TRUE,
                        CREATE_NO_WINDOW | CREATE_SUSPENDED, NULL, NULL, &si, &pi)) {
        wchar_t *msg = (wchar_t *)malloc(512 * sizeof(wchar_t));
        if (msg) {
            _snwprintf(msg, 512, T(S_LAUNCH_FAIL), (unsigned long)GetLastError());
            msg[511] = 0;
            PostMessageW(hwnd, WM_LOGLINE, 0, (LPARAM)msg);
        }
        goto done;
    }

    /* put the whole process tree (yt-dlp + ffmpeg) in a job so "Cancel" can kill it all */
    jobObj = CreateJobObjectW(NULL, NULL);
    if (jobObj) {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION li;
        ZeroMemory(&li, sizeof li);
        li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(jobObj, JobObjectExtendedLimitInformation, &li, sizeof li);
        AssignProcessToJobObject(jobObj, pi.hProcess);
        EnterCriticalSection(&g_cs);
        g_job = jobObj;
        LeaveCriticalSection(&g_cs);
    }
    ResumeThread(pi.hThread);
    CloseHandle(wr); wr = NULL;
    CloseHandle(nul); nul = INVALID_HANDLE_VALUE;

    {
        char chunk[1024], line[8192];
        int ll = 0;
        DWORD n;
        while (ReadFile(rd, chunk, sizeof chunk, &n, NULL) && n > 0) {
            for (DWORD i = 0; i < n; i++) {
                char c = chunk[i];
                if (c == '\n' || c == '\r') { emit_line(hwnd, line, ll); ll = 0; }
                else if (ll < (int)sizeof line - 1) line[ll++] = c;
            }
        }
        emit_line(hwnd, line, ll);
    }

    WaitForSingleObject(pi.hProcess, INFINITE);
    GetExitCodeProcess(pi.hProcess, &exitCode);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);

done:
    EnterCriticalSection(&g_cs);
    g_job = NULL;
    LeaveCriticalSection(&g_cs);
    if (jobObj) CloseHandle(jobObj);
    if (rd) CloseHandle(rd);
    if (wr) CloseHandle(wr);
    if (nul != INVALID_HANDLE_VALUE) CloseHandle(nul);
    free(job->cmd);
    free(job);
    PostMessageW(hwnd, WM_DONE, (WPARAM)exitCode, 0);
    return 0;
}

/* ---------- UI state ---------- */

static void set_busy(int kind)
{
    g_busy = kind;
    SetWindowTextW(g_go, kind == 1 ? T(S_CANCEL) : T(S_DOWNLOAD));
    EnableWindow(g_go, kind != 2);
    EnableWindow(g_upd, kind == 0);
}

/* takes ownership of cmd (malloc'ed) */
static void run_job(HWND hwnd, wchar_t *cmd, int kind, const wchar_t *first_line)
{
    Job *job = (Job *)malloc(sizeof *job);
    if (!job) { free(cmd); return; }
    job->hwnd = hwnd;
    job->cmd = cmd;
    InterlockedExchange(&g_cancel, 0);
    SetWindowTextW(g_log, L"");
    append_log(first_line);
    set_busy(kind);
    HANDLE th = CreateThread(NULL, 0, worker, job, 0, NULL);
    if (th) CloseHandle(th);
    else { free(cmd); free(job); set_busy(0); }
}

/* make "ffmpeg" visible to yt-dlp: prepend our dirs to PATH (inherited by the child) */
static void extend_path(const wchar_t *ytdlp, const wchar_t *ffmpeg)
{
    wchar_t d1[MAX_PATH], d2[MAX_PATH];
    wcsncpy(d1, ytdlp, MAX_PATH);  d1[MAX_PATH - 1] = 0;
    wcsncpy(d2, ffmpeg, MAX_PATH); d2[MAX_PATH - 1] = 0;
    wchar_t *p;
    if ((p = wcsrchr(d1, L'\\'))) *p = 0;
    if ((p = wcsrchr(d2, L'\\'))) *p = 0;

    DWORD need = GetEnvironmentVariableW(L"PATH", NULL, 0);
    size_t cap = need + 2 * MAX_PATH + 8;
    wchar_t *old = (wchar_t *)calloc(need + 1, sizeof(wchar_t));
    wchar_t *neu = (wchar_t *)calloc(cap, sizeof(wchar_t));
    if (old && neu) {
        GetEnvironmentVariableW(L"PATH", old, need + 1);
        _snwprintf(neu, cap - 1, L"%s;%s;%s", d1, d2, old);
        SetEnvironmentVariableW(L"PATH", neu);
    }
    free(old);
    free(neu);
}

static int locate_tools(HWND hwnd, wchar_t *ytdlp, wchar_t *ffmpeg, int need_ffmpeg)
{
    wchar_t bin[MAX_PATH], m[2 * MAX_PATH + 200];
    exe_dir(bin, MAX_PATH);
    wcsncat(bin, L"\\bin", MAX_PATH - wcslen(bin) - 1);

    if (!find_tool(L"yt-dlp.exe", L"yt-dlp", ytdlp)) {
        _snwprintf(m, 2 * MAX_PATH + 200, T(S_MISSING), L"yt-dlp.exe", bin);
        MessageBoxW(hwnd, m, T(S_MISSING_TITLE), MB_ICONWARNING);
        return 0;
    }
    if (!find_tool(L"ffmpeg.exe", L"ffmpeg", ffmpeg)) {
        if (need_ffmpeg) {
            _snwprintf(m, 2 * MAX_PATH + 200, T(S_MISSING), L"ffmpeg.exe", bin);
            MessageBoxW(hwnd, m, T(S_MISSING_TITLE), MB_ICONWARNING);
            return 0;
        }
        wcscpy(ffmpeg, ytdlp);
    }
    extend_path(ytdlp, ffmpeg);
    return 1;
}

static void warn(HWND hwnd, const wchar_t *msg)
{
    MessageBoxW(hwnd, msg, APP_NAME, MB_ICONWARNING);
}

static void start_download(HWND hwnd)
{
    wchar_t url[2048], st[64], en[64], folder[MAX_PATH];
    GetWindowTextW(g_url, url, 2048);
    GetWindowTextW(g_start, st, 64);
    GetWindowTextW(g_end, en, 64);
    GetWindowTextW(g_folder, folder, MAX_PATH);
    trim(url); trim(st); trim(en); trim(folder);

    size_t fl = wcslen(folder);   /* a trailing backslash would escape the closing quote */
    while (fl > 0 && (folder[fl - 1] == L'\\' || folder[fl - 1] == L'/')) folder[--fl] = 0;

    if (wcsncmp(url, L"http://", 7) != 0 && wcsncmp(url, L"https://", 8) != 0) { warn(hwnd, T(S_ERR_URL)); return; }
    if (wcschr(url, L'"') || wcschr(folder, L'"')) { warn(hwnd, T(S_ERR_QUOTE)); return; }
    if (!valid_time(st) || !valid_time(en)) { warn(hwnd, T(S_ERR_TIME)); return; }
    if (st[0] && en[0] && to_seconds(en) <= to_seconds(st)) { warn(hwnd, T(S_ERR_RANGE)); return; }
    if (!folder[0]) { warn(hwnd, T(S_ERR_FOLDER)); return; }

    wchar_t ytdlp[MAX_PATH], ffmpeg[MAX_PATH];
    if (!locate_tools(hwnd, ytdlp, ffmpeg, 1)) return;
    save_folder(folder);

    wchar_t section[200] = L"";
    if (st[0] || en[0])
        _snwprintf(section, 200, L" --download-sections \"*%s-%s\" --force-keyframes-at-cuts",
                   st[0] ? st : L"0", en[0] ? en : L"inf");
    section[199] = 0;

    size_t cap = 6000;
    wchar_t *cmd = (wchar_t *)malloc(cap * sizeof(wchar_t));
    if (!cmd) return;
    _snwprintf(cmd, cap - 1,
        L"\"%s\" --encoding utf-8 --newline --no-playlist --no-colors"
        L" -f \"bv*+ba/b\" --merge-output-format mp4%s"
        L" -P \"%s\" -o \"%%(title)s [%%(id)s].%%(ext)s\" \"%s\"",
        ytdlp, section, folder, url);
    cmd[cap - 1] = 0;
    run_job(hwnd, cmd, 1, T(S_LOG_START));
}

static void start_update(HWND hwnd)
{
    wchar_t ytdlp[MAX_PATH], ffmpeg[MAX_PATH];
    if (!locate_tools(hwnd, ytdlp, ffmpeg, 0)) return;
    wchar_t *cmd = (wchar_t *)malloc(1200 * sizeof(wchar_t));
    if (!cmd) return;
    _snwprintf(cmd, 1199, L"\"%s\" --encoding utf-8 --no-colors -U", ytdlp);
    cmd[1199] = 0;
    run_job(hwnd, cmd, 2, T(S_LOG_UPDATE));
}

static void browse_folder(HWND hwnd)
{
    BROWSEINFOW bi;
    ZeroMemory(&bi, sizeof bi);
    bi.hwndOwner = hwnd;
    bi.lpszTitle = T(S_PICK_FOLDER);
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    LPITEMIDLIST pidl = SHBrowseForFolderW(&bi);
    if (pidl) {
        wchar_t path[MAX_PATH];
        if (SHGetPathFromIDListW(pidl, path)) SetWindowTextW(g_folder, path);
        CoTaskMemFree(pidl);
    }
}

/* ---------- window ---------- */

static HWND make(HWND p, const wchar_t *cls, const wchar_t *txt, DWORD style, DWORD ex,
                 int x, int y, int w, int h, int id)
{
    HWND c = CreateWindowExW(ex, cls, txt, WS_CHILD | WS_VISIBLE | style,
                             S(x), S(y), S(w), S(h), p, (HMENU)(INT_PTR)id,
                             GetModuleHandleW(NULL), NULL);
    SendMessageW(c, WM_SETFONT, (WPARAM)g_font, TRUE);
    return c;
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_CREATE: {
        const DWORD EDIT = ES_AUTOHSCROLL | WS_TABSTOP;
        const DWORD CE = WS_EX_CLIENTEDGE;

        make(hwnd, L"STATIC", T(S_URL), 0, 0, 16, 14, 400, 18, 0);
        g_url = make(hwnd, L"EDIT", L"", EDIT, CE, 16, 34, 608, 26, ID_URL);
        SendMessageW(g_url, EM_SETCUEBANNER, TRUE, (LPARAM)T(S_URL_HINT));

        make(hwnd, L"STATIC", T(S_START), 0, 0, 16, 76, 150, 18, 0);
        g_start = make(hwnd, L"EDIT", L"", EDIT, CE, 16, 96, 140, 26, ID_START);
        make(hwnd, L"STATIC", T(S_END), 0, 0, 176, 76, 150, 18, 0);
        g_end = make(hwnd, L"EDIT", L"", EDIT, CE, 176, 96, 140, 26, ID_END);
        make(hwnd, L"STATIC", T(S_RANGE_HINT), 0, 0, 336, 92, 288, 34, 0);

        make(hwnd, L"STATIC", T(S_FOLDER), 0, 0, 16, 138, 400, 18, 0);
        g_folder = make(hwnd, L"EDIT", L"", EDIT, CE, 16, 158, 498, 26, ID_FOLDER);
        make(hwnd, L"BUTTON", T(S_BROWSE), BS_PUSHBUTTON | WS_TABSTOP, 0, 522, 157, 102, 28, ID_BROWSE);

        g_go   = make(hwnd, L"BUTTON", T(S_DOWNLOAD), BS_DEFPUSHBUTTON | WS_TABSTOP, 0, 16, 200, 330, 34, ID_GO);
        g_open = make(hwnd, L"BUTTON", T(S_OPEN),   BS_PUSHBUTTON | WS_TABSTOP, 0, 354, 200, 130, 34, ID_OPEN);
        g_upd  = make(hwnd, L"BUTTON", T(S_UPDATE), BS_PUSHBUTTON | WS_TABSTOP, 0, 492, 200, 132, 34, ID_UPDATE);

        g_log = make(hwnd, L"EDIT", L"",
                     ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL, CE,
                     16, 250, 608, 254, ID_LOG);
        SendMessageW(g_log, WM_SETFONT, (WPARAM)g_mono, TRUE);

        wchar_t dl[MAX_PATH];
        if (!load_folder(dl, MAX_PATH)) {
            if (SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_PROFILE, NULL, 0, dl)))
                wcsncat(dl, L"\\Downloads", MAX_PATH - wcslen(dl) - 1);
            else dl[0] = 0;
        }
        SetWindowTextW(g_folder, dl);
        return 0;
    }
    case DM_GETDEFID:
        return MAKELRESULT(ID_GO, DC_HASDEFID);
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case ID_GO:
            if (g_busy == 1) {
                EnterCriticalSection(&g_cs);
                if (g_job) { InterlockedExchange(&g_cancel, 1); TerminateJobObject(g_job, 1); }
                LeaveCriticalSection(&g_cs);
            } else if (g_busy == 0) start_download(hwnd);
            break;
        case ID_UPDATE: if (g_busy == 0) start_update(hwnd); break;
        case ID_BROWSE: browse_folder(hwnd); break;
        case ID_OPEN: {
            wchar_t f[MAX_PATH];
            GetWindowTextW(g_folder, f, MAX_PATH);
            if (f[0]) ShellExecuteW(hwnd, L"open", f, NULL, NULL, SW_SHOWNORMAL);
            break;
        }
        }
        return 0;
    case WM_LOGLINE:
        append_log((wchar_t *)lp);
        free((void *)lp);
        return 0;
    case WM_DONE: {
        wchar_t b[96];
        set_busy(0);
        if (InterlockedExchange(&g_cancel, 0)) append_log(T(S_CANCELLED));
        else if (wp == 0) append_log(T(S_DONE));
        else {
            _snwprintf(b, 96, T(S_FAIL), (int)wp);
            b[95] = 0;
            append_log(b);
        }
        return 0;
    }
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int WINAPI WinMain(HINSTANCE hi, HINSTANCE hp, LPSTR cmd, int show)
{
    (void)hp; (void)cmd;
    CoInitialize(NULL);
    InitializeCriticalSection(&g_cs);

    g_hu = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_HUNGARIAN;
    HDC dc = GetDC(NULL);
    g_dpi = GetDeviceCaps(dc, LOGPIXELSX);
    ReleaseDC(NULL, dc);

    NONCLIENTMETRICSW ncm;
    ZeroMemory(&ncm, sizeof ncm);
    ncm.cbSize = sizeof ncm;
    if (SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof ncm, &ncm, 0))
        g_font = CreateFontIndirectW(&ncm.lfMessageFont);
    if (!g_font) g_font = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
    g_mono = CreateFontW(-MulDiv(9, g_dpi, 72), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                         OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                         FIXED_PITCH | FF_MODERN, L"Consolas");
    if (!g_mono) g_mono = g_font;

    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof wc);
    wc.cbSize = sizeof wc;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hi;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"YtClipWnd";
    wc.hIcon = (HICON)LoadImageW(hi, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                                 GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), 0);
    wc.hIconSm = (HICON)LoadImageW(hi, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                                   GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
    RegisterClassExW(&wc);

    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT r = { 0, 0, S(640), S(520) };
    AdjustWindowRect(&r, style, FALSE);
    HWND w = CreateWindowExW(0, wc.lpszClassName, APP_NAME L" - YouTube clip downloader", style,
                             CW_USEDEFAULT, CW_USEDEFAULT, r.right - r.left, r.bottom - r.top,
                             NULL, NULL, hi, NULL);
    ShowWindow(w, show);
    UpdateWindow(w);
    SetFocus(g_url);

    MSG m;
    while (GetMessageW(&m, NULL, 0, 0) > 0) {
        /* Ctrl+A in single-line edit controls */
        if (m.message == WM_KEYDOWN && m.wParam == 'A' && (GetKeyState(VK_CONTROL) & 0x8000)) {
            wchar_t cls[16];
            GetClassNameW(m.hwnd, cls, 16);
            if (!wcscmp(cls, L"Edit")) { SendMessageW(m.hwnd, EM_SETSEL, 0, -1); continue; }
        }
        if (!IsDialogMessageW(w, &m)) {
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
    }
    CoUninitialize();
    return (int)m.wParam;
}
