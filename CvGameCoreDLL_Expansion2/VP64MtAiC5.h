// VP64MtAiC5.h: child C5 of the port of the "VP64 Multithreaded AI" build (c5-64bit-patch epic 5628, ticket
// 5636): two single-threaded path finder shortcuts of that build, each behind its own key, off by default.
// x64 fork only. Seen only inside `#if defined(VP64_MT_AI_C5)`: with the define off this file is not included and the
// DLL is the base's. Without VP64_SPEED_P5 (or with its verify or spoil builds) only the first item is compiled.
//
// Origin: adapted from OberjarlMagnus's build "VP64 Multithreaded AI" v0.1.0-beta
// (github.com/OberjarlMagnus/Experimental-Build-VP64-5.5.1-, source zip of gameplay revision 676ffbfeb; files
// LabMixedFlood.inl, CvAStar.cpp/.h, CvTacticalAI.cpp, CvHomelandAI.cpp), itself a derivative of the Vox Populi DLL and
// under its licence (License.rtf). Reworked for this fork: one key per item from the patch's options instead of
// the build's environment switches, the open-list package's heap (VP64_SPEED_OPENLIST) instead of the build's own army
// queue, no trace files. The analysis of each item against stock is in c5-64bit-patch
// research/08-performance/mt-ai-c5.md.
//
// The items (both exact: the game with a key on is the game with it off):
//   G7 AiReachNoIndex  Five reach queries whose callers only walk the result in order (the tactical AI's reinforcement and
//                      harass searches, the two move-plot searches of the tactical simulation, the explorer's target
//                      search) skip ReachablePlots::createIndex. The index serves only find() and operator==; none of
//                      the five callers calls either or hands the container on, and createIndex has no other effect.
//   G8 AiMixedFlood    The two army mixed reach searches of the tactical AI (reinforcement, harass: the step finder,
//                      PT_ARMY_MIXED, no destination) run one loop that does what CreateChildren, LinkChild and the step
//                      finder's NodeAddedToPath do for that search, in the same order, through the same open list
//                      (GetBest, AddToOpen, UpdateOpenNode), with the stock calls skipped only where their answer
//                      cannot change anything: a node at the turn limit links no child (LinkChild's first test; the
//                      skipped validity calls only fill the P5 per-plot memo); a wildcard search's validity is always
//                      TRUE; a child whose cost memo is already filled is costed before its validity test and dropped
//                      when the cost cannot improve it (LinkChild's NS_OBSOLETE).
// Both items run only in a game that is not network multiplayer, on the game core's update, with
// MOD_CORE_DEBUGGING off; otherwise the stock code runs.
//
// The keys: [Performance] AiReachNoIndex and AiMixedFlood of VP64Options.ini (ticket 5632 points the reader there).
// Until then each key reads an environment variable once per process: VP64_AI_REACH_NO_INDEX, VP64_AI_MIXED_FLOOD
// (1 or on = on; unset or anything else = off).
// Tests: VP64_MT_AI_C5_DIR = a folder; the DLL writes VP64MtAiC5-<pid>.txt there (the keys and how often each site ran
// the stock code or a shortcut), at most once a second while the counts change and at unload.
#pragma once
#if defined(VP64_MT_AI_C5)

class CvPlot;

namespace VP64MtAiC5
{
	enum Key
	{
		KEY_REACH_NO_INDEX = 0,	// G7, [Performance] AiReachNoIndex
		KEY_MIXED_FLOOD = 1,	// G8, [Performance] AiMixedFlood
		NUM_KEYS = 2
	};

	// the call sites (the counters' rows); the first two are army mixed searches of the step finder (G7 and G8)
	enum Site
	{
		SITE_TACTICAL_RECRUIT = 0,	// CvTacticalAI::PlotReinforcementMoves
		SITE_TACTICAL_HARASS = 1,	// CvTacticalAI::FindUnitsForHarassing
		SITE_SIM_MOVES = 2,			// CvTacticalPosition::updateMoveAndAttackPlotsForUnit
		SITE_SIM_SUPPORT = 3,		// CvSupportPosition::updateMovePlotsForUnit
		SITE_EXPLORER = 4,			// CvHomelandAI::GetBestExploreTarget
		NUM_SITES = 5
	};

	// the key, read once per process
	bool KeyOn(Key eKey);
	// the guard both items share: not network multiplayer, the game core's update, MOD_CORE_DEBUGGING off
	bool Guard();
	// G8: a reach search of pFinder asks for the flood (set right before its FindPathWithCurrentConfiguration);
	// FindPathWithCurrentConfiguration takes the request at its start, so no nested search can see it
	void RequestFlood(const void* pFinder);
	bool TakeFloodRequest(const void* pFinder);
	// the counters
	void CountReach(Site eSite, bool bNoIndex, bool bFloodAsked);
	void CountFlood(bool bRan);
}

#endif
