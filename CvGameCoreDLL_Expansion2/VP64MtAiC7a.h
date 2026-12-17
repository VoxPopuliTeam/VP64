// VP64MtAiC7a.h: child C7a of the port of the "VP64 Multithreaded AI" build (c5-64bit-patch epic 5628, ticket 5638):
// the build's shortcuts in danger and sight, each behind its own key, off by default:
//   AiThreatRosters     (G11) CvCity::IsInDangerFromPlayers for CvDiplomacyAI::GetNumberOfThreatenedCities: the
//                             enemy powers of one city count in a fixed roster instead of a map and weighted vectors
//   AiDangerFirstReach  (G12) CvDangerPlots: the fog ring by offsets; the enemy reach kept while the danger package
//                             keeps none (the first update after a load)
//   AiSightFastPass     (G18) CvTacticalAI::UpdateVisibility: the sight of range-1 border plots computed in one pass
//                             (on the executor, so it also needs AiWorkerThreads) and applied in stock's order
// x64 fork only. Seen only inside `#if defined(VP64_MT_AI_C7A)`: with the define off this file is not included and the
// DLL is the base's. The define comes from this file's marker row in c5-64bit-patch tools/x64-dll/build.py. The branch
// is cut from child C1's (VP64MtAi.h: the key accessor, the guard and the executor), so both defines are on.
//
// Origin: adapted from OberjarlMagnus's build "VP64 Multithreaded AI" v0.1.0-beta
// (github.com/OberjarlMagnus/Experimental-Build-VP64-5.5.1-, source zip of gameplay revision 676ffbfeb), itself a
// derivative of the Vox Populi DLL and under its licence (License.rtf). Each item's own file names the build's files it
// comes from. Reworked for this fork: the keys come from C1's accessor (VP64MtAi::ItemOn), not the build's environment
// switches; no trace files; the build's verify modes are one test switch for all items.
// The analysis (each stock function an item shortcuts and the side effects it skips) is in c5-64bit-patch
// research/08-performance/mt-ai-c7a.md.
//
// Rules every item keeps:
//   - off unless its key is on and VP64MtAi::Guard() passes (not multiplayer, the game core's update, core debugging
//     off; G18 also needs lanes). Multiplayer always runs stock.
//   - with the key on the game is the same game: every answer equals stock's, and no stock call with a side effect
//     (a cache fill, a counter, a random draw) is skipped.
// Tests:
//   VP64_MT_AI_C7A_VERIFY = 1 (tests only): where an item can, it computes both its own answer and stock's, uses stock's
//   and counts the comparisons and mismatches. The game is then stock's whatever the item computes.
//   VP64_MT_AI_C7A_DIR = a folder: VP64MtAiC7a-<pid>.txt is rewritten there at most once a second from CvGame::update and
//   at CvGame::uninit (the server ends with TerminateProcess, so nothing is written at unload): the keys, verify mode,
//   the lanes, and per site the calls, the shortcuts taken, the comparisons and the mismatches.
#pragma once
#if defined(VP64_MT_AI_C7A)

#if !defined(VP64_MT_AI_C1)
#error VP64_MT_AI_C7A needs VP64_MT_AI_C1 (VP64MtAi.h: the key accessor, the guard and the executor)
#endif
#include "VP64MtAi.h"

namespace VP64MtAiC7a
{
	// the counters' rows; each belongs to one item (SiteItem). An _EXTRA row is free for its item: give it a comment
	// here and a name in the .inl's table when used.
	enum Site
	{
		SITE_THREAT_ROSTER = 0,	// G11 calls: GetNumberOfThreatenedCities with the item on; taken: cities assessed by the roster
		SITE_THREAT_RING,		// G11 the ring plots of the assessment by offsets
		SITE_THREAT_EXTRA,		// G11 spare
		SITE_DANGER_FIRST,		// G12 CvDangerPlots: an enemy unit's reach kept while the danger package keeps none
		SITE_DANGER_FOG,		// G12 CvDangerPlots::UpdateDanger: the fog ring of a hidden unit's plot by offsets
		SITE_DANGER_EXTRA,		// G12 spare
		SITE_SIGHT_PASS,		// G18 CvTacticalAI::UpdateVisibility: one captured and computed border pass
		SITE_SIGHT_APPLY,		// G18 a border plot's sight applied from the pass
		SITE_SIGHT_EXTRA,		// G18 stock's fallback: calls = a pass given up at a live call that did not match its next
								// captured source; taken = a pass that ended with captured sources left unused
		NUM_SITES
	};

	enum Stat
	{
		STAT_CALLS = 0,		// the item was on (key and guard) at this site
		STAT_TAKEN,			// the shortcut answered (stock's work skipped)
		STAT_COMPARED,		// verify mode: stock's answer computed too and compared
		STAT_MISMATCHES,	// verify mode: the item's answer differed from stock's (stock's was used)
		NUM_STATS
	};

	VP64MtAi::Item SiteItem(Site eSite);
	// the site's item is on: its key (VP64MtAi::KeyOn), the lanes for a threaded item, and VP64MtAi::Guard(). Counts
	// STAT_CALLS when true.
	bool On(Site eSite);
	// VP64_MT_AI_C7A_VERIFY (tests only), read once per process
	bool Verify();
	void Count(Site eSite, Stat eStat, long long iAmount = 1);
	// rewrites the counters file when VP64_MT_AI_C7A_DIR is set: Flush at once, MaybeFlush at most once a second
	void Flush();
	void MaybeFlush();

	// One per CvGame::update, declared right after its UpdateThreadScope (so the guard reads the update's state): the
	// counters' flush and the items' per-update begin and end, if an item needs one (their calls are in the .inl).
	// G12 the first reach's frame (VP64MtAiC7aDanger.inl, compiled with CvDangerPlots.cpp), called by UpdateScope
	void DangerFirstBegin();
	void DangerFirstEnd();

	struct UpdateScope
	{
		UpdateScope();
		~UpdateScope();
	private:
		UpdateScope(const UpdateScope&);
		UpdateScope& operator=(const UpdateScope&);
	};
}

#endif
