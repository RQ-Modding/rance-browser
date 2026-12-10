/* A window's frames: how many it draws, and which GPU draws them and which shows them. Rance
 * Browser, RQ Scene Editor and RQ Map Editor each call these from their loop.
 *
 * Windows draws an OpenGL program on the GPU of its main display, wherever its window goes. On a
 * monitor another GPU drives, every frame is copied from one GPU to the other: on a laptop whose
 * main display is on an external GPU, 2.2 ms a frame from that GPU to the laptop's own panel against
 * 0.3 ms on the main display. A window that drew as fast as it could (VSync is not always held: 290
 * frames a second on a monitor of 100 Hz) sent every one of them across, and on the laptop's panel
 * it showed and answered with a long delay. So the frames are paced to 60 a second at most, or the
 * monitor's refresh rate when lower (frame_pace), a still window waits for the next event and draws
 * two frames a second (frame_event), and the window says when its frames are copied, with the advice
 * RQ MOD's log gives since its 2.69.0: the main display's GPU draws, so on a monitor of that GPU, or
 * with this monitor made the main display, nothing is copied (frame_copied). */
#include <stdio.h>
#include <string.h>
#include <ctype.h>

#include <SDL_opengl.h>
#ifdef _WIN32
#include <SDL_syswm.h>
#include <windows.h>
#endif

#include "core.h"

#define FRAME_FPS 60          /* the most frames a second */
#define FRAME_AWAKE_MS 600    /* frames go on this long after the last event: Dear ImGui's delays (a tooltip's 0.4 s) */
#define FRAME_WAKE_MS 500     /* a still window draws a frame this often: messages that end, files and answers looked at */
#define FRAME_WAKE_TEXT_MS 200   /* ... and this often while a text field takes the keys, so its caret blinks */

static struct frame_gpu gpu = { .display = -1 };
static Uint32 last_event;
static Uint64 last_frame;

/* The adapter of the monitor the window is mostly on (of the main display without a window), as
 * Windows names it, and whether that monitor is the main display. As RQ MOD's
 * win32_ui_monitor_adapter. */
static void monitor_adapter(SDL_Window *win, char *out, int n, bool *on_main)
{
	if (on_main)
		*on_main = false;
	out[0] = '\0';
#ifdef _WIN32
	HMONITOR mon;
	if (win) {
		SDL_SysWMinfo info;
		SDL_VERSION(&info.version);
		if (!SDL_GetWindowWMInfo(win, &info))
			return;
		mon = MonitorFromWindow(info.info.win.window, MONITOR_DEFAULTTONEAREST);
	} else {
		mon = MonitorFromPoint((POINT){ 0, 0 }, MONITOR_DEFAULTTOPRIMARY);
	}
	MONITORINFOEXW mi;
	memset(&mi, 0, sizeof mi);
	mi.cbSize = sizeof mi;
	if (!mon || !GetMonitorInfoW(mon, (MONITORINFO *)&mi))
		return;
	if (on_main)
		*on_main = (mi.dwFlags & MONITORINFOF_PRIMARY) != 0;
	for (DWORD i = 0; i < 64; i++) {
		DISPLAY_DEVICEW dd;
		memset(&dd, 0, sizeof dd);
		dd.cb = sizeof dd;
		if (!EnumDisplayDevicesW(NULL, i, &dd, 0))
			break;
		if (!wcscmp(dd.DeviceName, mi.szDevice)) {
			if (!WideCharToMultiByte(CP_UTF8, 0, dd.DeviceString, -1, out, n, NULL, NULL))
				out[0] = '\0';
			return;
		}
	}
#else
	(void)win;
	(void)n;
#endif
}

/* A GPU's name in lower case without "(r)" and "(tm)", to compare two names of one GPU. */
static void gpu_key(const char *in, char *out, size_t n)
{
	size_t o = 0;
	for (size_t i = 0; in[i] && o + 1 < n; i++)
		out[o++] = (char)tolower((unsigned char)in[i]);
	out[o] = '\0';
	static const char *marks[] = { "(r)", "(tm)" };
	for (int m = 0; m < 2; m++) {
		size_t len = strlen(marks[m]);
		char *p;
		while ((p = strstr(out, marks[m])))
			memmove(p, p + len, strlen(p + len) + 1);
	}
}

/* True when the two names are one GPU, or when either is unknown (nothing to say then). */
static bool gpu_same(const char *a, const char *b)
{
	char ka[128], kb[128];
	if (!a[0] || !b[0])
		return true;
	gpu_key(a, ka, sizeof ka);
	gpu_key(b, kb, sizeof kb);
	return strstr(ka, kb) || strstr(kb, ka);
}

void frame_look(SDL_Window *win)
{
	if (!win)
		return;
	int idx = SDL_GetWindowDisplayIndex(win);
	if (idx < 0 || (idx == gpu.display && gpu.drawn_by[0]))
		return;
	gpu.display = idx;
	if (!gpu.drawn_by[0]) {
		const GLubyte *r = glGetString(GL_RENDERER);
		snprintf(gpu.drawn_by, sizeof gpu.drawn_by, "%s", r ? (const char *)r : "");
		char *slash = strchr(gpu.drawn_by, '/');
		if (slash)
			*slash = '\0';
	}
	SDL_DisplayMode mode;
	gpu.refresh = SDL_GetCurrentDisplayMode(idx, &mode) == 0 ? mode.refresh_rate : 0;
	monitor_adapter(win, gpu.shown_by, sizeof gpu.shown_by, &gpu.on_main);
	monitor_adapter(NULL, gpu.main_gpu, sizeof gpu.main_gpu, NULL);
	gpu.copied = !gpu_same(gpu.drawn_by, gpu.shown_by);
}

const struct frame_gpu *frame_gpu(void)
{
	return &gpu;
}

bool frame_copied(char *line, size_t ln, char *tip, size_t tn)
{
	if (!gpu.copied) {
		if (ln)
			line[0] = '\0';
		if (tn)
			tip[0] = '\0';
		return false;
	}
	snprintf(line, ln, "Frames copied between GPUs");
	int k = snprintf(tip, tn, "This window is drawn by %s and shown by %s, so every frame is copied from one GPU "
	                 "to the other, which costs time each frame.", gpu.drawn_by, gpu.shown_by);
	if (k > 0 && (size_t)k < tn && !gpu.on_main && gpu.main_gpu[0] && gpu_same(gpu.drawn_by, gpu.main_gpu))
		snprintf(tip + k, tn - k, "\nWindows draws OpenGL programs on the GPU of its main display. On a monitor of %s "
		         "nothing is copied. Or make this monitor the main display (Windows' Settings, System, Display) "
		         "and start the program again, and %s should draw it.", gpu.drawn_by, gpu.shown_by);
	return true;
}

void frame_pace(void)
{
	Uint64 f = SDL_GetPerformanceFrequency(), now = SDL_GetPerformanceCounter();
	int fps = gpu.refresh > 0 && gpu.refresh < FRAME_FPS ? gpu.refresh : FRAME_FPS;
	Uint64 step = f / (Uint64)fps;
	if (last_frame && now > last_frame && now - last_frame < step) {
		Uint32 ms = (Uint32)((step - (now - last_frame)) * 1000 / f);
		if (ms)
			SDL_Delay(ms);
		now = SDL_GetPerformanceCounter();
	}
	last_frame = now;
}

int frame_event(SDL_Event *ev, bool may_wait)
{
	int have;
	if (!last_event)
		last_event = SDL_GetTicks();   /* the first frames awake */
	if (may_wait && SDL_GetTicks() - last_event >= FRAME_AWAKE_MS && !igIsAnyMouseDown()) {
		ImGuiIO *io = igGetIO_Nil();
		have = SDL_WaitEventTimeout(ev, io->WantTextInput ? FRAME_WAKE_TEXT_MS : FRAME_WAKE_MS);
	} else {
		have = SDL_PollEvent(ev);
	}
	if (have)
		last_event = SDL_GetTicks();
	return have;
}
