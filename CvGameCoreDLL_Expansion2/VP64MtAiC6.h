// VP64MtAiC6.h: child C6 of the port of the "VP64 Multithreaded AI" build (c5-64bit-patch epic 5628, ticket 5637):
// the army paths of CvMilitaryAI::UpdateAttackTargets in parallel, behind the key AiParallelArmyPaths, off by default.
// x64 fork only. Seen only inside `#if defined(VP64_MT_AI_C6)`: with the define off this file is not included and the
// DLL is the base's. The define comes from this file's marker row in c5-64bit-patch tools/x64-dll/build.py. The branch
// is cut from child C1's (VP64MtAi.h: the executor, the key accessor and the guard every item shares), so both defines
// are on.
//
// Origin: adapted from OberjarlMagnus's build "VP64 Multithreaded AI" v0.1.0-beta
// (github.com/OberjarlMagnus/Experimental-Build-VP64-5.5.1-, source zip of gameplay revision 676ffbfeb; files
// ArmyPathBatch.inl, ArmyPathWorker.h, ArmyPathWorker.inl, the call site in CvMilitaryAI.cpp and the release in
// CvGame::uninit), itself a derivative of the Vox Populi DLL and under its licence (License.rtf). Reworked for this
// fork:
//   - the key comes from C1's accessor (VP64MtAi::ItemOn: AiParallelArmyPaths, AiWorkerThreads > 0, the guard), not the
//     build's environment switch VP64_MT_ARMY_PATH (compiled default on); verify mode is a test switch of its own.
//   - the private finder runs its own copy of FindPathWithCurrentConfiguration's loop for a search without a
//     destination, so the shared path log globals and the debug run-time histogram of that function are never written
//     from a worker; CvAStar::Reset leaves those globals alone in a private finder (CvAStar::m_bVP64MtAiC6Private).
//   - the step costs are the stock army step costs written with PATH_BASE_COST (the build: a copy with its own base),
//     and the finder checks before every batch that CvStepFinder::Configure still sets the army callbacks this copy
//     models (else stock runs).
//   - the finders are allocated with CvAStar::Initialize; a stock P5 destination stamp step is kept with the generation
//     step (the build kept the generation only); no trace file (VP64_MT_ARMY_PATH_TRACE).
// The analysis (the stock functions this replaces, the state the parallel searches touch and why the game stays the
// same) is in c5-64bit-patch research/08-performance/mt-ai-c6.md.
//
// What it does: UpdateAttackTargets asks, for each of the player's cities in turn, GetArmyPathsFromCity(city, land)
// and (city, water): a step finder flood (PT_ARMY_LAND / PT_ARMY_WATER, no destination) and the paths to every
// foreign city plot the player knows. With the key on, ArmyPaths takes one snapshot of what those searches read (per
// plot: water, route, rough ground, city, and whether a land or a water army may enter it for this player; the target
// plots; per city the search data stock builds), runs every city's two searches as one batch on the executor, each
// lane with a private CvStepFinder over the snapshot, and hands the rows back to the loop in its own order. The game
// thread holds the game-core lock from the snapshot to the last row, as stock holds it in each search.
//
// Rules:
//   - off unless VP64MtAi::ItemOn(ITEM_PARALLEL_ARMY_PATHS) (key on, AiWorkerThreads > 0, not multiplayer, the game
//     core's update, core debugging off), the PlayerCanLiberate event is off (the scoring between two cities may raise
//     it, and a script could change what the next city's search reads), and no path finder test build is on
//     (OPENLIST/P5/P6/P14 verify or spoil). Multiplayer always runs stock.
//   - a row is used only for the city it was built for, in the same turn slice; any doubt (a job outside the copy's
//     model, a refused or failed batch, another city order) runs stock's two searches for the rest of the call.
//   - with the key on the game is the same game: every row equals stock's GetMultiplePaths answer, and the shared step
//     finder's generation id and P5 destination stamp move as stock's two searches would move them.
// Tests:
//   VP64_MT_AI_C6_VERIFY = 1 (tests only): the batch runs, stock's two searches run too, the rows are compared and
//   stock's are used. The game is then stock's.
//   VP64_MT_AI_C6_DIR = a folder: VP64MtAiC6-<pid>.txt is rewritten there at most once a second after an
//   UpdateAttackTargets call and at CvGame::uninit (the server ends with TerminateProcess, so nothing is written at
//   unload): the keys, the lanes, verify mode and the counters.
#pragma once
#if defined(VP64_MT_AI_C6)

#if !defined(VP64_MT_AI_C1)
#error VP64_MT_AI_C6 needs VP64_MT_AI_C1 (VP64MtAi.h: the executor, the key accessor and the guard)
#endif
#include "VP64MtAi.h"
#include <map>

class CvPlayer;
class CvCity;
struct SPath;

namespace VP64MtAiC6
{
	enum Stat
	{
		STAT_CALLS = 0,		// UpdateAttackTargets calls with the item on (key and guards) and at least one city
		STAT_BUILT,			// batches built (every job's row ready)
		STAT_REFUSED,		// batches not built: a job outside the model, the executor refused, a failure
		STAT_JOBS,			// searches run on the executor (two per city)
		STAT_ROWS_TAKEN,	// rows handed to UpdateAttackTargets in place of stock's search
		STAT_ROWS_STOCK,	// rows stock's search answered (no batch, or dropped)
		STAT_DROPPED,		// batches dropped while being read (another city, another turn slice)
		STAT_COMPARED,		// verify mode: rows compared with stock's
		STAT_MISMATCHES,	// verify mode: rows that differed from stock's (stock's were used)
		STAT_PATHS,			// paths in the rows built
		STAT_MICROSECONDS,	// executor time of the batches (Report::microseconds)
		STAT_LANES,			// sum of the lanes the batches ran on
		NUM_STATS
	};

	// VP64_MT_AI_C6_VERIFY (tests only), read once per process
	bool Verify();
	void Count(Stat eStat, long long iAmount = 1);
	// rewrites the counters file when VP64_MT_AI_C6_DIR is set: Flush at once, MaybeFlush at most once a second
	void Flush();
	void MaybeFlush();
	// frees the lanes' private finders (CvGame::uninit, after VP64MtAi::Stop); false while a batch is being built
	bool Release();

	struct Batch;

	// one UpdateAttackTargets call's army paths; declared before its city loop
	class ArmyPaths
	{
	public:
		explicit ArmyPaths(CvPlayer& kPlayer);
		~ArmyPaths();
		// true: kLand and kWater hold this city's rows, and stock's two GetArmyPathsFromCity calls are not needed.
		// Called once per city in the loop's order; false means the caller runs stock's two calls (then Check).
		bool Take(const CvCity* pCity, std::map<int, SPath>& kLand, std::map<int, SPath>& kWater);
		// after stock's two calls of a city Take refused: verify mode compares them with the batch's rows
		void Check(const std::map<int, SPath>& kLand, const std::map<int, SPath>& kWater);
	private:
		ArmyPaths(const ArmyPaths&);
		ArmyPaths& operator=(const ArmyPaths&);
		Batch* m_pBatch;
	};
}

#endif
