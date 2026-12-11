// exe_box_test.cpp - offline test of the proxy's watch of the EXE's modal boxes (ticket 5109, K46): proxy/src/
// proxy_exe_box.cpp, shell/common/vp_exe_box.h. Hand-written. SPDX-License-Identifier: GPL-3.0-or-later
//
// This program is the stand-in host: it plays the EXE. Its main thread is the thread watched (as DllGetGameContext's
// thread is in the game); it shows real MessageBoxes on it (run on a hidden desktop only: test_exe_box.py starts it there,
// COMMON rule 14), and a closer thread presses OK after a set time, the way a player does. Parts:
//   core     Check()'s sequence (open, none, close, replace, title cut at a UTF-8 letter), the block's writer and reader,
//            VpExeBoxTotalMs (closed + open, a stale watch), VpExeBoxPause (base, steps, a box between two steps, no block);
//   live     the product's Start() with VPSHELL_SECTION naming a section made after the start (the watch opens it later);
//            a box on another thread and a plain window on the main thread are not counted; a 1500 ms box on the main
//            thread is (one box, its time within two periods of the true time, the block open while it is up, the title
//            in UTF-8, the open and gone log lines with the box's text); a second box with a non-ASCII title; StopOrderly
//            (the block closed, the counters line);
//   measure  the detection delay and the time error of each box, the cost of one check (EnumThreadWindows + class check).
// Exit code 0 when every check passes, 1 otherwise; "--expect-fail" adds one check that must fail.
#include "proxy_exe_box.h"
#include "vp_exe_box.h"
#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <string>

namespace
{
int g_pass = 0, g_fail = 0;
bool g_verbose = false;
std::string g_log;
CRITICAL_SECTION g_logCs;

#define CHECK(c) Check_((c) ? true : false, #c, __LINE__)
bool Check_(bool ok, const char* what, int line)
{
	if (ok)
		g_pass++;
	else
	{
		g_fail++;
		printf("FAIL line %d: %s\n", line, what);
	}
	return ok;
}

void LogLine(const char* line)
{
	EnterCriticalSection(&g_logCs);
	g_log += line;
	g_log += "\n";
	LeaveCriticalSection(&g_logCs);
	if (g_verbose) printf("    log: %s\n", line);
}

bool LogHas(const char* s)
{
	EnterCriticalSection(&g_logCs);
	const bool r = g_log.find(s) != std::string::npos;
	LeaveCriticalSection(&g_logCs);
	return r;
}

double MsPerTick()
{
	LARGE_INTEGER f;
	QueryPerformanceFrequency(&f);
	return 1000.0 / (double)f.QuadPart;
}

double NowMs()
{
	LARGE_INTEGER q;
	QueryPerformanceCounter(&q);
	return (double)q.QuadPart * MsPerTick();
}

// ---- core ---------------------------------------------------------------------------------------------------------------
void CoreTracker()
{
	using namespace ProxyExeBox;
	const double mpt = 0.1;   // 10 kHz QPC: 1 tick = 0.1 ms
	Tracker t;
	Reset(t, 77, 88, mpt);
	CHECK(t.block.version == VPSHELL_EXEBOX_VERSION && t.block.proxyPid == 77 && t.block.mainTid == 88 &&
	      t.block.method == VPEXEBOX_METHOD_WINDOWS && t.block.everyMs == kEveryMs && t.block.open == 0 && t.box == NULL);
	CHECK(Check(t, NULL, NULL, 1000, mpt) == kNone && t.block.watchQpc == 1000 && t.block.boxes == 0);
	HWND a = (HWND)0x1000, b = (HWND)0x2000;
	CHECK(Check(t, a, "Texture Load Error", 2000, mpt) == kOpened && t.block.open == 1 && t.block.boxes == 1 &&
	      t.block.openQpc == 2000 && strcmp(t.block.title, "Texture Load Error") == 0);
	CHECK(Check(t, a, "ignored", 3000, mpt) == kNone && t.block.open == 1 && t.block.openQpc == 2000);
	CHECK(Check(t, NULL, NULL, 12000, mpt) == kClosed && t.block.open == 0 && t.block.closedTicks == 10000 &&
	      fabs(t.lastMs - 1000.0) < 1e-9 && t.block.lastCloseQpc == 12000 && t.block.openQpc == 0);
	CHECK(Check(t, a, "one", 13000, mpt) == kOpened && t.block.boxes == 2);
	CHECK(Check(t, b, "two", 15000, mpt) == kReplaced && t.block.boxes == 3 && t.block.closedTicks == 12000 &&
	      strcmp(t.block.title, "two") == 0 && t.box == b);
	// a title longer than the block keeps whole UTF-8 letters: 62 x 'a' then a 2-byte letter (bytes 62, 63) is cut before it
	std::string longTitle(62, 'a');
	longTitle += "\xC3\xA4xyz";
	Check(t, NULL, NULL, 16000, mpt);
	CHECK(Check(t, a, longTitle.c_str(), 17000, mpt) == kOpened && strlen(t.block.title) == 62);
	CHECK(Check(t, a, NULL, 17500, mpt) == kNone);
}

void CoreBlock()
{
	VPShellExeBox blk;
	memset(&blk, 0, sizeof(blk));
	VPShellExeBox out;
	CHECK(!VpExeBoxRead(&blk, out));    // never written
	CHECK(!VpExeBoxRead(NULL, out));
	VPShellExeBox src;
	memset(&src, 0, sizeof(src));
	src.version = VPSHELL_EXEBOX_VERSION;
	src.open = 1;
	src.boxes = 4;
	src.openQpc = 5000;
	src.closedTicks = 300;
	src.watchQpc = 9000;
	strcpy_s(src.title, sizeof(src.title), "x");
	src.seq = 12345;   // the writer keeps its own seq
	VpExeBoxWrite(&blk, src);
	CHECK(blk.seq == 2 && VpExeBoxRead(&blk, out) && out.open == 1 && out.boxes == 4 && out.openQpc == 5000 &&
	      out.closedTicks == 300 && strcmp(out.title, "x") == 0);
	VpExeBoxWrite(&blk, src);
	CHECK(blk.seq == 4);
	blk.seq = 5;   // torn: a writer stopped mid-write
	CHECK(!VpExeBoxRead(&blk, out));
	VpExeBoxWrite(&blk, src);   // the next write repairs it
	CHECK(blk.seq == 8 && VpExeBoxRead(&blk, out));
	blk.version = 2;   // another version is refused
	CHECK(!VpExeBoxRead(&blk, out));
	// the total: closed 300 ticks + open since 5000, msPerTick 1
	CHECK(fabs(VpExeBoxTotalMs(src, 9500.0, 1.0) - (300 + 4500)) < 1e-9);
	// a stale watch (watchQpc 9000, now 9000 + VPEXEBOX_STALE_MS + 1): the open box counts only up to the watch's check
	CHECK(fabs(VpExeBoxTotalMs(src, 9000.0 + VPEXEBOX_STALE_MS + 1, 1.0) - (300 + 4000)) < 1e-9);
	src.open = 0;
	CHECK(fabs(VpExeBoxTotalMs(src, 99999.0, 1.0) - 300) < 1e-9);
}

void CorePause()
{
	VPShellExeBox blk;
	memset(&blk, 0, sizeof(blk));
	VPShellExeBox s;
	memset(&s, 0, sizeof(s));
	s.version = VPSHELL_EXEBOX_VERSION;
	s.watchQpc = 0;
	VpExeBoxWrite(&blk, s);
	VpExeBoxPause p;
	int ev = -1;
	CHECK(p.Take(&blk, 1000, 1.0, 0, &ev) == 0 && ev == 0 && p.baseMs == 0);   // the base
	CHECK(p.Take(&blk, 1100, 1.0, 100, &ev) == 0 && ev == 0);
	// a box opens at 1150 (the watch saw it), the clock steps at 1200: 50 ms left out, began
	s.open = 1;
	s.boxes = 1;
	s.openQpc = 1150;
	s.watchQpc = 1150;
	strcpy_s(s.title, sizeof(s.title), "Texture Load Error");
	VpExeBoxWrite(&blk, s);
	double b = p.Take(&blk, 1200, 1.0, 100, &ev);
	CHECK(fabs(b - 50) < 1e-9 && ev == VpExeBoxPause::kBegan && p.inBox && p.boxNo == 1 && strcmp(p.title, "Texture Load Error") == 0);
	s.watchQpc = 1250;
	VpExeBoxWrite(&blk, s);
	b = p.Take(&blk, 1300, 1.0, 100, &ev);
	CHECK(fabs(b - 100) < 1e-9 && ev == 0);
	// gone at 1420 (closed 270 ticks): the step 1300..1500 leaves out 120
	s.open = 0;
	s.openQpc = 0;
	s.closedTicks = 270;
	s.watchQpc = 1500;
	VpExeBoxWrite(&blk, s);
	b = p.Take(&blk, 1500, 1.0, 200, &ev);
	CHECK(fabs(b - 120) < 1e-9 && ev == VpExeBoxPause::kEnded && !p.inBox && fabs(p.episodeMs - 270) < 1e-9 && p.episodes == 1 &&
	      fabs(p.totalMs - 270) < 1e-9);
	// a box that came and went between two steps (90 ticks more): began and ended in one step
	s.closedTicks = 360;
	s.boxes = 2;
	VpExeBoxWrite(&blk, s);
	b = p.Take(&blk, 1700, 1.0, 200, &ev);
	CHECK(fabs(b - 90) < 1e-9 && ev == (VpExeBoxPause::kBegan | VpExeBoxPause::kEnded) && p.episodes == 2 && p.boxNo == 2);
	// never more than the step
	s.closedTicks = 5360;
	VpExeBoxWrite(&blk, s);
	b = p.Take(&blk, 1710, 1.0, 10, &ev);
	CHECK(fabs(b - 10) < 1e-9);
	// a total that falls (a new proxy's block): nothing left out, a new base
	s.closedTicks = 0;
	VpExeBoxWrite(&blk, s);
	CHECK(p.Take(&blk, 1800, 1.0, 90, &ev) == 0);
	// no block: nothing, the base forgotten; an open episode ends
	s.open = 1;
	s.openQpc = 1800;
	s.watchQpc = 1850;
	VpExeBoxWrite(&blk, s);
	p.Take(&blk, 1850, 1.0, 50, &ev);
	CHECK(p.inBox && (ev & VpExeBoxPause::kBegan));
	CHECK(p.Take(NULL, 1900, 1.0, 50, &ev) == 0 && ev == VpExeBoxPause::kEnded && !p.inBox && p.baseMs < 0);
	// a fresh pause on an open box: the base step itself leaves nothing out, but says began
	VpExeBoxPause q;
	CHECK(q.Take(&blk, 1900, 1.0, 0, &ev) == 0 && ev == VpExeBoxPause::kBegan);
	CHECK(fabs(q.Take(&blk, 2000, 1.0, 100, &ev) - 100) < 1e-9 && ev == 0);
	// a torn read (the writer mid-write): nothing left out, no event, the episode and the base kept; the next good read
	// goes on (the torn step's box part is lost: at most the step)
	const uint32_t good = blk.seq;
	blk.seq = good + 1;
	CHECK(q.Take(&blk, 2100, 1.0, 100, &ev) == 0 && ev == 0 && q.inBox && q.tornReads == 1 && q.baseMs > 0);
	blk.seq = good;
	CHECK(fabs(q.Take(&blk, 2200, 1.0, 100, &ev) - 100) < 1e-9 && ev == 0 && q.inBox);
}

// ---- live (the stand-in host) -------------------------------------------------------------------------------------------
DWORD g_mainTid = 0;

struct Closer
{
	double afterMs;      // press OK this long after the box was seen
	double seenMs;       // when the closer first saw the box (NowMs)
	volatile LONG done;
	bool sawOpenBlock;   // the section's block said open while the box was up
	char blockTitle[VPEXEBOX_TITLE_BYTES];
	LONGLONG blockOpenQpc;   // the block's openQpc while the box was up
	const VPShellExeBox* blk;
	DWORD tid;           // the thread whose box is closed
};

BOOL CALLBACK FindDlg(HWND h, LPARAM lp)
{
	wchar_t c[16];
	if (GetClassNameW(h, c, 16) == 6 && wcscmp(c, L"#32770") == 0 && IsWindowVisible(h))
	{
		*reinterpret_cast<HWND*>(lp) = h;
		return FALSE;
	}
	return TRUE;
}

HWND FindBoxOf(DWORD tid)
{
	HWND h = NULL;
	EnumThreadWindows(tid, FindDlg, reinterpret_cast<LPARAM>(&h));
	return h;
}

DWORD WINAPI CloserThread(LPVOID p)
{
	Closer& c = *static_cast<Closer*>(p);
	HWND h = NULL;
	for (int i = 0; i < 2000 && !h; ++i)
	{
		h = FindBoxOf(c.tid);
		if (!h) Sleep(5);
	}
	if (!h)
	{
		InterlockedExchange(&c.done, 2);
		return 0;
	}
	c.seenMs = NowMs();
	Sleep((DWORD)(c.afterMs / 2));
	VPShellExeBox s;
	if (c.blk && VpExeBoxRead(c.blk, s))
	{
		c.sawOpenBlock = s.open == 1;
		memcpy(c.blockTitle, s.title, sizeof(c.blockTitle));
		c.blockOpenQpc = s.openQpc;
	}
	Sleep((DWORD)(c.afterMs / 2));
	// the box's one button, as a player's click: its own id (an MB_OK box's OK button has id 2 here, IDCANCEL, not IDOK:
	// a WM_COMMAND of IDOK was ignored [L, 2026-12-01, Windows 11 26100])
	HWND btn = FindWindowExW(h, NULL, L"Button", NULL);
	const int id = btn ? GetDlgCtrlID(btn) : IDOK;
	const BOOL posted = PostMessageW(h, WM_COMMAND, MAKEWPARAM(id, BN_CLICKED), (LPARAM)btn);
	if (g_verbose) printf("    closer: box %p of thread %lu: button %d pressed, posted %d\n", h, (unsigned long)c.tid, id, posted);
	InterlockedExchange(&c.done, 1);
	return 0;
}

// A box on the calling thread, pressed OK after afterMs; returns the time it was up: from the closer's first sight of it
// (polled every 5 ms; MessageBoxW took about 2 s to show its window on the hidden desktop [L, 2026-12-01]) to the return.
double ShowBox(const wchar_t* title, const wchar_t* text, double afterMs, const VPShellExeBox* blk, Closer& c)
{
	memset(&c, 0, sizeof(c));
	c.afterMs = afterMs;
	c.blk = blk;
	c.tid = GetCurrentThreadId();
	HANDLE th = CreateThread(NULL, 0, CloserThread, &c, 0, NULL);
	MessageBoxW(NULL, text, title, MB_OK);
	const double t1 = NowMs();
	WaitForSingleObject(th, 10000);
	CloseHandle(th);
	return c.seenMs > 0 ? t1 - c.seenMs : -1;
}

struct OtherBox
{
	double afterMs;
	Closer c;
};
DWORD WINAPI OtherThreadBox(LPVOID p)
{
	OtherBox& o = *static_cast<OtherBox*>(p);
	ShowBox(L"other thread", L"a box of another thread: not the EXE's main thread", o.afterMs, NULL, o.c);
	return 0;
}

void Live(double* detectMs, double* errMs)
{
	using namespace ProxyExeBox;
	wchar_t name[64];
	swprintf_s(name, 64, L"Local\\C5ExeBoxTest_%lu", GetCurrentProcessId());
	SetEnvironmentVariableW(L"VPSHELL_SECTION", name);
	SetEnvironmentVariableW(L"C5_EXE_BOX_WATCH", NULL);
	const char* boot = Start(g_mainTid, LogLine);
	if (g_verbose) printf("    boot: %s\n", boot);
	CHECK(strstr(boot, "exe box: watch thread") != NULL && strstr(boot, "every 250 ms") != NULL);
	CHECK(strstr(Start(g_mainTid, LogLine), "already runs") != NULL);
	Sleep(600);   // no section yet: the watch checks and opens nothing
	CHECK(Test::Checks() >= 2 && Test::Writes() == 0);
	HANDLE map = CreateFileMappingW(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, VPSHELL_SECTION_BYTES, name);
	CHECK(map != NULL);
	VPShellHeader* hdr = map ? (VPShellHeader*)MapViewOfFile(map, FILE_MAP_ALL_ACCESS, 0, 0, VPSHELL_SECTION_BYTES) : NULL;
	CHECK(hdr != NULL);
	if (!hdr) return;
	const VPShellExeBox* blk = VPSHELL_EXEBOX(hdr);
	Sleep(600);
	VPShellExeBox s;
	CHECK(Test::Writes() >= 1 && VpExeBoxRead(blk, s) && s.open == 0 && s.boxes == 0 && s.mainTid == g_mainTid &&
	      s.proxyPid == GetCurrentProcessId() && s.everyMs == 250);
	// the header's other bytes are untouched (the block is the proxy's alone)
	CHECK(hdr->magic == 0 && VPSHELL_MODE(hdr)->word == 0 && VPSHELL_CAMERA(hdr)->seq == 0);
	printf("live: section open, %ld writes; a box of another thread\n", Test::Writes());
	// (negative) a box of another thread: not counted
	OtherBox o;
	o.afterMs = 800;
	HANDLE ot = CreateThread(NULL, 0, OtherThreadBox, &o, 0, NULL);
	const DWORD ow = WaitForSingleObject(ot, 10000);
	CloseHandle(ot);
	CHECK(ow == WAIT_OBJECT_0 && o.c.done == 1 && Test::Boxes() == 0);   // its box was answered (the thread ended)
	printf("live: the other thread's box closed (closer %ld); a plain window\n", (long)o.c.done);
	// (negative) a plain visible window of the main thread (class Static): not counted
	HWND plain = CreateWindowExW(0, L"STATIC", L"plain window", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 0, 0, 200, 100, NULL, NULL,
	                             GetModuleHandleW(NULL), NULL);
	CHECK(plain != NULL);
	Sleep(700);
	if (plain) DestroyWindow(plain);
	CHECK(Test::Boxes() == 0 && VpExeBoxRead(blk, s) && s.open == 0);
	printf("live: the main thread's box (1500 ms)\n");
	// the box on the main thread: 1500 ms after it was seen
	Closer c;
	const double t0 = NowMs();
	const double upMs = ShowBox(L"C5 exe box test", L"test text", 1500, blk, c);
	Sleep(600);   // the watch sees it gone within a period
	CHECK(c.done == 1 && Test::Boxes() == 1);
	CHECK(c.sawOpenBlock && strcmp(c.blockTitle, "C5 exe box test") == 0);
	CHECK(VpExeBoxRead(blk, s) && s.open == 0 && s.boxes == 1 && s.lastCloseQpc != 0);
	const double seen = Test::OpenMsTotal();
	const double err = seen - upMs;
	const double seenAt = (double)c.blockOpenQpc * MsPerTick() - c.seenMs;
	printf("measure: main-thread box up %.1f ms (shown to MessageBoxW's return; shown %.1f ms after the call), the watch counted "
	       "%.1f ms (error %+.1f ms) and saw it %+.1f ms after it was shown\n", upMs, c.seenMs - t0, seen, err, seenAt);
	CHECK(upMs > 1000 && fabs(err) <= 2.0 * 250 + 50);
	CHECK(seenAt >= -50 && seenAt <= 250 + 100);
	CHECK(LogHas("exe box: the EXE's main thread (thread") && LogHas("title \"C5 exe box test\", text \"test text\" (box 1)"));
	CHECK(LogHas("exe box: box 1 (\"C5 exe box test\") of the EXE's main thread is gone after"));
	printf("live: closed (closer %ld); a second box\n", (long)c.done);
	// a second box, a title outside ASCII (UTF-8 in the block)
	Closer c2;
	const double up2 = ShowBox(L"Fehler \x00e4\x00f6", L"zweite", 600, blk, c2);
	Sleep(600);
	CHECK(Test::Boxes() == 2 && c2.sawOpenBlock && strcmp(c2.blockTitle, "Fehler \xC3\xA4\xC3\xB6") == 0);
	const double err2 = (Test::OpenMsTotal() - seen) - up2;
	printf("measure: second box up %.1f ms, counted %.1f ms (error %+.1f ms)\n", up2, Test::OpenMsTotal() - seen, err2);
	CHECK(up2 > 300 && fabs(err2) <= 2.0 * 250 + 50);
	// the reader's total equals the watch's sum once closed
	LARGE_INTEGER q;
	QueryPerformanceCounter(&q);
	CHECK(VpExeBoxRead(blk, s) && fabs(VpExeBoxTotalMs(s, (double)q.QuadPart * MsPerTick(), MsPerTick()) - Test::OpenMsTotal()) < 0.01);
	*detectMs = seenAt;
	*errMs = err;
	// stop: the block written once more, closed; the counters line
	char line[700];
	StopOrderly(line, sizeof(line));
	if (g_verbose) printf("    stop: %s\n", line);
	CHECK(strstr(line, "2 box(es) of the EXE's main thread") != NULL && strstr(line, "stopped in order: ended") != NULL);
	CHECK(!Test::Running());
	const LONG writes = Test::Writes();
	Sleep(400);
	CHECK(Test::Writes() == writes);   // nothing writes after the stop
	char un[600];
	CHECK(OnUnload(un, sizeof(un)) && strstr(un, "watch stopped") != NULL);
	UnmapViewOfFile(hdr);
	CloseHandle(map);
}

// The cost of one check: EnumThreadWindows of this thread with the class test, 2000 times.
double CheckCostUs()
{
	const double t0 = NowMs();
	for (int i = 0; i < 2000; ++i) FindBoxOf(g_mainTid);
	return (NowMs() - t0) * 1000.0 / 2000.0;
}
}  // namespace

int main(int argc, char** argv)
{
	bool expectFail = false;
	for (int i = 1; i < argc; ++i)
	{
		if (strcmp(argv[i], "--expect-fail") == 0) expectFail = true;
		if (strcmp(argv[i], "-v") == 0) g_verbose = true;
	}
	setvbuf(stdout, NULL, _IONBF, 0);   // a run the wrapper ends on its timeout still shows how far it came
	InitializeCriticalSection(&g_logCs);
	g_mainTid = GetCurrentThreadId();
	CoreTracker();
	CoreBlock();
	CorePause();
	printf("core: %d/%d checks passed; live\n", g_pass, g_pass + g_fail);
	double detect = 0, err = 0;
	Live(&detect, &err);
	printf("measure: one check (EnumThreadWindows of the main thread + class test) %.2f us\n", CheckCostUs());
	if (expectFail) CHECK(!"--expect-fail: this check fails on purpose");
	printf("exe_box_test: %d/%d checks passed\n", g_pass, g_pass + g_fail);
	return g_fail == 0 ? 0 : 1;
}
