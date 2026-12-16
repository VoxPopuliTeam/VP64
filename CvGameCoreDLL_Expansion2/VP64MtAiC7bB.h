// VP64MtAiC7bB.h: part of child C7b of the port of the "VP64 Multithreaded AI" build (c5-64bit-patch epic 5628, ticket
// 5639), item G14, behind its own key, off by default:
//   AiSettleShortcut    (G14) CvPlayer::GetBestSettlePlot without a unit and without logging: a plot whose cached found
//                             value already fails the loop's final test is not scored again
// x64 fork only. Seen only inside `#if defined(VP64_MT_AI_C7B)` (included from CvBuildingClasses.h, so every unit of the
// precompiled header sees it).
//
// Origin: adapted from OberjarlMagnus's build "VP64 Multithreaded AI" v0.1.0-beta
// (github.com/OberjarlMagnus/Experimental-Build-VP64-5.5.1-, source zip of gameplay revision 676ffbfeb), itself a
// derivative of the Vox Populi DLL and under its licence (License.rtf). Files: LabRankGuard.h (Reject), the skip in
// CvPlayer.cpp GetBestSettlePlot, IsClosestCityPlotsMapDirty in CvGame.h.
// Reworked for this fork: the key comes from C1's accessor (VP64MtAiC7b::On), not the build's environment switch
// (VP64_MT_SETTLE_RANK, compiled default on); no trace files (LabRankTrace.h); the build's verify mode is the frame's
// one test switch. Left out: the build's per-call landmass city count cache (LabSettlementLand.h): exact (no city is
// founded or lost inside the loop), but it saves only a short sum over a landmass's areas per plot that reaches it and
// needs the lock, closest-city map and tactical map checks of its own (c5-64bit-patch research/08-performance/
// mt-ai-c7b.md).
//
// Why the game stays the same (the proof in full in the research file above):
//   G14: the skip needs the player's found-value cache filled this turn (so CvPlot::getFoundValue would only read it)
//     and the closest-city map clean (so GetCityDistanceInPlots would not rebuild it); every other call the skip leaves
//     out (IsPlotTargetedForCity, MapToPercent, the landmass and capital look-ups, isCoastalLand with its cached flag)
//     only reads. The cached value is the value stock would read, and it fails the test that stock applies before a
//     plot enters vSettlePlots, so the list, its stable sort and the answer are stock's.
// Verify (VP64_MT_AI_C7B_VERIFY = 1, tests only): the skipped plot is scored the stock way, and a mismatch is counted
// when stock reads another value there or keeps the plot for the list.
#pragma once
#if defined(VP64_MT_AI_C7B)

#include "VP64MtAiC7b.h"

namespace VP64MtAiC7bB
{
	// G14: may GetBestSettlePlot skip scoring a plot? (the build's LabRank::Reject) bCurrent: the found-value cache was
	// filled this turn for every plot; bDirty: the closest-city map by plots waits for its lazy rebuild; iScore: the cached
	// found value. True only when stock's final test (`(cities == 0 && value < 0) || (cities > 0 && value <= 0)`) would
	// drop the plot with that value.
	inline bool SettleReject(bool bCurrent, bool bDirty, int iCities, int iScore)
	{
		return bCurrent && !bDirty && iCities >= 0 && (iScore < 0 || (iScore == 0 && iCities > 0));
	}
}

#endif
