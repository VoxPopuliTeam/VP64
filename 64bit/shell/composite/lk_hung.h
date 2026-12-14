// lk_hung.h - the hung rules of shell_composite.dll's exact lockstep wait (tickets 0691, 0922), the held-run clock
// (ticket 0880) and the freeze guard of ticket 0997 (fork #22, research/06-tooling-and-workflows/fork22-crash-screen-lock.md).
//
// Ticket 0997: a whole-machine freeze (a system sleep, Modern Standby's suspension of desktop apps, a debugger break of
// both processes) stops the server and the composite alike while QPC runs on. Before 0997 the wait compared the server's
// heartbeat age, counted from the heartbeat itself, with lockstep_hung_ms on its first check after the thaw, before the
// server's render thread (the heartbeat's only writer) had run once: a 60-s freeze ended the game at once (LKX_HUNG_HB,
// "server drew no frame for 0.0 s (heartbeat age 60.3 s)"). Now every clock here counts only time the composite ran:
//   - the heartbeat's age is counted from the later of the heartbeat and the wait's start (Wait::HbAge), so a heartbeat
//     that was already old when the wait began gets a full lockstep_hung_ms of waiting; a server that really hangs is
//     still ended after lockstep_hung_ms of waiting, as every lockstep frame waits;
//   - a gap between two passes of the wait longer than kFreezeGapMs (a pass is at most a few ms after the last one) is a
//     freeze inside the wait: the wait's clocks (its start, its last progress, the busy word's last move) move past it;
//   - one step of the held-run clock counts at most kFreezeGapMs (HeldStepMs): a freeze between two held frames is not
//     a hold of the server;
//   - Thaw: the main thread's clock reads (each Present, each poll of the v3 section); a gap longer than kFreezeGapMs
//     marks a thaw, and the stale rules (the unit filter's, the v3 poll's, the model fog's late clock) count a
//     heartbeat's age from the later of the heartbeat and the last thaw (AgeFrom).
// A long EXE frame (a load) also leaves a gap: the stale rules then wait their own limit again after it, a delay, never
// a false verdict.
// Header-only and free of Windows types so that proxy/tools/rt_tests/shell_unit.cpp can test it alone (TestHungFreeze).
#pragma once
#include <stdint.h>

namespace lkhung
{
enum { READY = 0, DEAD = 1, HUNG_HB = 2, HUNG_NOPROG = 3, HUNG_BUSYCAP = 4, GOING = -1 };

// A gap between two clock reads of one thread longer than this is a freeze (that thread was not run): not counted
const int kFreezeGapMs = 1000;

inline int64_t MsTicks(int64_t ms, int64_t freq) { return ms * freq / 1000; }

// The heartbeat's age counted from the later of the heartbeat and `from` (the wait's start, the last thaw)
inline int64_t AgeFrom(int64_t now, int64_t hb, int64_t from) { return now - (hb > from ? hb : from); }

// The clocks of one exact wait. Begin at the wait's start, Pass at every pass of its loop, Check at its slow checks
// (the first pass, then every 10 ms). QPC ticks of `freq` per second throughout.
struct Wait
{
	int64_t f, hung, cap, gap;
	int64_t t0;          // the wait's start
	int64_t from;        // the wait's start moved past the freezes inside it
	int64_t prog;        // the last progress (a new frame of any id), moved past freezes
	int64_t prev;        // the last pass
	int64_t seen;        // the source's newest frame id at the last progress
	int64_t busyWord, busyMoved;
	int64_t frozen;      // ticks not counted (freezes inside this wait)
	int freezes;
	bool busySeen, carried;

	void Begin(int64_t now, int64_t freq, int hungMs, int capMs, int64_t newest)
	{
		f = freq; hung = MsTicks(hungMs, freq); cap = MsTicks(capMs, freq); gap = MsTicks(kFreezeGapMs, freq);
		t0 = from = prog = prev = now; seen = newest;
		busyWord = busyMoved = 0; frozen = 0; freezes = 0; busySeen = carried = false;
	}
	// Every pass: a gap since the last pass longer than kFreezeGapMs moves the wait's clocks past it. Returns the gap
	// excluded (0: none).
	int64_t Pass(int64_t now)
	{
		const int64_t d = now - prev;
		prev = now;
		if (d <= gap) return 0;
		from += d; prog += d;
		if (busySeen) busyMoved += d;
		frozen += d; freezes++;
		return d;
	}
	int64_t HbAge(int64_t now, int64_t hb) const { return AgeFrom(now, hb, from); }
	// The slow check. newest: the source's newest frame id; hb: the heartbeat QPC (0: none); busy: the server's block
	// says busy (VPFRAME_BUSY_ABI and busy, ticket 0922); word: its progress word. GOING or a HUNG_* verdict; *carriedNow
	// is true on the check where the busy rule first carries the wait past lockstep_hung_ms (its log line).
	int Check(int64_t now, int64_t newest, int64_t hb, bool busy, int64_t word, bool* carriedNow)
	{
		if (carriedNow) *carriedNow = false;
		if (newest != seen) { seen = newest; prog = now; }
		if (hb && HbAge(now, hb) > hung) return HUNG_HB;   // 0997: from max(hb, the wait's start)
		bool busyOk = false;   // ticket 0922
		if (cap > 0 && busy)
		{
			if (!busySeen || word != busyWord) { busyWord = word; busyMoved = now; busySeen = true; }
			busyOk = now - busyMoved <= hung;
		}
		if (now - prog > hung && (!hb || now - hb < f))   // no frame while the heartbeat ticks (younger than 1 s)
		{
			if (!busyOk) return HUNG_NOPROG;
			if (now - from > cap) return HUNG_BUSYCAP;
			if (!carried) { carried = true; if (carriedNow) *carriedNow = true; }
		}
		return GOING;
	}
};

// One step of the held-run clock (ms between two of its clock reads): at most kFreezeGapMs counted
inline double HeldStepMs(double stepMs) { return stepMs > (double)kFreezeGapMs ? (double)kFreezeGapMs : stepMs; }

// The thaws of one thread's clock reads
struct Thaw
{
	int64_t prev;        // the last read (0: none yet)
	int64_t at;          // the last thaw (0: none)
	int64_t count;
	double lastGapMs;
	// A clock read: true when the gap since the last read was longer than kFreezeGapMs (then at = now)
	bool Note(int64_t now, int64_t freq)
	{
		const bool t = prev && freq > 0 && now - prev > MsTicks(kFreezeGapMs, freq);
		if (t) { at = now; count++; lastGapMs = (double)(now - prev) * 1000.0 / (double)freq; }
		prev = now;
		return t;
	}
};
}  // namespace lkhung
