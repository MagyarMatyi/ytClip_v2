/*
 * YtClip Setup - per-user installer / uninstaller (no admin rights needed).
 *
 *  - installs YtClip to  %LOCALAPPDATA%\Programs\YtClip
 *  - downloads yt-dlp and FFmpeg from their official GitHub releases into the
 *    app's private "bin" sub-folder (SHA-256 verified)
 *  - creates Start-menu / optional Desktop shortcuts
 *  - registers an uninstaller (Settings > Apps) - this same exe, run with /uninstall
 *
 * Command line:   ytclip-setup.exe [/S]  [/uninstall]
 *                 /S  silent install (desktop shortcut included, no UI)
 *
 * License: MIT (see LICENSE)
 */
#define UNICODE
#define _UNICODE
#define WINVER 0x0601
#define _WIN32_WINNT 0x0601
#define COBJMACROS
#include <windows.h>
#include <commctrl.h>
#include <shlobj.h>
#include <shellapi.h>
#include <winhttp.h>
#include <wincrypt.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <ctype.h>
#include <string.h>
#include <wchar.h>
#include "version.h"
#include "resource.h"

/* ---------- download sources (official projects) ---------- */
#define URL_YTDLP       L"https://github.com/yt-dlp/yt-dlp/releases/latest/download/yt-dlp.exe"
#define URL_YTDLP_SUMS  L"https://github.com/yt-dlp/yt-dlp/releases/latest/download/SHA2-256SUMS"
#define URL_FFMPEG      L"https://github.com/yt-dlp/FFmpeg-Builds/releases/latest/download/ffmpeg-master-latest-win64-gpl.zip"
#define URL_FFMPEG_SUMS L"https://github.com/yt-dlp/FFmpeg-Builds/releases/latest/download/checksums.sha256"
#define NAME_YTDLP      "yt-dlp.exe"
#define NAME_FFMPEG     "ffmpeg-master-latest-win64-gpl.zip"

#define UNINSTALL_KEY   L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\" APP_NAME

#define ID_INSTALL 201
#define ID_CLOSE   202
#define ID_DESKTOP 203
#define ID_LAUNCH  204
#define ID_PROG    205
#define ID_STATUS  206

#define WM_PROGRESS (WM_APP + 1)   /* wp = permille, lp = malloc'ed status text or 0 */
#define WM_FINISHED (WM_APP + 2)   /* wp = 1 ok / 0 failed, lp = malloc'ed error text or 0 */

/* ---------- localisation ---------- */
enum {
    S_SUBTITLE, S_DESC, S_LOCATION, S_DESKTOP, S_LAUNCH, S_INSTALL, S_CLOSE, S_FINISH, S_RETRY,
    S_READY, S_DONE, S_FAILED, S_CANCEL_ASK, S_CANCELLED,
    S_P_APP, S_P_DL, S_P_VERIFY, S_P_EXTRACT, S_P_SHORTCUTS,
    S_E_DIR, S_E_APP, S_E_NET, S_E_HTTP, S_E_HASH, S_E_NOHASH, S_E_EXTRACT, S_E_DISK, S_E_REG,
    S_U_ASK, S_U_DONE, S_U_LEFT, S_COUNT
};
static const wchar_t *STR[S_COUNT][2] = {
    [S_SUBTITLE]  = { L"Version " APP_VERSION L" - YouTube clip downloader",
                      L"Verzió " APP_VERSION L" - YouTube klip letöltő" },
    [S_DESC]      = { L"This installs YtClip for your user account only (no administrator rights needed).\n"
                      L"Setup will download yt-dlp and FFmpeg (about 230 MB) from their official GitHub releases "
                      L"and keep them in YtClip's private program folder.",
                      L"A YtClip csak a te felhasználói fiókodra települ (nem kell rendszergazdai jog).\n"
                      L"A telepítő letölti a yt-dlp-t és az FFmpeg-et (kb. 230 MB) a hivatalos GitHub kiadásokból, "
                      L"és a YtClip saját programmappájában tárolja őket." },
    [S_LOCATION]  = { L"Install location:", L"Telepítés helye:" },
    [S_DESKTOP]   = { L"Create a desktop shortcut", L"Parancsikon létrehozása az asztalon" },
    [S_LAUNCH]    = { L"Launch YtClip when finished", L"YtClip indítása a telepítés végén" },
    [S_INSTALL]   = { L"Install", L"Telepítés" },
    [S_CLOSE]     = { L"Close", L"Bezárás" },
    [S_FINISH]    = { L"Finish", L"Befejezés" },
    [S_RETRY]     = { L"Retry", L"Újra" },
    [S_READY]     = { L"Ready to install.", L"Készen áll a telepítésre." },
    [S_DONE]      = { L"Installation complete.", L"A telepítés kész." },
    [S_FAILED]    = { L"Installation failed.", L"A telepítés sikertelen." },
    [S_CANCEL_ASK]= { L"Cancel the installation?", L"Megszakítod a telepítést?" },
    [S_CANCELLED] = { L"Installation cancelled.", L"A telepítést megszakítottad." },
    [S_P_APP]     = { L"Installing YtClip...", L"YtClip telepítése..." },
    [S_P_DL]      = { L"Downloading %s...  %.1f / %.1f MB", L"%s letöltése...  %.1f / %.1f MB" },
    [S_P_VERIFY]  = { L"Verifying %s...", L"%s ellenőrzése..." },
    [S_P_EXTRACT] = { L"Unpacking FFmpeg...", L"FFmpeg kicsomagolása..." },
    [S_P_SHORTCUTS]={ L"Creating shortcuts...", L"Parancsikonok létrehozása..." },
    [S_E_DIR]     = { L"Cannot create the folder:\n%s", L"Nem hozható létre a mappa:\n%s" },
    [S_E_APP]     = { L"Cannot write YtClip.exe. If YtClip is running, close it and try again.",
                      L"A YtClip.exe nem írható. Ha a YtClip fut, zárd be, és próbáld újra." },
    [S_E_NET]     = { L"Network error (code %lu) while contacting:\n%s",
                      L"Hálózati hiba (kód: %lu) a kapcsolódáskor:\n%s" },
    [S_E_HTTP]    = { L"The server answered with HTTP %lu for:\n%s",
                      L"A szerver HTTP %lu választ adott erre:\n%s" },
    [S_E_HASH]    = { L"Integrity check failed for %s (SHA-256 mismatch). The file was discarded.",
                      L"Az integritás-ellenőrzés sikertelen: %s (SHA-256 eltérés). A fájlt töröltem." },
    [S_E_NOHASH]  = { L"Could not find the checksum of %s.", L"Nem található ellenőrző összeg ehhez: %s." },
    [S_E_EXTRACT] = { L"Could not unpack FFmpeg (code %lu). If YtClip is running, close it and try again.",
                      L"Az FFmpeg kicsomagolása nem sikerült (kód: %lu). Ha a YtClip fut, zárd be, és próbáld újra." },
    [S_E_DISK]    = { L"Cannot write file:\n%s", L"A fájl nem írható:\n%s" },
    [S_E_REG]     = { L"Could not create shortcuts or register the uninstaller.",
                      L"Nem sikerült a parancsikonok létrehozása vagy az eltávolító regisztrálása." },
    [S_U_ASK]     = { L"Remove YtClip and its downloaded components (yt-dlp, FFmpeg)?\n\n"
                      L"Videos you downloaded will not be touched.",
                      L"Eltávolítod a YtClip-et és a letöltött összetevőit (yt-dlp, FFmpeg)?\n\n"
                      L"A letöltött videóidhoz nem nyúlok." },
    [S_U_DONE]    = { L"YtClip was removed.", L"A YtClip el lett távolítva." },
    [S_U_LEFT]    = { L"Some files could not be removed (is YtClip still running?):\n%s",
                      L"Néhány fájl nem törölhető (fut még a YtClip?):\n%s" },
};
static int g_hu;
#define T(id) (STR[id][g_hu])

/* ---------- globals ---------- */
static HWND g_hwnd, g_desktop, g_launch, g_prog, g_status, g_install, g_close;
static HFONT g_font, g_bold, g_big;
static int g_dpi = 96;
#define S(x) MulDiv((x), g_dpi, 96)
static volatile LONG g_abort = 0;
static int g_installing = 0, g_done = 0;
static HBRUSH g_white;

/* ---------- small helpers ---------- */
static void get_install_dir(wchar_t *out)
{
    wchar_t base[MAX_PATH];
    if (FAILED(SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, SHGFP_TYPE_CURRENT, base)))
        wcscpy(base, L"C:\\Users\\Public");
    _snwprintf(out, MAX_PATH, L"%s\\Programs\\" APP_NAME, base);
    out[MAX_PATH - 1] = 0;
}

static void post_progress(HWND h, int permille, const wchar_t *text)
{
    wchar_t *t = text ? _wcsdup(text) : NULL;
    PostMessageW(h, WM_PROGRESS, (WPARAM)permille, (LPARAM)t);
}

static void set_err(wchar_t *err, size_t n, const wchar_t *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    _vsnwprintf(err, n - 1, fmt, ap);
    va_end(ap);
    err[n - 1] = 0;
}

/* ---------- SHA-256 ---------- */
static int sha256_file(const wchar_t *path, char hex[65])
{
    int ok = 0;
    HCRYPTPROV prov = 0;
    HCRYPTHASH h = 0;
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    BYTE *buf = (BYTE *)malloc(1 << 20);
    if (f == INVALID_HANDLE_VALUE || !buf) goto out;
    if (!CryptAcquireContextW(&prov, NULL, NULL, PROV_RSA_AES, CRYPT_VERIFYCONTEXT)) goto out;
    if (!CryptCreateHash(prov, CALG_SHA_256, 0, 0, &h)) goto out;
    DWORD n;
    while (ReadFile(f, buf, 1 << 20, &n, NULL) && n > 0)
        if (!CryptHashData(h, buf, n, 0)) goto out;
    BYTE d[32];
    DWORD dl = 32;
    if (!CryptGetHashParam(h, HP_HASHVAL, d, &dl, 0) || dl != 32) goto out;
    for (int i = 0; i < 32; i++) sprintf(hex + 2 * i, "%02x", d[i]);
    hex[64] = 0;
    ok = 1;
out:
    if (h) CryptDestroyHash(h);
    if (prov) CryptReleaseContext(prov, 0);
    if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
    free(buf);
    return ok;
}

/* find "<hash>  <name>" in a sha256sum-style listing */
static int lookup_hash(const char *text, const char *name, char out[65])
{
    const char *p = text;
    while (*p) {
        const char *e = strchr(p, '\n');
        size_t len = e ? (size_t)(e - p) : strlen(p);
        if (len > 66) {
            int hexok = 1;
            for (int i = 0; i < 64; i++) if (!isxdigit((unsigned char)p[i])) { hexok = 0; break; }
            if (hexok) {
                const char *q = p + 64;
                while (q < p + len && (*q == ' ' || *q == '\t' || *q == '*')) q++;
                size_t nl = (size_t)(p + len - q);
                while (nl > 0 && (q[nl - 1] == '\r' || q[nl - 1] == ' ')) nl--;
                if (nl == strlen(name) && !strncmp(q, name, nl)) {
                    memcpy(out, p, 64);
                    out[64] = 0;
                    return 1;
                }
            }
        }
        if (!e) break;
        p = e + 1;
    }
    return 0;
}

/* ---------- HTTP download (WinHTTP, follows redirects) ---------- */
typedef struct { HWND hwnd; int p0, p1; const wchar_t *label; } Prog;

/* dest != NULL: save to file with progress; otherwise return body in *mem (NUL-terminated) */
static int http_get(const wchar_t *url, const wchar_t *dest, char **mem, const Prog *pg,
                    wchar_t *err, size_t errn)
{
    int ok = 0;
    HINTERNET ses = NULL, con = NULL, req = NULL;
    HANDLE hf = INVALID_HANDLE_VALUE;
    wchar_t host[256], path[2048];
    char *body = NULL;
    size_t blen = 0, bcap = 0;
    BYTE *chunk = (BYTE *)malloc(65536);
    if (mem) *mem = NULL;
    if (!chunk) goto out;

    URL_COMPONENTS uc;
    ZeroMemory(&uc, sizeof uc);
    uc.dwStructSize = sizeof uc;
    uc.lpszHostName = host;  uc.dwHostNameLength = 256;
    uc.lpszUrlPath = path;   uc.dwUrlPathLength = 2048;
    if (!WinHttpCrackUrl(url, 0, 0, &uc)) { set_err(err, errn, T(S_E_NET), (unsigned long)GetLastError(), url); goto out; }

    ses = WinHttpOpen(L"YtClip-Setup/" APP_VERSION, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                      WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!ses) goto neterr;
    DWORD tls = 0x800;   /* TLS 1.2 (also enables it on older Windows) */
    WinHttpSetOption(ses, WINHTTP_OPTION_SECURE_PROTOCOLS, &tls, sizeof tls);
    WinHttpSetTimeouts(ses, 15000, 15000, 30000, 60000);
    con = WinHttpConnect(ses, host, uc.nPort, 0);
    if (!con) goto neterr;
    req = WinHttpOpenRequest(con, L"GET", path, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                             uc.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0);
    if (!req) goto neterr;
    if (!WinHttpSendRequest(req, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0)) goto neterr;
    if (!WinHttpReceiveResponse(req, NULL)) goto neterr;

    DWORD code = 0, sz = sizeof code;
    WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        WINHTTP_HEADER_NAME_BY_INDEX, &code, &sz, WINHTTP_NO_HEADER_INDEX);
    if (code != 200) { set_err(err, errn, T(S_E_HTTP), (unsigned long)code, url); goto out; }
    DWORD total = 0;
    sz = sizeof total;
    WinHttpQueryHeaders(req, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER,
                        WINHTTP_HEADER_NAME_BY_INDEX, &total, &sz, WINHTTP_NO_HEADER_INDEX);

    if (dest) {
        hf = CreateFileW(dest, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (hf == INVALID_HANDLE_VALUE) { set_err(err, errn, T(S_E_DISK), dest); goto out; }
    }

    DWORD got, tick = 0;
    unsigned long long done = 0;
    for (;;) {
        if (g_abort) goto out;
        if (!WinHttpReadData(req, chunk, 65536, &got)) goto neterr;
        if (got == 0) break;
        if (dest) {
            DWORD w;
            if (!WriteFile(hf, chunk, got, &w, NULL) || w != got) { set_err(err, errn, T(S_E_DISK), dest); goto out; }
        } else {
            if (blen + got + 1 > bcap) {
                bcap = (blen + got + 1) * 2;
                char *nb = (char *)realloc(body, bcap);
                if (!nb) goto out;
                body = nb;
            }
            memcpy(body + blen, chunk, got);
            blen += got;
        }
        done += got;
        if (pg && GetTickCount() - tick > 80) {
            tick = GetTickCount();
            wchar_t txt[200];
            double frac = total ? (double)done / total : 0;
            _snwprintf(txt, 200, T(S_P_DL), pg->label, done / 1048576.0, total / 1048576.0);
            txt[199] = 0;
            post_progress(pg->hwnd, pg->p0 + (int)((pg->p1 - pg->p0) * frac), txt);
        }
    }
    if (!dest) {
        if (!body) body = (char *)calloc(1, 1);
        else body[blen] = 0;
        *mem = body;
        body = NULL;
    }
    ok = 1;
    goto out;
neterr:
    set_err(err, errn, T(S_E_NET), (unsigned long)GetLastError(), url);
out:
    if (hf != INVALID_HANDLE_VALUE) CloseHandle(hf);
    if (req) WinHttpCloseHandle(req);
    if (con) WinHttpCloseHandle(con);
    if (ses) WinHttpCloseHandle(ses);
    free(body);
    free(chunk);
    if (!ok && dest) DeleteFileW(dest);
    return ok;
}

/* download + verify against a published checksum list; result moved to final_path */
static int fetch_verified(const wchar_t *url, const wchar_t *sums_url, const char *hash_name,
                          const wchar_t *final_path, const wchar_t *label, int p0, int p1,
                          HWND hwnd, wchar_t *err, size_t errn)
{
    char *sums = NULL;
    char want[65], got[65];
    wchar_t part[MAX_PATH + 8], wname[128];
    MultiByteToWideChar(CP_UTF8, 0, hash_name, -1, wname, 128);

    if (!http_get(sums_url, NULL, &sums, NULL, err, errn)) return 0;
    int found = lookup_hash(sums, hash_name, want);
    free(sums);
    if (!found) { set_err(err, errn, T(S_E_NOHASH), wname); return 0; }

    _snwprintf(part, MAX_PATH + 8, L"%s.part", final_path);
    part[MAX_PATH + 7] = 0;
    Prog pg = { hwnd, p0, p1 - (p1 - p0) / 10, label };
    if (!http_get(url, part, NULL, &pg, err, errn)) return 0;

    wchar_t txt[160];
    _snwprintf(txt, 160, T(S_P_VERIFY), label);
    txt[159] = 0;
    post_progress(hwnd, p1 - (p1 - p0) / 10, txt);
    if (!sha256_file(part, got) || _stricmp(got, want) != 0) {
        DeleteFileW(part);
        set_err(err, errn, T(S_E_HASH), label);
        return 0;
    }
    if (!MoveFileExW(part, final_path, MOVEFILE_REPLACE_EXISTING)) {
        DeleteFileW(part);
        set_err(err, errn, T(S_E_DISK), final_path);
        return 0;
    }
    return 1;
}

/* ---------- file / process helpers ---------- */
static int delete_tree(const wchar_t *dir)
{
    wchar_t pat[MAX_PATH + 4];
    int ok = 1;
    _snwprintf(pat, MAX_PATH + 4, L"%s\\*", dir);
    pat[MAX_PATH + 3] = 0;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pat, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) continue;
            wchar_t p[MAX_PATH + 4];
            _snwprintf(p, MAX_PATH + 4, L"%s\\%s", dir, fd.cFileName);
            p[MAX_PATH + 3] = 0;
            SetFileAttributesW(p, FILE_ATTRIBUTE_NORMAL);
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                if (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) { if (!RemoveDirectoryW(p)) ok = 0; }
                else if (!delete_tree(p)) ok = 0;
            } else if (!DeleteFileW(p)) ok = 0;
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    if (!RemoveDirectoryW(dir)) ok = 0;
    return ok;
}

static DWORD run_hidden_wait(wchar_t *cmdline)
{
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof si);
    ZeroMemory(&pi, sizeof pi);
    si.cb = sizeof si;
    if (!CreateProcessW(NULL, cmdline, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi))
        return GetLastError() ? GetLastError() : 1;
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return code;
}

static void b64(const BYTE *in, size_t n, wchar_t *out)
{
    static const wchar_t *A = L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t o = 0;
    for (size_t i = 0; i < n; i += 3) {
        unsigned v = in[i] << 16;
        if (i + 1 < n) v |= in[i + 1] << 8;
        if (i + 2 < n) v |= in[i + 2];
        out[o++] = A[(v >> 18) & 63];
        out[o++] = A[(v >> 12) & 63];
        out[o++] = i + 1 < n ? A[(v >> 6) & 63] : L'=';
        out[o++] = i + 2 < n ? A[v & 63] : L'=';
    }
    out[o] = 0;
}

static void ps_escape(const wchar_t *in, wchar_t *out, size_t n)   /* ' -> '' for PowerShell */
{
    size_t o = 0;
    for (; *in && o + 2 < n; in++) { if (*in == L'\'') out[o++] = L'\''; out[o++] = *in; }
    out[o] = 0;
}

/* Extract ffmpeg.exe + ffprobe.exe from the zip into bin_dir (PowerShell, no extra tools needed) */
static DWORD extract_ffmpeg(const wchar_t *zip, const wchar_t *bin_dir)
{
    wchar_t ez[2 * MAX_PATH], ed[2 * MAX_PATH], script[4096];
    ps_escape(zip, ez, 2 * MAX_PATH);
    ps_escape(bin_dir, ed, 2 * MAX_PATH);
    _snwprintf(script, 4095,
        L"$ErrorActionPreference='Stop';"
        L"Add-Type -AssemblyName System.IO.Compression.FileSystem;"
        L"$z=[IO.Compression.ZipFile]::OpenRead('%s');"
        L"try{$n=0;foreach($e in $z.Entries){if($e.FullName -match '/bin/(ffmpeg|ffprobe)\\.exe$'){"
        L"[IO.Compression.ZipFileExtensions]::ExtractToFile($e,(Join-Path '%s' $e.Name),$true);$n++}};"
        L"if($n -ne 2){throw 'missing'}}finally{$z.Dispose()}", ez, ed);
    script[4095] = 0;

    wchar_t *enc = (wchar_t *)malloc((wcslen(script) * 2 * 4 / 3 + 16) * sizeof(wchar_t));
    wchar_t sysdir[MAX_PATH], cmd[MAX_PATH + 2048 + 200];
    if (!enc) return 1;
    b64((const BYTE *)script, wcslen(script) * sizeof(wchar_t), enc);
    GetSystemDirectoryW(sysdir, MAX_PATH);
    _snwprintf(cmd, MAX_PATH + 2048 + 199,
               L"\"%s\\WindowsPowerShell\\v1.0\\powershell.exe\" -NoProfile -NonInteractive"
               L" -ExecutionPolicy Bypass -EncodedCommand %s", sysdir, enc);
    cmd[MAX_PATH + 2048 + 199] = 0;
    free(enc);
    return run_hidden_wait(cmd);
}

static int write_embedded_app(const wchar_t *dest)
{
    HRSRC r = FindResourceW(NULL, MAKEINTRESOURCEW(IDR_APP), RT_RCDATA);
    if (!r) return 0;
    HGLOBAL g = LoadResource(NULL, r);
    DWORD size = SizeofResource(NULL, r);
    const void *data = g ? LockResource(g) : NULL;
    if (!data) return 0;
    wchar_t tmp[MAX_PATH + 8];
    _snwprintf(tmp, MAX_PATH + 8, L"%s.new", dest);
    tmp[MAX_PATH + 7] = 0;
    HANDLE f = CreateFileW(tmp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return 0;
    DWORD w = 0;
    BOOL ok = WriteFile(f, data, size, &w, NULL) && w == size;
    CloseHandle(f);
    if (!ok || !MoveFileExW(tmp, dest, MOVEFILE_REPLACE_EXISTING)) { DeleteFileW(tmp); return 0; }
    return 1;
}

/* ---------- shortcuts / registry ---------- */
static int make_shortcut(const wchar_t *lnk, const wchar_t *target, const wchar_t *workdir)
{
    IShellLinkW *sl = NULL;
    IPersistFile *pf = NULL;
    int ok = 0;
    if (FAILED(CoCreateInstance(&CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, &IID_IShellLinkW, (void **)&sl))) return 0;
    IShellLinkW_SetPath(sl, target);
    IShellLinkW_SetWorkingDirectory(sl, workdir);
    IShellLinkW_SetIconLocation(sl, target, 0);
    IShellLinkW_SetDescription(sl, L"YtClip - YouTube clip downloader");
    if (SUCCEEDED(IShellLinkW_QueryInterface(sl, &IID_IPersistFile, (void **)&pf))) {
        ok = SUCCEEDED(IPersistFile_Save(pf, lnk, TRUE));
        IPersistFile_Release(pf);
    }
    IShellLinkW_Release(sl);
    return ok;
}

static void shortcut_paths(wchar_t *desktop, wchar_t *startmenu)
{
    wchar_t d[MAX_PATH] = L"", s[MAX_PATH] = L"";
    SHGetFolderPathW(NULL, CSIDL_DESKTOPDIRECTORY, NULL, SHGFP_TYPE_CURRENT, d);
    SHGetFolderPathW(NULL, CSIDL_PROGRAMS, NULL, SHGFP_TYPE_CURRENT, s);
    _snwprintf(desktop, MAX_PATH, L"%s\\" APP_NAME L".lnk", d);
    _snwprintf(startmenu, MAX_PATH, L"%s\\" APP_NAME L".lnk", s);
    desktop[MAX_PATH - 1] = startmenu[MAX_PATH - 1] = 0;
}

static void reg_str(HKEY k, const wchar_t *name, const wchar_t *val)
{
    RegSetValueExW(k, name, 0, REG_SZ, (const BYTE *)val, (DWORD)((wcslen(val) + 1) * sizeof(wchar_t)));
}

static unsigned long long dir_size(const wchar_t *dir)
{
    unsigned long long total = 0;
    wchar_t pat[MAX_PATH + 4];
    _snwprintf(pat, MAX_PATH + 4, L"%s\\*", dir);
    pat[MAX_PATH + 3] = 0;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    do {
        if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) continue;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            wchar_t p[MAX_PATH + 4];
            _snwprintf(p, MAX_PATH + 4, L"%s\\%s", dir, fd.cFileName);
            p[MAX_PATH + 3] = 0;
            total += dir_size(p);
        } else total += ((unsigned long long)fd.nFileSizeHigh << 32) | fd.nFileSizeLow;
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return total;
}

static int register_uninstaller(const wchar_t *dir)
{
    HKEY k;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, UNINSTALL_KEY, 0, NULL, 0, KEY_SET_VALUE, NULL, &k, NULL) != ERROR_SUCCESS)
        return 0;
    wchar_t exe[MAX_PATH + 16], un[MAX_PATH + 40];
    _snwprintf(exe, MAX_PATH + 16, L"%s\\ytclip.exe", dir);
    _snwprintf(un, MAX_PATH + 40, L"\"%s\\uninstall.exe\" /uninstall", dir);
    exe[MAX_PATH + 15] = un[MAX_PATH + 39] = 0;
    reg_str(k, L"DisplayName", APP_NAME);
    reg_str(k, L"DisplayVersion", APP_VERSION);
    reg_str(k, L"Publisher", APP_PUBLISHER);
    reg_str(k, L"InstallLocation", dir);
    reg_str(k, L"DisplayIcon", exe);
    reg_str(k, L"UninstallString", un);
    reg_str(k, L"URLInfoAbout", APP_URL);
    DWORD one = 1, kb = (DWORD)(dir_size(dir) / 1024);
    RegSetValueExW(k, L"NoModify", 0, REG_DWORD, (BYTE *)&one, sizeof one);
    RegSetValueExW(k, L"NoRepair", 0, REG_DWORD, (BYTE *)&one, sizeof one);
    RegSetValueExW(k, L"EstimatedSize", 0, REG_DWORD, (BYTE *)&kb, sizeof kb);
    RegCloseKey(k);
    return 1;
}

/* ---------- the installation itself ---------- */
static int do_install(HWND hwnd, int want_desktop, wchar_t *err, size_t errn)
{
    wchar_t dir[MAX_PATH], bin[MAX_PATH], exe[MAX_PATH], tmpzip[MAX_PATH], tmp[MAX_PATH], path[MAX_PATH + 32];
    get_install_dir(dir);
    _snwprintf(bin, MAX_PATH, L"%s\\bin", dir);
    _snwprintf(exe, MAX_PATH, L"%s\\ytclip.exe", dir);
    GetTempPathW(MAX_PATH, tmp);
    _snwprintf(tmpzip, MAX_PATH, L"%sytclip-ffmpeg-%lu.zip", tmp, (unsigned long)GetCurrentProcessId());
    int existed = GetFileAttributesW(dir) != INVALID_FILE_ATTRIBUTES;
    int ok = 0;

    post_progress(hwnd, 0, T(S_P_APP));
    if (SHCreateDirectoryExW(NULL, bin, NULL) != ERROR_SUCCESS && GetFileAttributesW(bin) == INVALID_FILE_ATTRIBUTES) {
        set_err(err, errn, T(S_E_DIR), bin);
        goto fail;
    }
    if (!write_embedded_app(exe)) { set_err(err, errn, T(S_E_APP)); goto fail; }
    if (g_abort) goto fail;

    _snwprintf(path, MAX_PATH + 32, L"%s\\yt-dlp.exe", bin);
    if (!fetch_verified(URL_YTDLP, URL_YTDLP_SUMS, NAME_YTDLP, path, L"yt-dlp", 20, 200, hwnd, err, errn)) goto fail;
    if (g_abort) goto fail;

    if (!fetch_verified(URL_FFMPEG, URL_FFMPEG_SUMS, NAME_FFMPEG, tmpzip, L"FFmpeg", 200, 880, hwnd, err, errn)) goto fail;
    if (g_abort) goto fail;

    post_progress(hwnd, 890, T(S_P_EXTRACT));
    DWORD ec = extract_ffmpeg(tmpzip, bin);
    DeleteFileW(tmpzip);
    if (ec != 0) { set_err(err, errn, T(S_E_EXTRACT), (unsigned long)ec); goto fail; }

    post_progress(hwnd, 950, T(S_P_SHORTCUTS));
    {
        wchar_t self[MAX_PATH], un[MAX_PATH + 24], dsk[MAX_PATH], stm[MAX_PATH];
        GetModuleFileNameW(NULL, self, MAX_PATH);
        _snwprintf(un, MAX_PATH + 24, L"%s\\uninstall.exe", dir);
        CopyFileW(self, un, FALSE);
        shortcut_paths(dsk, stm);
        int a = make_shortcut(stm, exe, dir);
        if (want_desktop) make_shortcut(dsk, exe, dir);
        else DeleteFileW(dsk);
        int b = register_uninstaller(dir);
        if (!a || !b) { set_err(err, errn, T(S_E_REG)); goto fail; }
    }
    post_progress(hwnd, 1000, T(S_DONE));
    ok = 1;
    goto end;
fail:
    DeleteFileW(tmpzip);
    if (!existed) delete_tree(dir);
end:
    return ok;
}

static DWORD WINAPI install_thread(LPVOID p)
{
    HWND hwnd = (HWND)p;
    int want_desktop = (int)SendMessageW(g_desktop, BM_GETCHECK, 0, 0) == BST_CHECKED;
    wchar_t *err = (wchar_t *)calloc(1024, sizeof(wchar_t));
    CoInitialize(NULL);
    int ok = do_install(hwnd, want_desktop, err, 1024);
    CoUninitialize();
    if (ok || !err[0]) { free(err); err = NULL; }
    PostMessageW(hwnd, WM_FINISHED, (WPARAM)ok, (LPARAM)err);
    return 0;
}

/* ---------- uninstall ---------- */
static int path_is_install_dir(const wchar_t *dir)
{
    wchar_t want[MAX_PATH];
    get_install_dir(want);
    return _wcsicmp(dir, want) == 0;
}

static void uninstall_stage2(void)
{
    wchar_t dir[MAX_PATH], dsk[MAX_PATH], stm[MAX_PATH], chk[MAX_PATH + 16];
    get_install_dir(dir);             /* never taken from the command line */
    _snwprintf(chk, MAX_PATH + 16, L"%s\\ytclip.exe", dir);
    int removed = 1;
    Sleep(800);                       /* let stage 1 exit */

    shortcut_paths(dsk, stm);
    DeleteFileW(dsk);
    DeleteFileW(stm);
    RegDeleteKeyW(HKEY_CURRENT_USER, UNINSTALL_KEY);
    RegDeleteKeyW(HKEY_CURRENT_USER, L"Software\\" APP_NAME);

    /* safety: only ever delete the exact install folder, and only if it looks like ours */
    if (path_is_install_dir(dir) && GetFileAttributesW(chk) != INVALID_FILE_ATTRIBUTES) {
        for (int i = 0; i < 15; i++) {
            if (delete_tree(dir)) break;
            Sleep(400);
        }
        removed = GetFileAttributesW(dir) == INVALID_FILE_ATTRIBUTES;
    }
    if (removed) MessageBoxW(NULL, T(S_U_DONE), APP_NAME, MB_ICONINFORMATION);
    else {
        wchar_t m[MAX_PATH + 300];
        _snwprintf(m, MAX_PATH + 299, T(S_U_LEFT), dir);
        m[MAX_PATH + 299] = 0;
        MessageBoxW(NULL, m, APP_NAME, MB_ICONWARNING);
    }

    /* delete this temporary copy of the uninstaller after we exit */
    wchar_t self[MAX_PATH], cmd[MAX_PATH + 100];
    GetModuleFileNameW(NULL, self, MAX_PATH);
    _snwprintf(cmd, MAX_PATH + 99, L"cmd.exe /c ping 127.0.0.1 -n 3 >nul & del /f /q \"%s\"", self);
    cmd[MAX_PATH + 99] = 0;
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof si);
    si.cb = sizeof si;
    if (CreateProcessW(NULL, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
    }
}

static void uninstall_stage1(void)
{
    if (MessageBoxW(NULL, T(S_U_ASK), APP_NAME L" - Uninstall", MB_YESNO | MB_ICONQUESTION) != IDYES) return;
    wchar_t self[MAX_PATH], tmp[MAX_PATH], copy[MAX_PATH + 40], cmd[MAX_PATH + 80];
    GetModuleFileNameW(NULL, self, MAX_PATH);
    GetTempPathW(MAX_PATH, tmp);
    _snwprintf(copy, MAX_PATH + 39, L"%sytclip-uninstall-%lu.exe", tmp, (unsigned long)GetTickCount());
    copy[MAX_PATH + 39] = 0;
    if (!CopyFileW(self, copy, FALSE)) return;
    _snwprintf(cmd, MAX_PATH + 79, L"\"%s\" /uninstall2", copy);
    cmd[MAX_PATH + 79] = 0;
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof si);
    si.cb = sizeof si;
    if (CreateProcessW(NULL, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) {
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
    }
}

/* ---------- installer window ---------- */
static HWND make(HWND p, const wchar_t *cls, const wchar_t *txt, DWORD style, int x, int y, int w, int h, int id)
{
    HWND c = CreateWindowExW(0, cls, txt, WS_CHILD | WS_VISIBLE | style, S(x), S(y), S(w), S(h),
                             p, (HMENU)(INT_PTR)id, GetModuleHandleW(NULL), NULL);
    SendMessageW(c, WM_SETFONT, (WPARAM)g_font, TRUE);
    return c;
}

static void set_status(const wchar_t *t) { SetWindowTextW(g_status, t); }

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_CREATE: {
        wchar_t dir[MAX_PATH], loc[MAX_PATH + 64];
        get_install_dir(dir);

        HWND ic = make(hwnd, L"STATIC", L"", SS_ICON, 20, 16, 48, 48, 0);
        SendMessageW(ic, STM_SETICON, (WPARAM)LoadImageW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(IDI_APP),
                                                         IMAGE_ICON, S(48), S(48), 0), 0);
        HWND t = make(hwnd, L"STATIC", APP_NAME, 0, 80, 14, 420, 30, 0);
        SendMessageW(t, WM_SETFONT, (WPARAM)g_big, TRUE);
        make(hwnd, L"STATIC", T(S_SUBTITLE), 0, 82, 46, 420, 18, 0);
        make(hwnd, L"STATIC", L"", SS_ETCHEDHORZ, 20, 80, 480, 2, 0);
        make(hwnd, L"STATIC", T(S_DESC), 0, 20, 92, 480, 62, 0);

        _snwprintf(loc, MAX_PATH + 63, L"%s  %s", T(S_LOCATION), dir);
        make(hwnd, L"STATIC", loc, SS_PATHELLIPSIS, 20, 160, 480, 18, 0);

        g_desktop = make(hwnd, L"BUTTON", T(S_DESKTOP), BS_AUTOCHECKBOX | WS_TABSTOP, 20, 186, 480, 20, ID_DESKTOP);
        g_launch  = make(hwnd, L"BUTTON", T(S_LAUNCH),  BS_AUTOCHECKBOX | WS_TABSTOP, 20, 208, 480, 20, ID_LAUNCH);
        SendMessageW(g_desktop, BM_SETCHECK, BST_CHECKED, 0);
        SendMessageW(g_launch, BM_SETCHECK, BST_CHECKED, 0);

        g_prog = make(hwnd, PROGRESS_CLASSW, L"", PBS_SMOOTH, 20, 244, 480, 18, ID_PROG);
        SendMessageW(g_prog, PBM_SETRANGE32, 0, 1000);
        g_status = make(hwnd, L"STATIC", T(S_READY), SS_PATHELLIPSIS, 20, 268, 480, 18, ID_STATUS);

        g_install = make(hwnd, L"BUTTON", T(S_INSTALL), BS_DEFPUSHBUTTON | WS_TABSTOP, 316, 298, 100, 30, ID_INSTALL);
        g_close   = make(hwnd, L"BUTTON", T(S_CLOSE), BS_PUSHBUTTON | WS_TABSTOP, 424, 298, 76, 30, ID_CLOSE);
        return 0;
    }
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN:
        SetBkColor((HDC)wp, GetSysColor(COLOR_WINDOW));
        return (LRESULT)g_white;
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case ID_INSTALL:
            if (g_installing) break;
            if (g_done) {                       /* "Finish" */
                if (SendMessageW(g_launch, BM_GETCHECK, 0, 0) == BST_CHECKED) {
                    wchar_t dir[MAX_PATH], exe[MAX_PATH + 16];
                    get_install_dir(dir);
                    _snwprintf(exe, MAX_PATH + 15, L"%s\\ytclip.exe", dir);
                    exe[MAX_PATH + 15] = 0;
                    ShellExecuteW(hwnd, L"open", exe, NULL, dir, SW_SHOWNORMAL);
                }
                DestroyWindow(hwnd);
                break;
            }
            g_installing = 1;
            InterlockedExchange(&g_abort, 0);
            EnableWindow(g_install, FALSE);
            EnableWindow(g_desktop, FALSE);
            EnableWindow(g_launch, FALSE);
            SendMessageW(g_prog, PBM_SETPOS, 0, 0);
            { HANDLE th = CreateThread(NULL, 0, install_thread, hwnd, 0, NULL); if (th) CloseHandle(th); }
            break;
        case ID_CLOSE:
            SendMessageW(hwnd, WM_CLOSE, 0, 0);
            break;
        }
        return 0;
    case WM_PROGRESS:
        SendMessageW(g_prog, PBM_SETPOS, wp, 0);
        if (lp) { set_status((wchar_t *)lp); free((void *)lp); }
        return 0;
    case WM_FINISHED:
        g_installing = 0;
        if (wp) {
            g_done = 1;
            SetWindowTextW(g_install, T(S_FINISH));
            EnableWindow(g_install, TRUE);
            EnableWindow(g_close, FALSE);
            EnableWindow(g_launch, TRUE);
            set_status(T(S_DONE));
            SendMessageW(g_prog, PBM_SETPOS, 1000, 0);
        } else {
            SendMessageW(g_prog, PBM_SETPOS, 0, 0);
            SetWindowTextW(g_install, T(S_RETRY));
            EnableWindow(g_install, TRUE);
            EnableWindow(g_desktop, TRUE);
            EnableWindow(g_launch, TRUE);
            if (g_abort) { set_status(T(S_CANCELLED)); }
            else {
                set_status(T(S_FAILED));
                if (lp) MessageBoxW(hwnd, (wchar_t *)lp, APP_NAME, MB_ICONERROR);
            }
        }
        if (lp) free((void *)lp);
        if (g_abort && wp == 0 && !g_installing && GetPropW(hwnd, L"closing")) DestroyWindow(hwnd);
        return 0;
    case WM_CLOSE:
        if (g_installing) {
            if (MessageBoxW(hwnd, T(S_CANCEL_ASK), APP_NAME, MB_YESNO | MB_ICONQUESTION) == IDYES) {
                InterlockedExchange(&g_abort, 1);
                SetPropW(hwnd, L"closing", (HANDLE)1);   /* close once the worker has stopped */
            }
            return 0;
        }
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        RemovePropW(hwnd, L"closing");
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int WINAPI WinMain(HINSTANCE hi, HINSTANCE hp, LPSTR cmdA, int show)
{
    (void)hp; (void)cmdA;
    g_hu = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_HUNGARIAN;
    const wchar_t *cl = GetCommandLineW();

    if (wcsstr(cl, L"/uninstall2")) { uninstall_stage2(); return 0; }
    if (wcsstr(cl, L"/uninstall"))  { uninstall_stage1(); return 0; }

    if (wcsstr(cl, L" /S") || wcsstr(cl, L" /s") || wcsstr(cl, L" /silent")) {   /* silent mode */
        wchar_t err[1024] = L"";
        CoInitialize(NULL);
        int ok = do_install(NULL, 1, err, 1024);
        CoUninitialize();
        return ok ? 0 : 1;
    }

    INITCOMMONCONTROLSEX icc = { sizeof icc, ICC_PROGRESS_CLASS };
    InitCommonControlsEx(&icc);
    CoInitialize(NULL);

    HDC dc = GetDC(NULL);
    g_dpi = GetDeviceCaps(dc, LOGPIXELSX);
    ReleaseDC(NULL, dc);
    NONCLIENTMETRICSW ncm;
    ZeroMemory(&ncm, sizeof ncm);
    ncm.cbSize = sizeof ncm;
    if (SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof ncm, &ncm, 0)) {
        g_font = CreateFontIndirectW(&ncm.lfMessageFont);
        ncm.lfMessageFont.lfHeight = ncm.lfMessageFont.lfHeight * 18 / 10;
        ncm.lfMessageFont.lfWeight = FW_SEMIBOLD;
        g_big = CreateFontIndirectW(&ncm.lfMessageFont);
    }
    if (!g_font) g_font = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
    if (!g_big) g_big = g_font;
    g_bold = g_font;
    g_white = CreateSolidBrush(GetSysColor(COLOR_WINDOW));

    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof wc);
    wc.cbSize = sizeof wc;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hi;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = g_white;
    wc.lpszClassName = L"YtClipSetup";
    wc.hIcon = (HICON)LoadImageW(hi, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                                 GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), 0);
    wc.hIconSm = (HICON)LoadImageW(hi, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                                   GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
    RegisterClassExW(&wc);

    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT r = { 0, 0, S(520), S(344) };
    AdjustWindowRect(&r, style, FALSE);
    int w = r.right - r.left, h = r.bottom - r.top;
    int x = (GetSystemMetrics(SM_CXSCREEN) - w) / 2, y = (GetSystemMetrics(SM_CYSCREEN) - h) / 2;
    g_hwnd = CreateWindowExW(0, wc.lpszClassName, APP_NAME L" Setup", style, x, y, w, h, NULL, NULL, hi, NULL);
    ShowWindow(g_hwnd, show);
    UpdateWindow(g_hwnd);

    MSG m;
    while (GetMessageW(&m, NULL, 0, 0) > 0) {
        if (!IsDialogMessageW(g_hwnd, &m)) {
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
    }
    CoUninitialize();
    return (int)m.wParam;
}
