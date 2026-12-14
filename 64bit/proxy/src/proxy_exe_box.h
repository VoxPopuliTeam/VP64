// proxy_exe_box.h - the EXE's modal boxes for the server's install waits (ticket 5109, K46). Hand-written.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// A modal box of the EXE (seen: "Texture Load Error" for DC45_WorkerPlanner.dds, VP 5.5's WorkerPlanner.lua with EUI's
// UI_bc1 and the (3a) mod inactive; research/05-graphics-composition/terrain-bake-slow-first-use.md 7.8) stops the EXE's
// main thread in the box's own message loop until the player presses OK. Stock waits; the server's install waits counted
// on and ended the game at their bound (0844's run: the fog's 120 s). This module watches for such a box and publishes it
// in the main section's box block (shell_shared.h VPShellExeBox; shell/common/vp_exe_box.h's writer), which the server's
// install clocks and the composite's model-fog wait read to leave the box time out.
//
// Detection (7.8.8 says why this and not the import slots of MessageBoxA/W): read only. A thread of its own looks every
// kEveryMs for a top-level window of the EXE's main thread (EnumThreadWindows) of class #32770 (the system's dialog
// class: MessageBox, DialogBox) that is visible. Only calls that send no message are made on the box's window
// (GetClassNameW, IsWindowVisible, GetDlgItem, InternalGetWindowText), so a hung main thread never holds the watch. Nothing
// of the EXE is read or written. The box's time counts from the check that first saw it to the check that saw it gone.
// One proxy log line when a box opens (its title and text) and one when it closes (its time).
//
// Lifetime: Start from proxy_rt.cpp's DllGetGameContext on a 64-bit start (mode=on), on the EXE's main thread (the thread
// that loads the game DLL; the thread watched); StopOrderly from Shutdown (before the loader lock), OnUnload from the
// detach (loader lock; proxy_thread_stop.h; a thread already ended, at the process's exit, is only closed). Each stop
// writes the block once more with no box open. (A start by a static object at the image's load, made while 5108 held
// proxy_rt.cpp, was dropped before any live run: 2026-12-01 20:3x.) The main section is
// opened by the VPSHELL_SECTION name (never created: the server makes it), at every check until it opens, and again when
// the name changes (the proxy's second boot). C5_EXE_BOX_WATCH=0 in the EXE's environment (TEST ONLY): no watch.
// Toolchain: clang-cl -m32, VC9 headers, C++03 (the proxy's).
#pragma once
#include <windows.h>
#include <stddef.h>
#include "shell_shared.h"

namespace ProxyExeBox
{
const DWORD kEveryMs = 250;   // the watch's period: 0.2 % of the fog's 120 s bound

// ---- the core: no Windows call (the offline tests drive it directly) -----------------------------------------------
enum Event
{
	kNone = 0,
	kOpened = 1,      // a box appeared (block.open = 1, boxes + 1, openQpc, title)
	kClosed = 2,      // the box is gone (closedTicks grew by its time; lastMs = that time in ms)
	kReplaced = 3     // the window changed between two checks: the old box closed and a new one opened (both counted)
};
struct Tracker
{
	VPShellExeBox block;   // what the writer publishes (seq is the writer's)
	HWND box;              // the open box's window (NULL: none)
	double lastMs;         // the time of the box closed last (ms)
};
// Everything 0, the block's version, method, period, pid and thread set.
void Reset(Tracker& t, DWORD pid, DWORD mainTid, double msPerTick);
// One check at nowQpc: `found` the box window seen (NULL: none), `title` its title (UTF-8, may be NULL). Updates watchQpc
// and the box state; returns the Event.
int Check(Tracker& t, HWND found, const char* title, LONGLONG nowQpc, double msPerTick);

// ---- the product -----------------------------------------------------------------------------------------------
typedef void (*LineFn)(const char* line);
// From DllGetGameContext (mode=on): starts the watch of thread mainTid; returns the boot log line. A second call while
// the watch runs does nothing (says so).
const char* Start(DWORD mainTid, LineFn log);
// From Shutdown: the watch stopped and joined, the block written with no box open. "" when no watch ran.
void StopOrderly(char* line, size_t cap);
// From the detach (loader lock; logs nothing): as StopOrderly, under proxy_thread_stop.h's loader-lock rules. True when a
// watch ran (line filled with the counters).
bool OnUnload(char* line, size_t cap);
// "exe box: <state>; checks N, boxes B (open ms in all), ...".
void StatusLine(char* out, size_t cap);

// ---- for the offline tests (proxy/tests/exe_box/exe_box_test.cpp); the product calls none of these ---------------
namespace Test
{
// Start with the block at `blk` (no section opened) and a period of everyMs.
const char* StartAt(DWORD mainTid, LineFn log, VPShellExeBox* blk, DWORD everyMs);
long Checks();
long Boxes();
double OpenMsTotal();   // every closed box's time
long Writes();          // blocks written
bool Running();
}  // namespace Test
}  // namespace ProxyExeBox
