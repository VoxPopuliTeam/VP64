// VP64MtAiC7aSight.h: item G18 of child C7a of the port of the "VP64 Multithreaded AI" build (c5-64bit-patch epic
// 5628, ticket 5638): the sight of range-1 border plots in CvTacticalAI::UpdateVisibility computed in one pass and
// applied in stock's order, behind the key AiSightFastPass (VP64MtAi::ITEM_SIGHT_FAST_PASS, threaded: it also needs
// AiWorkerThreads), off by default. x64 fork only. Seen only inside `#if defined(VP64_MT_AI_C7A)`; the definitions are
// in VP64MtAiC7aSight.inl, included at the end of CvTacticalAI.cpp.
//
// Origin: adapted from OberjarlMagnus's build "VP64 Multithreaded AI" v0.1.0-beta
// (github.com/OberjarlMagnus/Experimental-Build-VP64-5.5.1-, source zip of gameplay revision 676ffbfeb; files
// LabSightKernel.h, LabSightBatch.h, LabSightPass.h, CvTacticalAI.cpp (UpdateVisibility, UpdateVisibilityFromBorders)),
// itself a derivative of the Vox Populi DLL and under its licence (License.rtf). Reworked for this fork: the key and
// guard come from C7a's frame (VP64MtAiC7a::On(SITE_SIGHT_PASS), once per UpdateVisibility) instead of the build's
// per-update frame and its environment switch (VP64_MT_SIGHT_MODE); the batch runs on C1's executor (VP64MtAi::Run);
// no trace (LabSightTrace.h, VP64_MT_SIGHT_TRACE), no forced fallback mode; the build's verify mode (an oracle inside
// every write of ChangeKnownAdjacentSight) is replaced by an after-state comparison (C7a's test switch
// VP64_MT_AI_C7A_VERIFY): stock's call runs, then its 19 scratchpad values and the known visibility counts of its 19
// tiles are compared with the pass's answer. Border calls are taken only from the CvTacticalAI that opened the pass, on
// the thread that opened it.
//
// What it replaces. UpdateVisibility resets every plot's known visibility, then for every revealed plot in index order
// calls UpdateVisibilityFromBorders (a plot owned by another team: ChangeKnownAdjacentSight(owner team, the minor's
// ally team, PLOT_VISIBILITY_RANGE, NO_DIRECTION)) and, for a visible plot, UpdateVisibilityFromUnits (the units' sight,
// also through ChangeKnownAdjacentSight on the same scratchpad). For range 1 at an interior plot (x and y at least 2
// from the grid's edges, so no wrap and no missing neighbour) ChangeKnownAdjacentSight visits the plot and its 18 plots
// of rings 1 and 2, and every scratchpad value it reads is one it wrote earlier in the same call; its writes and its
// IncreaseKnownVisibilityCount calls are therefore a function of the 19 plots' seeThroughLevel(true / false), the
// center's seeFromLevel(owner team), the owner team and the ally team. The pass captures those inputs after the reset,
// computes every source's 19 values and visibility mask (on the executor from 4096 sources), and at each live call
// whose plot, teams and center level match the next captured source writes the same values and makes the same
// IncreaseKnownVisibilityCount calls in stock's order. The skipped functions (seeThroughLevel, seeFromLevel,
// plotDirection, plotDistance, plotXYWithRangeCheck, hexDistance, shouldProcessDisplacementPlot, the direction tables)
// are reads with no side effect; the scratchpad is read only inside ChangeKnownAdjacentSight. Any mismatch, an edge
// plot, a range other than 1 or a failed batch gives stock's call for that plot (and for the rest of the pass after a
// mismatch). The analysis: c5-64bit-patch research/08-performance/mt-ai-c7a.md.
// Only in a game of Vox Populi (MOD_BALANCE_VP), as the build, and only with at least 1024 owned plots, 1024 plots
// revealed to the team and 1024 interior border sources (the build's thresholds). Tests only:
// VP64_MT_AI_C7A_SIGHT_MIN = n sets the three thresholds (and the executor's 4096) to n, so small identity games take
// the pass too.
#pragma once
#if defined(VP64_MT_AI_C7A)

#include "VP64MtAiC7a.h"

class CvTacticalAI;
class CvPlot;

namespace VP64MtAiC7aSight
{
	struct PassData;

	// One per CvTacticalAI::UpdateVisibility, declared at its start: the key is read here (On(SITE_SIGHT_PASS)).
	class Pass
	{
	public:
		explicit Pass(const CvTacticalAI* pOwner);
		~Pass();
		// right after the reset of every plot's known visibility: capture and compute (or stay inactive)
		void Prepare(TeamTypes eTeam, PlayerTypes ePlayer);
	private:
		Pass(const Pass&);
		Pass& operator=(const Pass&);
		PassData* m_pData;
		bool m_bOpened;
	};

	// UpdateVisibilityFromBorders: true = the plot's ChangeKnownAdjacentSight(eOwner, eAlly, iRange, NO_DIRECTION) was
	// carried out (by the pass, or by stock's call in verify mode); false = the caller makes stock's call.
	bool Border(const CvTacticalAI* pOwner, CvPlot* pPlot, TeamTypes eOwner, TeamTypes eAlly, int iRange);
}

#endif
