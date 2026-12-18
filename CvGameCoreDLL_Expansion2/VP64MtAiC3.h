// VP64MtAiC3.h: child C3 of the port of the "VP64 Multithreaded AI" build (c5-64bit-patch epic 5628, ticket 5634):
// the game's two city distance maps built in parallel, each behind its own key, off by default.
//   G4  AiParallelDistance  CvDistanceMapByPathLength::Update (the closest city by army steps, CvGame's
//                           m_cityDistancePathLength): every city's step finder flood on its own lane.
//   G5  AiParallelGeometry  CvDistanceMapByPlots::Update (the closest city by plot distance, m_cityDistancePlots):
//                           the plots split into ranges, one range per job.
// x64 fork only. Seen only inside `#if defined(VP64_MT_AI_C3)`: with the define off this file is not included and the
// DLL is the base's. The define comes from this file's marker row in c5-64bit-patch tools/x64-dll/build.py. The branch
// is cut from child C1's (VP64MtAi.h: the executor, the key accessor and the guard every item shares), so both defines
// are on.
//
// Origin: adapted from OberjarlMagnus's build "VP64 Multithreaded AI" v0.1.0-beta
// (github.com/OberjarlMagnus/Experimental-Build-VP64-5.5.1-, source zip of gameplay revision 676ffbfeb; files
// LabDistance.h, LabDistance.inl, LabGeometry.h, LabGeometry.inl, BetaDistance.h and the two Update functions in
// CvDistanceMap.cpp), itself a derivative of the Vox Populi DLL and under its licence (License.rtf). Reworked for this
// fork:
//   - the keys come from C1's accessor (VP64MtAi::ItemOn: the item's key, AiWorkerThreads > 0, the guard), not the
//     build's environment switches VP64_MT_DISTANCE and VP64_MT_GEOMETRY (compiled default on); verify mode is a test
//     switch of its own. No trace files, no fault injection, no "folded" distance variant
//     (VP64_MT_GEOMETRY_DISTANCE), no background overlap mode (Begin/Join).
//   - G4's step costs and validity answers are not written into the code (the build's LabDistance::EdgeCost has the
//     army step scales and a base of 120 as constants, its CanEnter the wildcard domain rules): before every batch the
//     game thread asks the callbacks CvStepFinder::Configure installs for this search (ArmyStepCost or P5's
//     VP64P5ArmyStepCost, ArmyStepValidMixed/Land/Water or P5's wrappers) for every step of the map, and the lanes'
//     private finders read those answers. A rule change in game data or in those functions reaches the batch.
//   - G4's cache question: the stock army step cost reads the closest-city-by-plots map (CvGame::
//     GetClosestCityDistanceInPlots), which rebuilds that map if it is dirty. The build proved a read from the rows a
//     search returned and fell back to stock when it could not; here each private search records whether stock's cost
//     callback would have read the map (the same rule as the configured callback), and the game thread makes that one
//     read after the batch: the map is rebuilt exactly when stock would have rebuilt it, with the same game state.
//   - G4's private finder runs its own copy of FindPathWithCurrentConfiguration's loop without the debug block (the
//     path log globals, the run-time histogram), and CvAStar::Reset leaves the path log globals alone in it
//     (CvAStar::m_bVP64MtAiC3Private); the shared step finder's generation id moves as the skipped searches would
//     have moved it (CvAStar::VP64MtAiC3RetireSearch).
//   - G5 keeps the build's kernel (hex coordinates captured once, the closest city per plot with stock's tie rule);
//     the rows go into the maps through CvDistanceMap::VP64MtAiC3Assign.
// The analysis (the stock functions these replace, every side effect they skip, why the game stays the same) is in
// c5-64bit-patch research/08-performance/mt-ai-c3.md.
//
// Rules:
//   - off unless VP64MtAi::ItemOn(item) (key on, AiWorkerThreads > 0, not multiplayer, the game core's update, core
//     debugging off) and no path finder test build is on (OPENLIST/P5/P6/P14 verify or spoil; G4 only). Multiplayer
//     always runs stock.
//   - any doubt (a step the model has no answer for, a configured callback this item does not know, a refused or
//     failed batch, a city that is not the batch's next) runs stock for the whole update.
//   - with a key on the game is the same game: G4's rows equal stock's GetPlotsInReach rows and are applied by stock's
//     own UpdateDistanceIfLower and tie rule in stock's order; G5's values equal stock's per plot.
// Tests:
//   VP64_MT_AI_C3_VERIFY = 1 (tests only): the batches run, stock runs too and is used, and the two are compared
//   (rows per city and the closest-city map read for G4, every value of every map for G5). The game is then stock's.
//   VP64_MT_AI_C3_DIR = a folder: VP64MtAiC3-<pid>.txt is rewritten there at most once a second after an update and at
//   CvGame::uninit: the keys, the lanes, verify mode and the counters.
#pragma once
#if defined(VP64_MT_AI_C3)

#if !defined(VP64_MT_AI_C1)
#error VP64_MT_AI_C3 needs VP64_MT_AI_C1 (VP64MtAi.h: the executor, the key accessor and the guard)
#endif
#include "VP64MtAi.h"
#include <climits>
#include <vector>

class CvCity;
class CvDistanceMap;
class ReachablePlots;

namespace VP64MtAiC3
{
	enum Stat
	{
		STAT_PATH_CALLS = 0,	// path length updates with the item on
		STAT_PATH_BUILT,		// batches built (every city's rows ready)
		STAT_PATH_REFUSED,		// batches not built: outside the model, the executor refused, a failure
		STAT_PATH_TAKEN,		// updates answered by the batch (stock's searches skipped)
		STAT_PATH_DROPPED,		// batches dropped while being applied (a city that is not the batch's next)
		STAT_PATH_JOBS,			// searches run on the executor
		STAT_PATH_ROWS,			// rows built
		STAT_PATH_MAP_READS,	// updates whose batch made the closest-city map read stock's cost callback makes
		STAT_PATH_COMPARED,		// verify mode: cities compared with stock's rows
		STAT_PATH_MISMATCHES,	// verify mode: cities whose rows differed (stock's were used)
		STAT_PATH_READ_MISMATCHES, // verify mode: updates where the predicted map read differed from stock's
		STAT_PATH_MICROSECONDS,	// executor time of the path batches
		STAT_GEO_CALLS,			// plot distance updates with the item on
		STAT_GEO_BUILT,			// batches built
		STAT_GEO_REFUSED,		// batches not built
		STAT_GEO_TAKEN,			// updates answered by the batch
		STAT_GEO_COMPARED,		// verify mode: maps compared with stock's
		STAT_GEO_MISMATCHES,	// verify mode: maps that differed (stock's were used)
		STAT_GEO_MICROSECONDS,	// executor time of the geometry batches
		STAT_LANES,				// sum of the lanes the batches ran on
		NUM_STATS
	};

	// VP64_MT_AI_C3_VERIFY (tests only), read once per process
	bool Verify();
	void Count(Stat eStat, long long iAmount = 1);
	// rewrites the counters file when VP64_MT_AI_C3_DIR is set: Flush at once, MaybeFlush at most once a second
	void Flush();
	void MaybeFlush();
	// frees the lanes' private step finders (CvGame::uninit, after VP64MtAi::Stop); false while a batch is being built
	bool Release();

	// -----------------------------------------------------------------------------------------------------------------
	// G4: one CvDistanceMapByPathLength::Update
	struct PathRow
	{
		int iPlot;			// the plot index (CvMap::plotNum)
		int iSteps;			// the node's turn count (the step finder counts steps as turns): stock's iPathLength
		int iMoves;			// the node's moves (always 0 in the step finder)
		int iKnownCost;		// the node's known cost (verify mode compares stock's normalized distance from it)
	};

	struct PathJob;
	struct PathWork;

	// declared in the update before anything else of it; holds the game-core lock from Build to its end, as stock
	// holds it in each search
	class PathBatch
	{
	public:
		PathBatch();
		~PathBatch();
		// true: every city's rows are ready (verify mode: also true, Verifying() then says stock must run)
		bool Build(PathType ePath, int iMaxTurns);
		bool Verifying() const;
		// the next city's rows in stock's player and city order; NULL: not the batch's next city (stock runs)
		const std::vector<PathRow>* Take(int iPlayer, const CvCity* pCity);
		// after the last city: every job was taken; makes the closest-city map read stock would have made and moves
		// the shared step finder's generation id; false: stock runs
		bool Finish();
		// verify mode, in stock's loop: compares stock's rows of this city with the batch's
		void Check(int iPlayer, const CvCity* pCity, const ReachablePlots& kStock);
		// verify mode, after stock's loop: was the closest-city map read as the batch predicted
		void CheckEnd();
	private:
		PathBatch(const PathBatch&);
		PathBatch& operator=(const PathBatch&);
		PathWork* m_pWork;
		bool m_bLocked;
	};

	// -----------------------------------------------------------------------------------------------------------------
	// G5: one CvDistanceMapByPlots::Update
	// one plot's value: the layout and the default of CvDistanceMap::SContent (SHRT_MAX, no owner 0xFFFF, no city -1)
	struct GeometryValue
	{
		unsigned short distance;
		unsigned short owner;
		int feature;
		GeometryValue() : distance(SHRT_MAX), owner(0xFFFF), feature(-1) {}
	};

	bool GeometryOn();
	// the three maps of CvDistanceMapByPlots::Update (kPlayers: MAX_MAJOR_CIVS maps, an alive major's filled, the
	// others empty, as stock leaves them); false: nothing usable, stock runs
	bool BuildGeometry(CvDistanceMap& kAll, CvDistanceMap& kMajors, std::vector<CvDistanceMap>& vPlayers);
}

#endif
