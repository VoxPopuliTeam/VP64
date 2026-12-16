// VP64MtAiC7bC.h: items G17 and G20 of child C7b of the port of the "VP64 Multithreaded AI" build (c5-64bit-patch epic
// 5628, ticket 5639), each behind its own key, off by default. x64 fork only. Seen only inside
// `#if defined(VP64_MT_AI_C7B)`; the definitions are in VP64MtAiC7bC.inl, included at the end of CvAStar.cpp.
//
// Origin: adapted from OberjarlMagnus's build "VP64 Multithreaded AI" v0.1.0-beta
// (github.com/OberjarlMagnus/Experimental-Build-VP64-5.5.1-, source zip of gameplay revision 676ffbfeb; files
// LabMessenger.h, LabMessenger.inl, CvPlayerAI.cpp (FindBestReachableMissionPlot), CvAStar.cpp (UnitPathInitialize,
// UpdateNodeCacheData, LabSameMessengerFill), CvDangerPlots.cpp (UpdateDanger), LabDirect.inl, CvAStar.cpp/.h
// (CvStepFinder::LabDirectPlots, LabDirect::StepScope), CvCityConnections.cpp (UpdateRouteInfo)), itself a derivative of
// the Vox Populi DLL and under its licence (License.rtf). Reworked for this fork: the keys and the guard come from C7b's
// frame (VP64MtAiC7b::On) instead of the build's environment switches (VP64_MT_MESSENGER, VP64_MT_DIRECT); no trace
// files (VP64_MT_MESSENGER_TRACE, VP64_MT_DIRECT_TRACE); the build's "verify" modes are C7b's test switch
// (VP64_MT_AI_C7B_VERIFY). The analysis (each stock function an item skips and its side effects) is in c5-64bit-patch
// research/08-performance/mt-ai-c7b.md.
//
// G17, key AiMissionShortlist (VP64MtAi::ITEM_MISSION_SHORTLIST):
//   1. The shortlist (site mission_shortlist). FindBestReachableMissionPlot runs exact path searches from one unit to the
//      closest mission candidates, one after another, with nothing in between that changes the game. Each search fills
//      the path node cache of every plot it touches (UpdateNodeCacheData). Around the searches of one call a Shortlist
//      keeps the first fill of each plot and gives it back in the later searches instead of recomputing it. This is
//      exact because, for the unit the shortlist accepts (a land unit that cannot attack and is not a combat unit, so the
//      fill does not depend on the search's destination) and within one shortlist (same unit, place, moves, turn and
//      slice, same sanitized flags, no plots to ignore for ZOC, the game core lock held throughout, no Lua hook the fill
//      or a land unit search can raise), every input of the fill is unchanged: the plot (owner, city, route, units,
//      revealed and visible state), the team's wars and the unit. The fill itself only reads (no lazy cache, no counter,
//      no hook under the guard). A danger rebuild (CvDangerPlots::UpdateDanger, which can run lazily inside a search
//      and raises the city bombard range hook) ends the shortlist: from then on every fill is stock's. The restored data
//      are bit for bit stock's: the fill fields come from the record, the end-turn danger is "unknown" (stock's fill
//      resets it) and its stale value is left as stock leaves it, the generation id is the search's.
//   2. The empty-plot early out (site mission_extra), in every unit path search the guard allows: on a visible plot with
//      no unit, isVisibleEnemyUnit, isVisibleEnemyDefender and isNeutralUnit are false and CanStackUnitAtPlot is
//      0 < getUnitLimit() (CountStackingUnitsAtPlot walks the empty unit list or returns 0 earlier), so the fill sets
//      bUnitStackingLimitReached = getUnitLimit() <= 0 and leaves the three flags at their false defaults. Skipped are
//      only reads.
// G20, key AiDirectConnections (VP64MtAi::ITEM_DIRECT_CONNECTIONS), site direct_connections:
//   CvCityConnections::UpdateRouteInfo asks the step finder for the plots a city reaches by road, railroad and water
//   (GetPlotsInReach with PT_CITY_CONNECTION_LAND or _WATER, no destination). Those searches have no cost function (each
//   step costs PATH_BASE_COST), no heuristic (no destination), and validity functions that depend on the entered plot only;
//   the open list then pops by cost, ties by row and column, so stock's result is a breadth-first flood listed level by
//   level in ascending plot index. DirectPlots computes that list with the same validity functions and the same river
//   edges (AddCityConnectionRiverConnections), with the same path length and normalized distance per plot, and leaves the
//   step finder as the next search would find it after stock's (configuration, one generation used, start and no
//   destination, the node lists reset). Stock's search runs instead while another step finder search is open (a lazy
//   city connection update inside its callbacks: stock's nested search changes the outer search's nodes).
#pragma once
#if defined(VP64_MT_AI_C7B)

#include "VP64MtAiC7b.h"
#include "CvAStar.h"
#include <vector>

namespace VP64MtAiC7bC
{
	// G17: the shortlist of one FindBestReachableMissionPlot call (iChecks exact searches of pUnit). Open only when the
	// key and the guard are on and the unit qualifies; Close (or the destructor) ends it.
	class Shortlist
	{
	public:
		Shortlist(const CvUnit* pUnit, int iChecks);
		~Shortlist();
		void Close();

		// the per-search hooks (CvAStar.cpp, through ShortlistBegin and ShortlistBound)
		void Begin(const CvAStar* pFinder, const CvUnit* pUnit);
		bool Bound(const CvAStar* pFinder) const;
		// UpdateNodeCacheData: true when the node got this shortlist's earlier fill of its plot (then the fill is done)
		bool Restore(CvAStarNode* pNode, unsigned int uGeneration);
		// UpdateNodeCacheData, after stock's fill: kept for the later searches (verify mode: compared with the record)
		void Record(const CvAStarNode* pNode);
		void Interrupt() { m_bInterrupted = true; }

	private:
		Shortlist(const Shortlist&);
		Shortlist& operator=(const Shortlist&);

		bool m_bOpen;
		bool m_bInterrupted;
		const CvUnit* m_pUnit;
		int m_iChecks;
		int m_iSearches;
		int m_iFlags;
		int m_iTurn;
		int m_iSlice;
		int m_iX;
		int m_iY;
		int m_iMoves;
		const CvAStar* m_pBound;
		unsigned int m_uStamp;
		std::vector<CvPathNodeCacheData> m_vRecords; // per plot index; iGenerationID 0 = not filled in this shortlist
	};

	// UnitPathInitialize: binds this search to the shortlist open on this thread, or ends that shortlist if the search
	// is not one of its own
	void ShortlistBegin(const CvAStar* pFinder, const CvUnit* pUnit);
	// UpdateNodeCacheData: the shortlist this search is bound to, or NULL
	Shortlist* ShortlistBound(const CvAStar* pFinder);
	// CvDangerPlots::UpdateDanger: a danger rebuild ends the open shortlist (from then on every fill is stock's)
	void ShortlistInterrupt();

	// G17's early out in UpdateNodeCacheData (the visible-plot branch): true when the plot has no unit and the key is on;
	// then the fill's unit flags are set here (the three visibility flags stay false) and stock's queries are skipped
	bool EmptyPlotFill(const CvPlot* pPlot, const CvUnit* pUnit, bool bPlotOccupancyOverride, CvPathNodeCacheData& kData);

	// G20: CvAStar::FindPathWithCurrentConfiguration counts the step finder's open searches
	struct StepDepth
	{
		explicit StepDepth(const CvAStar* pFinder);
		~StepDepth();
		const bool m_bStep;
	private:
		StepDepth(const StepDepth&);
		StepDepth& operator=(const StepDepth&);
	};

	// G20: GC.GetStepFinder().GetPlotsInReach(iX, iY, data) for UpdateRouteInfo; the flood when the key and the guard are
	// on and the search qualifies (the result has no lookup index: UpdateRouteInfo only iterates it)
	ReachablePlots DirectPlots(int iX, int iY, const SPathFinderUserData& data);
}

#endif
