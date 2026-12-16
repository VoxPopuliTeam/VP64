// VP64MtAiC10.h: child C10 of the port of the "VP64 Multithreaded AI" build (c5-64bit-patch epic 5628, ticket 5642),
// item G21: the zero-sleep tactical yield, behind its own key, off by default.
// x64 fork only. Seen only inside `#if defined(VP64_MT_AI_C10)`: with the define off this file is not included and the
// DLL is the base's.
//
// Origin: adapted from OberjarlMagnus's build "VP64 Multithreaded AI" v0.1.0-beta
// (github.com/OberjarlMagnus/Experimental-Build-VP64-5.5.1-, source zip of gameplay revision 676ffbfeb; files
// midnight_tactical_yield.inl, CvTacticalAI.cpp), itself a derivative of the Vox Populi DLL and under its licence
// (License.rtf). Reworked for this fork: one key from the patch's options instead of the build's environment switches
// (VP64_H2_TACTICAL_YIELD, VP64_BETAH2_STEAM_FAST_HANDOFF), no receipt file (the build wrote steam-handoff.log into the
// working folder) and no timing trace. The analysis is in c5-64bit-patch research/08-performance/mt-ai-c10.md.
//
// What it changes: the tactical simulation (CvTacticalAI.cpp, FindBestUnitAssignments and AddSupportMoves) lets the
// game core lock go every 500 positions so that another thread waiting for the lock can run ("be a good citizen and let
// the UI run in between"), and sleeps 1 ms before it takes the lock back. With the key on the sleep is Sleep(0): the
// thread gives up the rest of its time slice only to a ready thread and otherwise goes on at once. Nothing else of the
// hand-over changes: the release, the trade package's LockYield, the TA11 reset and the re-take are the stock code.
// Only the time between the release and the re-take changes, so the game's results cannot depend on the key.
// On the headless host (TA17) no hand-over happens at all, so there the key does nothing.
//
// The key: [Performance] TacticalYieldZero of VP64Options.ini (ticket 5645 points the reader there, as for every item
// of c5-64bit-patch epic 5628: VP64MtAi.h of child C1 lists it). Until then it reads the environment variable
// VP64_TACTICAL_YIELD_ZERO once per process (1 or on = on; unset or anything else = off).
// Guard: not a multiplayer game (network, hot seat, PBEM), the game core's update, MOD_CORE_DEBUGGING off; otherwise the
// stock 1 ms.
// Tests: VP64_MT_AI_C10_DIR = a folder; the DLL writes VP64MtAiC10-<pid>.txt there (the key and how often each site
// slept 0 or 1 ms), at most once a second while the counts change and at unload.
#pragma once
#if defined(VP64_MT_AI_C10)

namespace VP64MtAiC10
{
	// the two hand-over sites of the tactical simulation (the counters' rows)
	enum Site
	{
		SITE_ASSIGNMENTS = 0,	// CvTacticalAI.cpp FindBestUnitAssignments
		SITE_SUPPORT = 1,		// CvTacticalAI.cpp AddSupportMoves
		NUM_SITES = 2
	};

	// the key, read once per process
	bool KeyOn();
	// the milliseconds to sleep at a hand-over: 0 with the key on and the guard passing, else the stock 1. Called while
	// the game core lock is still held (the guard reads the game).
	unsigned long YieldMs(Site eSite);
}

#endif
