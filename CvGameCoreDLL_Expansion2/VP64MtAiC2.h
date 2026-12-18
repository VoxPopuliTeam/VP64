// VP64MtAiC2.h: child C2 of the port of the "VP64 Multithreaded AI" build (c5-64bit-patch epic 5628, ticket 5633): the
// trade path searches of CvGameTrade::UpdateTradePathCache in parallel (key AiParallelTrade, inventory row G2) and the
// trade bounds (key AiTradeBounds, row G3), both off by default. x64 fork only. Seen only inside
// `#if defined(VP64_MT_AI_C2)`: with the define off this file is not included and the DLL is the base's. The define
// comes from this file's marker row in c5-64bit-patch tools/x64-dll/build.py. The branch is cut from child C1's
// (VP64MtAi.h: the executor, the key accessor and the guard every item shares), so both defines are on.
//
// Origin: adapted from OberjarlMagnus's build "VP64 Multithreaded AI" v0.1.0-beta
// (github.com/OberjarlMagnus/Experimental-Build-VP64-5.5.1-, source zip of gameplay revision 676ffbfeb; files
// LabTrade.h, LabTrade.inl, LabTradeRange.h, LabTradeBounds.inl and their call sites in CvTradeClasses.cpp and
// CvAStar.cpp), itself a derivative of the Vox Populi DLL and under its licence (License.rtf). Reworked for this fork
// in the form of child C6 (VP64MtAiC6.h, army paths):
//   - keys from C1's accessor (VP64MtAi::ItemOn), not the build's environment switches VP64_LAB_TRADE (compiled
//     default "parallel") and VP64_MT_TRADE_BOUND (compiled default "on"); verify mode is a test switch of its own.
//   - the private finder runs its own copy of FindPathWithCurrentConfiguration's loop for a search without a
//     destination; its callbacks are stock's trade callbacks over a snapshot, and before every batch the finder checks
//     that CvStepFinder::Configure still sets the callbacks this copy models (else stock runs).
//   - the trade package of ticket 4808 (VP64SpeedTrade.inl, TR3/TR4: a search whose inputs did not change returns its
//     kept result) stays in charge: a search it would answer from its store is not sent to a worker, and a search a
//     worker answered is stored there with the plots its callbacks touched, as stock's search would have been. The
//     build sent every search to the workers and bypassed that store.
//   - not taken: the build's private bucket-queue flood (LabTradeQueue.h), its cross-call row reuse (LabTradeReuse.h,
//     LabTradeRetire.h), the route scoring on workers (LabRouteScore.h/.inl, LabTradeTilePlan.h; the author measured
//     the same scoring 1.5-1.7 % slower in his later 0.2Alpha series), the trace and PGO capture files.
// The analysis (the stock functions this replaces, their side effects, the shared state and why the game stays the
// same) is in c5-64bit-patch research/08-performance/mt-ai-c2.md.
//
// What it does:
//   AiParallelTrade (G2): UpdateTradePathCache asks, for each of the player's cities in turn, GC.GetStepFinder()
//   .GetMultiplePaths for PT_TRADE_WATER and then PT_TRADE_LAND (a step finder flood without a destination and the
//   paths to every city plot). With the key on, TradePaths takes one snapshot of what those searches read (per plot
//   what the four trade callbacks read for this player), runs every search the trade package will not answer as one
//   batch on the executor, each lane with a private CvStepFinder over the snapshot, and hands the rows back to the loop
//   in its own order. The game thread holds the game-core lock from the snapshot to the last row.
//   AiTradeBounds (G3), exact removals of work: (a) in a private trade search a child whose known cost is at most its
//   parent's plus the smallest trade step (30 on land, 120 on water) is not tested (LinkChild could not link it);
//   (b) CvPlayerTrade::UpdateFurthestPossibleTradeRoute's TR7 walk skips a destination whose cached path length is not
//   above the longest found so far (its length can only be that cached value or none).
//
// Rules:
//   - G2 is off unless VP64MtAi::ItemOn(ITEM_PARALLEL_TRADE) (key on, AiWorkerThreads > 0, not multiplayer, the game
//     core's update, core debugging off) and no path finder or trade package test build is on. G3 (b) needs
//     ItemOn(ITEM_TRADE_BOUNDS); G3 (a) needs that and a G2 batch. Multiplayer always runs stock.
//   - a row is used only for the origin and search data it was built for, in the same turn slice; any doubt runs
//     stock's search for the rest of the call.
//   - with the keys on the game is the same game: every row equals stock's GetMultiplePaths answer, the trade
//     package's store is the store stock's searches leave, and the shared step finder's generation id and P5
//     destination stamp move as stock's searches would move them.
// Tests:
//   VP64_MT_AI_C2_VERIFY = 1 (tests only): every search runs on the workers, stock's searches run too, the rows are
//   compared and stock's are used; the TR7 walk's skip (G3 b) is off. The game is then stock's.
//   VP64_MT_AI_C2_DIR = a folder: VP64MtAiC2-<pid>.txt is rewritten there at most once a second after an
//   UpdateTradePathCache call and at CvGame::uninit: the keys, the lanes, verify mode and the counters.
#pragma once
#if defined(VP64_MT_AI_C2)

#if !defined(VP64_MT_AI_C1)
#error VP64_MT_AI_C2 needs VP64_MT_AI_C1 (VP64MtAi.h: the executor, the key accessor and the guard)
#endif
#include "VP64MtAi.h"
#include <map>
#include <vector>

class CvPlayer;
class CvPlot;
struct SPath;
struct SPathFinderUserData;

namespace VP64MtAiC2
{
	enum Stat
	{
		STAT_CALLS = 0,			// UpdateTradePathCache calls with G2 on (key and guards) and at least one city
		STAT_BUILT,				// batches built (every job's row ready)
		STAT_REFUSED,			// batches not built: a job outside the model, the executor refused, a failure
		STAT_SMALL,				// batches not started: fewer searches left than the lower limit (stock is cheaper)
		STAT_JOBS,				// searches run on the executor
		STAT_PREDICTED_HITS,	// searches the trade package's store was expected to answer (not sent to a worker)
		STAT_ROWS_TAKEN,		// rows from the workers handed to UpdateTradePathCache in place of stock's search
		STAT_ROWS_STORE,		// rows the trade package's store answered (as in stock)
		STAT_ROWS_STOCK,		// rows stock's search answered (no batch, dropped, or a store miss without a row)
		STAT_DROPPED,			// batches dropped while being read (another origin or data, another turn slice)
		STAT_COMPARED,			// verify mode: rows compared with stock's
		STAT_MISMATCHES,		// verify mode: rows that differed from stock's (stock's were used)
		STAT_PATHS,				// paths in the rows built
		STAT_MICROSECONDS,		// executor time of the batches (Report::microseconds)
		STAT_CAPTURE_MICROSECONDS,	// game-thread time of the snapshots
		STAT_LANES,				// sum of the lanes the batches ran on
		STAT_BOUND_TESTED,		// G3 (a): children tested in private searches
		STAT_BOUND_SKIPPED,		// G3 (a): of them skipped by the bound
		STAT_TR7_VISITED,		// G3 (b): destinations walked by UpdateFurthestPossibleTradeRoute's TR7 walk
		STAT_TR7_SKIPPED,		// G3 (b): of them skipped by the bound
		NUM_STATS
	};

	// VP64_MT_AI_C2_VERIFY (tests only), read once per process
	bool Verify();
	void Count(Stat eStat, long long iAmount = 1);
	// rewrites the counters file when VP64_MT_AI_C2_DIR is set: Flush at once, MaybeFlush at most once a second
	void Flush();
	void MaybeFlush();
	// frees the lanes' private finders (CvGame::uninit, after VP64MtAi::Stop); false while a batch is being built
	bool Release();
	// G3 (b): the bound of UpdateFurthestPossibleTradeRoute's TR7 walk is on for this call
	bool TradeBoundsOn();

	struct Batch;

	// one UpdateTradePathCache call's trade paths; declared after the trade package's scope opened (VP64Trade::Begin)
	// and before the origin loop
	class TradePaths
	{
	public:
		TradePaths(CvPlayer& kPlayer, const std::vector<CvPlot*>& vDestPlots);
		~TradePaths();
		// true: kRow holds what GC.GetStepFinder().GetMultiplePaths(pOrigin, vDestPlots, kData) returns, and the trade
		// package and the step finder are left as that call leaves them. Called for each search in the loop's order;
		// false means the caller runs stock's search (then Check).
		bool Take(const CvPlot* pOrigin, const std::vector<CvPlot*>& vDestPlots, const SPathFinderUserData& kData,
			std::map<int, SPath>& kRow);
		// after stock's search of a row Take refused: verify mode compares it with the batch's row
		void Check(const std::map<int, SPath>& kRow);
	private:
		TradePaths(const TradePaths&);
		TradePaths& operator=(const TradePaths&);
		Batch* m_pBatch;
	};
}

#endif
