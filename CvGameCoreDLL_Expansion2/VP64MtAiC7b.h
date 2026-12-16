// VP64MtAiC7b.h: child C7b of the port of the "VP64 Multithreaded AI" build (c5-64bit-patch epic 5628, ticket 5639):
// the build's single-threaded shortcuts in the AI's choices, each behind its own key, off by default:
//   AiDiploShortcuts       (G13) diplomacy: war allies through one list of coop-war targets; approach ranking by a count
//   AiSettleShortcut       (G14) GetBestSettlePlot: plots the found-value cache already rejects are not scored again
//   AiBuildingShortcuts    (G15) building prerequisites: canConstruct walks only the classes a building requires
//   AiReligionPassiveSkip  (G16) passive religion spread: pressure from a religion the source city does not follow
//                                by majority is not computed when it cannot be applied
//   AiMissionShortlist     (G17) missions: a shortlist of path node data around mission plot searches
//   AiDirectConnections    (G20) city connections: the reachable plots of a city as a plain list
// x64 fork only. Seen only inside `#if defined(VP64_MT_AI_C7B)`: with the define off this file is not included and the
// DLL is the base's. The define comes from this file's marker row in c5-64bit-patch tools/x64-dll/build.py. The branch
// is cut from child C1's (VP64MtAi.h: the key accessor and the guard every item shares), so both defines are on.
//
// Origin: adapted from OberjarlMagnus's build "VP64 Multithreaded AI" v0.1.0-beta
// (github.com/OberjarlMagnus/Experimental-Build-VP64-5.5.1-, source zip of gameplay revision 676ffbfeb), itself a
// derivative of the Vox Populi DLL and under its licence (License.rtf). Each item's own file names the build's files it
// comes from. Reworked for this fork: the keys come from C1's accessor (VP64MtAi::ItemOn), not the build's environment
// switches (compiled default on); no trace files; the build's verify modes are one test switch for all items.
// The analysis (each stock function an item shortcuts and the side effects it skips) is in c5-64bit-patch
// research/08-performance/mt-ai-c7b.md.
//
// Rules every item keeps:
//   - off unless its key is on and VP64MtAi::Guard() passes (not multiplayer, the game core's update, core debugging
//     off). Multiplayer always runs stock.
//   - with the key on the game is the same game: every answer equals stock's, and no stock call with a side effect
//     (a cache fill, a counter, a random draw) is skipped.
// Tests:
//   VP64_MT_AI_C7B_VERIFY = 1 (tests only): where an item can, it computes both its own answer and stock's, uses stock's
//   and counts the comparisons and mismatches. The game is then stock's whatever the item computes.
//   VP64_MT_AI_C7B_DIR = a folder: VP64MtAiC7b-<pid>.txt is rewritten there at most once a second from CvGame::update and
//   at CvGame::uninit (the server ends with TerminateProcess, so nothing is written at unload): the keys, verify mode,
//   and per site the calls, the shortcuts taken, the comparisons and the mismatches.
#pragma once
#if defined(VP64_MT_AI_C7B)

#if !defined(VP64_MT_AI_C1)
#error VP64_MT_AI_C7B needs VP64_MT_AI_C1 (VP64MtAi.h: the key accessor and the guard)
#endif
#include "VP64MtAi.h"

namespace VP64MtAiC7b
{
	// the counters' rows; each belongs to one item (SiteItem). An _EXTRA row is free for its item: give it a comment
	// here and a name in the .inl's table when used.
	enum Site
	{
		SITE_DIPLO_WAR_ALLIES = 0,	// G13 CvDiplomacyAI::GetWarAllies
		SITE_DIPLO_RANK,			// G13 CvDiplomacyAI::SelectBestApproachTowardsMajorCiv, the approach ranking
		SITE_DIPLO_EXTRA,			// G13 a third row if the item needs one (else unused)
		SITE_SETTLE_SKIP,			// G14 CvPlayer::GetBestSettlePlot, plots not scored again
		SITE_SETTLE_LANDMASS,		// G14 CvPlayer::GetBestSettlePlot, the landmass city count
		SITE_SETTLE_EXTRA,			// G14 spare
		SITE_BUILDING_PREREQ,		// G15 CvPlayer::canConstruct, the required classes
		SITE_BUILDING_GREAT_WORK,	// G15 great-work probe
		SITE_BUILDING_PURCHASE,		// G15 purchase shortcut
		SITE_BUILDING_EXTRA,		// G15 spare
		SITE_RELIGION_PASSIVE,		// G16 CvGameReligions::SpreadReligionToOneCity
		SITE_RELIGION_EXTRA,		// G16 spare
		SITE_MISSION_SHORTLIST,		// G17 mission plot paths
		SITE_MISSION_EXTRA,			// G17 spare
		SITE_DIRECT_CONNECTIONS,	// G20 CvCityConnections::UpdateRouteInfo
		SITE_DIRECT_EXTRA,			// G20 spare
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
	// the site's item is on: its key (VP64MtAi::KeyOn) and VP64MtAi::Guard(). Counts STAT_CALLS when true.
	bool On(Site eSite);
	// VP64_MT_AI_C7B_VERIFY (tests only), read once per process
	bool Verify();
	void Count(Site eSite, Stat eStat, long long iAmount = 1);
	// rewrites the counters file when VP64_MT_AI_C7B_DIR is set: Flush at once, MaybeFlush at most once a second
	void Flush();
	void MaybeFlush();
}

#endif
