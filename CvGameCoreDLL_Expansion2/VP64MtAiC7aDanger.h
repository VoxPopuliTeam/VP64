// VP64MtAiC7aDanger.h: item G12 of child C7a of the port of the "VP64 Multithreaded AI" build (c5-64bit-patch epic 5628,
// ticket 5638), key AiDangerFirstReach (VP64MtAi::ITEM_DANGER_FIRST_REACH), off by default. x64 fork only. Seen only
// inside `#if defined(VP64_MT_AI_C7A)`; the definitions are in VP64MtAiC7aDanger.inl, included at the end of
// CvDangerPlots.cpp.
//
// Origin: adapted from OberjarlMagnus's build "VP64 Multithreaded AI" v0.1.0-beta
// (github.com/OberjarlMagnus/Experimental-Build-VP64-5.5.1-, source zip of gameplay revision 676ffbfeb; files
// LabFogOffsets.h, CvDangerPlots.cpp (AddFogDanger), LabFirst.h, VP64SpeedDanger.inl (firstReach, canObserveFirst,
// firstJump and the stamp in every event hook), CvGame.cpp (the frame in CvGame::update), CvAStar.cpp and
// CvReligionClasses.cpp (LabFirst::Outer)), itself a derivative of the Vox Populi DLL and under its licence
// (License.rtf). Reworked for this fork: the key and the guard come from C7a's frame (VP64MtAiC7a::On) instead of the
// build's always-on fog code and its LabFirst::configured() (a fixed set of the author's environment presets; with none
// set it is false, so the build's first reach never runs as shipped); the build's LabFog and LabFirst namespaces are
// this file's; the window is the danger package's own (no state, or a state that keeps nothing until the next turn
// start) instead of the build's notes of a load's steps; the update frame is C7a's UpdateScope; verify mode
// (VP64_MT_AI_C7A_VERIFY). The analysis (each stock function an item skips and its side effects) is in c5-64bit-patch
// research/08-performance/mt-ai-c7a.md.
//
// G12 part 1, the fog ring (site danger_fog). CvDangerPlots::AddFogDanger adds one fog count to every plot of the
// origin's domain within 2 of each hidden plot near an enemy unit, city or camp: 19 iterateRingPlots lookups per hidden
// plot, each a hex-space conversion, a coordinate wrap and a bounds test. For a hidden plot at least 2 from every edge
// of the map those 19 plots are the plot's index plus 19 fixed index offsets that depend only on the map's width and the
// row's parity (odd-r offset rows: hexspaceXToX(xToHexspaceX(x, y) + dx, y + dy) - x = dx + floor((y&1 + dy) / 2)), with
// no wrap and no NULL. FogRing computes the two rows of offsets once per AddFogDanger call from the game's own ring
// table (GC.getCityPlotX/Y, the table iterateRingPlots reads for an index below MAX_CITY_PLOTS) and adds the same counts
// to the same plots. Stock's loop runs instead near an edge, on a map smaller than 5 by 5, when the ring table is not
// the radius-2 hexagon, or when the key or the guard is off (the guard is false at a load, when UpdateDanger runs from
// the ui thread). Skipped are only reads: iterateRingPlots, xToHexspaceX, hexspaceXToX and CvMap::plot have no side
// effect. The counts are sums, so the order of the 19 increments does not matter (stock's order is kept anyway).
//
// G12 part 2, the first reach (site danger_first; the build's LabFirst). The danger package (VP64SpeedDanger.h) keeps
// each enemy unit's reach for a turn, but only from the first game turn start of a process or after a load: until then
// it has no state, or a state with bPartial set, and every reach is searched. In that window, within one CvGame::update
// on the game core's thread, FirstReach keeps each unit's reach (VP64Danger::Search, the danger search) under the unit's
// key with the package's snapshot of the unit and its search data, its team and one stamp; the stamp moves at every
// event hook of the package (every change the package's entries depend on, and coarser: any event voids every kept
// reach) and while a plot setter is between its two PlotScope bumps nothing is kept or used. A lookup with the same
// snapshot, team and stamp gets a copy of the kept reach. Refused (stock's search runs): another flag set than the
// danger search's, a ZOC list, debug mode, AI logging, air units, explorers, the unwelcome evangelist, the airlift,
// sealift and CanMoveInto Lua events, a lookup inside a request on the game core's path finder (FirstOuter: GetPath,
// GetPlotsInReach, GetMultiplePaths, and the missionary target loop that reads the finder's generation), a lookup
// nested in another lookup's search, a turn or map change, and a search that used an airlift, sealift or port change
// (not kept), or during which the generation id did not move by exactly one or an event came (not kept).
// What a kept reach skips: one GetPlotsInReach on the core path finder (Configure, FindPathWithCurrentConfiguration,
// the closed list, createIndex). Its side effects are on the finder only (the generation id, the node data and lists,
// the search's counters): the same class of side effects every hit of the danger package skips, which the package's
// identity runs on the fixed finder showed invisible (research/08-performance/speedup-danger.md sections 4 and 8.6).
// The search raises no Lua hook under the refusals, makes no lazy danger update (MOVEFLAG_IGNORE_DANGER) and writes no
// game state.
#pragma once
#if defined(VP64_MT_AI_C7A)

#include "VP64MtAiC7a.h"
#include "CvAStar.h"
#include <vector>

struct CvDangerPlotContents;
class CvUnit;

namespace VP64MtAiC7aDanger
{
	enum { FOG_RING_PLOTS = 19 };

	// G12 the fog ring of one AddFogDanger call: the key and the guard are read once, at construction
	class FogRing
	{
	public:
		FogRing();
		// with the item on and pHidden at least 2 from every edge: adds stock's fog counts of the ring around pHidden
		// (every plot within 2 whose domain is eDomain) and returns true; otherwise (and always in verify mode, after
		// comparing the plots with stock's) returns false and stock's loop runs
		bool Add(std::vector<CvDangerPlotContents>& vDangerPlots, const CvPlot* pHidden, DomainTypes eDomain) const;

	private:
		int m_iWidth;	// 0: off (stock's loop everywhere)
		int m_iHeight;
		int m_aaiDelta[2][FOG_RING_PLOTS];	// per row parity: the index offset of ring plot j

		FogRing(const FogRing&);
		FogRing& operator=(const FogRing&);
	};

	// G12 the first reach: a request on the game core's path finder is open on this thread (the build's LabFirst::Outer).
	// FirstOuterWanted() is true when the key is on and this is the game core's thread; the caller adds its own test
	// (the finder is GC.GetPathFinder()). Counts only when bActive.
	bool FirstOuterWanted();
	class FirstOuter
	{
	public:
		explicit FirstOuter(bool bActive);
		~FirstOuter();
	private:
		const bool m_bActive;
		FirstOuter(const FirstOuter&);
		FirstOuter& operator=(const FirstOuter&);
	};

#if defined(VP64_SPEED_DANGER)
	// the stamp: every event hook of the danger package calls FirstInvalidate first, before its own test for the
	// package's state; PlotScope calls FirstEnterPlot at its start and FirstExitPlot at its end (a setter mid-change)
	void FirstInvalidate();
	void FirstEnterPlot();
	void FirstExitPlot();
	// VP64Danger::Reach while the package keeps nothing: a frame is open in this update (any thread may ask)
	bool FirstOpen();
	// the danger search of pUnit (VP64Danger::Search), kept or reused within the update; stock's search when refused
	ReachablePlots FirstReach(const CvUnit* pUnit, int iFlags, const PlotIndexContainer& zoc);
#endif
}

namespace VP64MtAiC7a
{
	// G12 the first reach's frame, called from UpdateScope (VP64MtAiC7a.inl): opened at the start of every CvGame::update
	// while the danger package keeps nothing and the item is on; its kept reaches are freed at the update's end
	void DangerFirstBegin();
	void DangerFirstEnd();
}

#endif
