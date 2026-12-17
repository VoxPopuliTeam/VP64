// VP64MtAiC7aDanger.h: item G12 of child C7a of the port of the "VP64 Multithreaded AI" build (c5-64bit-patch epic 5628,
// ticket 5638), key AiDangerFirstReach (VP64MtAi::ITEM_DANGER_FIRST_REACH), off by default. x64 fork only. Seen only
// inside `#if defined(VP64_MT_AI_C7A)`; the definitions are in VP64MtAiC7aDanger.inl, included at the end of
// CvDangerPlots.cpp.
//
// Origin: adapted from OberjarlMagnus's build "VP64 Multithreaded AI" v0.1.0-beta
// (github.com/OberjarlMagnus/Experimental-Build-VP64-5.5.1-, source zip of gameplay revision 676ffbfeb; files
// LabFogOffsets.h and CvDangerPlots.cpp (AddFogDanger)), itself a derivative of the Vox Populi DLL and under its licence
// (License.rtf). Reworked for this fork: the key and the guard come from C7a's frame (VP64MtAiC7a::On) instead of the
// build's always-on code; the build's LabFog namespace is this file's; the domain test and the plot index are read from
// the plot as stock reads them; verify mode (VP64_MT_AI_C7A_VERIFY). The analysis (each stock function an item skips
// and its side effects) is in c5-64bit-patch research/08-performance/mt-ai-c7a.md.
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
#pragma once
#if defined(VP64_MT_AI_C7A)

#include "VP64MtAiC7a.h"
#include <vector>

struct CvDangerPlotContents;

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
}

#endif
