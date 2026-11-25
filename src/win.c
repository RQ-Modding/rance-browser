/* Windows: the folder and save dialogs, the program's own folder, a console for --check, and the
 * settings file beside the program (rance-browser.json: the game folder, the last save folder; an
 * RQ Browser's rq-browser.json is read when it is the only one), and starting the program again on
 * another game. */
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <commdlg.h>
#include <shlobj.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL_syswm.h>

#include "system4.h"
#include "system4/file.h"
#include "cJSON.h"

#include "browser.h"

extern SDL_Window *g_window;

static cJSON *settings;
static char settings_path[1100];

static wchar_t *wide(const char *s)
{
	int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
	wchar_t *w = xmalloc((n > 0 ? n : 1) * sizeof(wchar_t));
	if (n <= 0 || !MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n))
		w[0] = 0;
	return w;
}

static void narrow(const wchar_t *w, char *out, size_t n)
{
	if (!WideCharToMultiByte(CP_UTF8, 0, w, -1, out, (int)n, NULL, NULL))
		out[0] = 0;
}

static HWND owner(void)
{
	SDL_SysWMinfo info;
	SDL_VERSION(&info.version);
	if (g_window && SDL_GetWindowWMInfo(g_window, &info))
		return info.info.win.window;
	return NULL;
}

unsigned long long win_file_stamp(const char *path)
{
	wchar_t *w = wide(path);
	WIN32_FILE_ATTRIBUTE_DATA a;
	BOOL ok = GetFileAttributesExW(w, GetFileExInfoStandard, &a);
	free(w);
	if (!ok || (a.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
		return 0;
	unsigned long long t = ((unsigned long long)a.ftLastWriteTime.dwHighDateTime << 32) | a.ftLastWriteTime.dwLowDateTime;
	unsigned long long size = ((unsigned long long)a.nFileSizeHigh << 32) | a.nFileSizeLow;
	/* the time with the size mixed in, never 0 for a file there */
	return (t ^ (size * 0x9E3779B97F4A7C15ull)) | 1;
}

bool win_temp_dir(char *out, size_t n)
{
	wchar_t w[MAX_PATH + 2];
	DWORD len = GetTempPathW(MAX_PATH + 2, w);
	if (!len || len > MAX_PATH + 1)
		return false;
	if (w[len - 1] == L'\\')
		w[len - 1] = 0;
	narrow(w, out, n);
	return out[0] != 0;
}

bool win_exe_dir(char *out, size_t n)
{
	wchar_t w[MAX_PATH * 2];
	DWORD len = GetModuleFileNameW(NULL, w, MAX_PATH * 2);
	if (!len || len >= MAX_PATH * 2)
		return false;
	wchar_t *slash = wcsrchr(w, L'\\');
	if (slash)
		*slash = 0;
	narrow(w, out, n);
	for (char *p = out; *p; p++)
		if (*p == '\\')
			*p = '/';
	return out[0] != 0;
}

void win_init(void)
{
	CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
	char dir[1024];
	if (!win_exe_dir(dir, sizeof dir))
		return;
	snprintf(settings_path, sizeof settings_path, "%s/rance-browser.json", dir);
	size_t size = 0;
	uint8_t *raw = file_read(settings_path, &size);
	if (!raw) {
		/* RQ Browser, the name before 1.0.0, kept the same settings beside it. */
		char old[1100];
		snprintf(old, sizeof old, "%s/rq-browser.json", dir);
		raw = file_read(old, &size);
	}
	if (raw) {
		char *text = xmalloc(size + 1);
		memcpy(text, raw, size);
		text[size] = 0;
		settings = cJSON_Parse(text);
		free(text);
		free(raw);
	}
	if (!cJSON_IsObject(settings)) {
		cJSON_Delete(settings);
		settings = cJSON_CreateObject();
	}
}

bool win_relaunch(const char *game_dir)
{
	wchar_t exe[MAX_PATH * 2];
	DWORD len = GetModuleFileNameW(NULL, exe, MAX_PATH * 2);
	if (!len || len >= MAX_PATH * 2)
		return false;
	wchar_t *dir = wide(game_dir);
	size_t n = wcslen(exe) + wcslen(dir) + 32;
	wchar_t *cmd = xmalloc(n * sizeof(wchar_t));
	_snwprintf(cmd, n, L"\"%ls\" --game \"%ls\"", exe, dir);
	STARTUPINFOW si = { .cb = sizeof si };
	PROCESS_INFORMATION pi;
	bool ok = CreateProcessW(exe, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi);
	if (ok) {
		CloseHandle(pi.hProcess);
		CloseHandle(pi.hThread);
	}
	free(cmd);
	free(dir);
	return ok;
}

const char *settings_get(const char *key)
{
	cJSON *v = cJSON_GetObjectItemCaseSensitive(settings, key);
	return cJSON_IsString(v) ? v->valuestring : NULL;
}

void settings_set(const char *key, const char *value)
{
	if (!settings || !settings_path[0])
		return;
	cJSON_DeleteItemFromObjectCaseSensitive(settings, key);
	cJSON_AddStringToObject(settings, key, value);
	char *text = cJSON_Print(settings);
	if (text) {
		save_bytes(settings_path, (const uint8_t *)text, strlen(text));
		free(text);
	}
}

void win_last_dir(const char *path)
{
	char dir[1024];
	snprintf(dir, sizeof dir, "%s", path);
	char *a = strrchr(dir, '\\'), *b = strrchr(dir, '/');
	char *s = a > b ? a : b;
	if (s) {
		*s = 0;
		settings_set("save_dir", dir);
	}
}

static int CALLBACK folder_cb(HWND hwnd, UINT msg, LPARAM lp, LPARAM data)
{
	(void)lp;
	if (msg == BFFM_INITIALIZED && data)
		SendMessageW(hwnd, BFFM_SETSELECTIONW, TRUE, data);
	return 0;
}

bool win_pick_folder(const char *title, char *out, size_t n)
{
	wchar_t *wt = wide(title);
	const char *last = settings_get("save_dir");
	wchar_t *wl = last ? wide(last) : NULL;
	BROWSEINFOW bi = { 0 };
	bi.hwndOwner = owner();
	bi.lpszTitle = wt;
	bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
	bi.lpfn = folder_cb;
	bi.lParam = (LPARAM)wl;
	PIDLIST_ABSOLUTE pidl = SHBrowseForFolderW(&bi);
	bool ok = false;
	if (pidl) {
		wchar_t path[MAX_PATH * 2];
		if (SHGetPathFromIDListW(pidl, path)) {
			narrow(path, out, n);
			ok = out[0] != 0;
		}
		CoTaskMemFree(pidl);
	}
	free(wt);
	free(wl);
	if (ok)
		settings_set("save_dir", out);
	return ok;
}

bool win_pick_save(const char *title, const char *name, const char *ext, char *out, size_t n)
{
	wchar_t file[MAX_PATH * 2] = { 0 };
	wchar_t *wn = wide(name), *wt = wide(title), *we = wide(ext);
	wcsncpy(file, wn, MAX_PATH * 2 - 1);
	const char *last = settings_get("save_dir");
	wchar_t *wl = last ? wide(last) : NULL;

	/* "PNG file\0*.png\0All files\0*.*\0\0" */
	wchar_t filter[128];
	int k = swprintf(filter, 64, L"%ls file", we);
	k++;
	k += swprintf(filter + k, 32, L"*.%ls", we);
	k++;
	memcpy(filter + k, L"All files\0*.*\0", 15 * sizeof(wchar_t));

	OPENFILENAMEW of = { 0 };
	of.lStructSize = sizeof of;
	of.hwndOwner = owner();
	of.lpstrFilter = filter;
	of.lpstrFile = file;
	of.nMaxFile = MAX_PATH * 2;
	of.lpstrTitle = wt;
	of.lpstrDefExt = we;
	of.lpstrInitialDir = wl;
	of.Flags = OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST | OFN_EXPLORER;
	bool ok = GetSaveFileNameW(&of) != 0;
	if (ok)
		narrow(file, out, n);
	free(wn);
	free(wt);
	free(we);
	free(wl);
	if (ok)
		win_last_dir(out);
	return ok;
}

bool win_pick_open(const char *title, const char *what, const char *patterns, char *out, size_t n)
{
	wchar_t file[MAX_PATH * 2] = { 0 };
	wchar_t *wt = wide(title), *ww = wide(what), *wp = wide(patterns);
	const char *last = settings_get("open_dir");
	wchar_t *wl = last ? wide(last) : NULL;

	/* "Flash files\0*.aff;*.swf\0All files\0*.*\0\0" */
	wchar_t filter[256];
	int k = swprintf(filter, 100, L"%ls", ww);
	k++;
	k += swprintf(filter + k, 100, L"%ls", wp);
	k++;
	memcpy(filter + k, L"All files\0*.*\0", 15 * sizeof(wchar_t));

	OPENFILENAMEW of = { 0 };
	of.lStructSize = sizeof of;
	of.hwndOwner = owner();
	of.lpstrFilter = filter;
	of.lpstrFile = file;
	of.nMaxFile = MAX_PATH * 2;
	of.lpstrTitle = wt;
	of.lpstrInitialDir = wl;
	of.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST | OFN_EXPLORER;
	bool ok = GetOpenFileNameW(&of) != 0;
	if (ok)
		narrow(file, out, n);
	free(wt);
	free(ww);
	free(wp);
	free(wl);
	if (ok) {
		char dir[1024];
		snprintf(dir, sizeof dir, "%s", out);
		char *a = strrchr(dir, '\\'), *b = strrchr(dir, '/');
		char *s = a > b ? a : b;
		if (s) {
			*s = 0;
			settings_set("open_dir", dir);
		}
	}
	return ok;
}

int natural_cmp(const char *a, const char *b)
{
	while (*a && *b) {
		if (*a >= '0' && *a <= '9' && *b >= '0' && *b <= '9') {
			/* a run of digits by its value: its length without the zeros before it, then the digits */
			const char *x = a, *y = b;
			while (*x == '0')
				x++;
			while (*y == '0')
				y++;
			const char *xe = x, *ye = y;
			while (*xe >= '0' && *xe <= '9')
				xe++;
			while (*ye >= '0' && *ye <= '9')
				ye++;
			if (xe - x != ye - y)
				return (xe - x) < (ye - y) ? -1 : 1;
			int c = strncmp(x, y, xe - x);
			if (c)
				return c;
			a = xe;
			b = ye;
			continue;
		}
		int ca = (unsigned char)*a, cb = (unsigned char)*b;
		if (ca >= 'A' && ca <= 'Z')
			ca += 'a' - 'A';
		if (cb >= 'A' && cb <= 'Z')
			cb += 'a' - 'A';
		if (ca != cb)
			return ca < cb ? -1 : 1;
		a++;
		b++;
	}
	return *a ? 1 : *b ? -1 : 0;
}

static const char *leaf_of(const char *path)
{
	const char *a = strrchr(path, '\\'), *b = strrchr(path, '/');
	const char *s = a > b ? a : b;
	return s ? s + 1 : path;
}

static int cmp_paths(const void *x, const void *y)
{
	const char *a = *(const char *const *)x, *b = *(const char *const *)y;
	int c = natural_cmp(leaf_of(a), leaf_of(b));
	return c ? c : strcmp(a, b);
}

bool win_pick_open_many(const char *title, const char *what, const char *patterns, char ***out, int *n)
{
	*out = NULL;
	*n = 0;
	/* the folder and the names, each ended by a 0, the list by two */
	enum { CHARS = 1 << 16 };
	wchar_t *file = xcalloc(CHARS, sizeof(wchar_t));
	wchar_t *wt = wide(title), *ww = wide(what), *wp = wide(patterns);
	const char *last = settings_get("open_dir");
	wchar_t *wl = last ? wide(last) : NULL;
	wchar_t filter[256];
	int k = swprintf(filter, 100, L"%ls", ww);
	k++;
	k += swprintf(filter + k, 100, L"%ls", wp);
	k++;
	memcpy(filter + k, L"All files\0*.*\0", 15 * sizeof(wchar_t));
	OPENFILENAMEW of = { 0 };
	of.lStructSize = sizeof of;
	of.hwndOwner = owner();
	of.lpstrFilter = filter;
	of.lpstrFile = file;
	of.nMaxFile = CHARS;
	of.lpstrTitle = wt;
	of.lpstrInitialDir = wl;
	of.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST | OFN_EXPLORER | OFN_ALLOWMULTISELECT;
	bool ok = GetOpenFileNameW(&of) != 0;
	if (ok) {
		char dir[2048];
		narrow(file, dir, sizeof dir);
		const wchar_t *p = file + wcslen(file) + 1;
		if (!*p) {
			/* one file: its whole path */
			*out = xmalloc(sizeof **out);
			(*out)[(*n)++] = xstrdup(dir);
			char *s = strrchr(dir, '\\');
			if (s)
				*s = 0;
		} else {
			for (; *p; p += wcslen(p) + 1) {
				char name[1024], full[3100];
				narrow(p, name, sizeof name);
				snprintf(full, sizeof full, "%s%s%s", dir, dir[0] && dir[strlen(dir) - 1] == '\\' ? "" : "\\", name);
				*out = xrealloc(*out, (*n + 1) * sizeof **out);
				(*out)[(*n)++] = xstrdup(full);
			}
		}
		qsort(*out, *n, sizeof **out, cmp_paths);
		settings_set("open_dir", dir);
	}
	free(file);
	free(wt);
	free(ww);
	free(wp);
	free(wl);
	return ok && *n > 0;
}

void win_message(const char *title, const char *text)
{
	wchar_t *wt = wide(title), *wx = wide(text);
	MessageBoxW(owner(), wx, wt, MB_OK | MB_ICONINFORMATION);
	free(wt);
	free(wx);
}

/* --check prints to the console it was started from, unless its output already goes somewhere. */
void win_attach_console(void)
{
	HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
	if (h && h != INVALID_HANDLE_VALUE && GetFileType(h) != FILE_TYPE_UNKNOWN)
		return;
	if (AttachConsole(ATTACH_PARENT_PROCESS)) {
		freopen("CONOUT$", "w", stdout);
		freopen("CONOUT$", "w", stderr);
	}
}
