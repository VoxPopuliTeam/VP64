// VP64MtAiC3.inl: child C3 of the "VP64 Multithreaded AI" port (ticket 5634), included at the end of
// CvAStar.cpp inside `#if defined(VP64_MT_AI_C3)` (it names that file's army step cost callbacks to know which one
// CvStepFinder::Configure installed). What it does, where it came from and why it cannot change a game: VP64MtAiC3.h.
#include "VP64MtAiC3.h"
#include "CvDistanceMap.h"
#include <memory>

// the path finder's test builds count from every search in globals: G4 stays off in them
#if defined(VP64_SPEED_OPENLIST_VERIFY) || defined(VP64_SPEED_OPENLIST_SPOIL_EVERY) || \
	defined(VP64_SPEED_P5_VERIFY) || defined(VP64_SPEED_P5_SPOIL) || defined(VP64_SPEED_P5_SPOIL_EVERY) || \
	defined(VP64_SPEED_OPENLIST_SPOIL) || defined(VP64_SPEED_P6_VERIFY) || defined(VP64_SPEED_P6_SPOIL) || \
	defined(VP64_SPEED_P6_SPOIL_EVERY) || defined(VP64_SPEED_P14_VERIFY) || defined(VP64_SPEED_P14_SPOIL) || \
	defined(VP64_SPEED_P14_SPOIL_EVERY)
#define VP64_MT_AI_C3_TEST_BUILD 1
#else
#define VP64_MT_AI_C3_TEST_BUILD 0
#endif

namespace VP64MtAiC3
{
// ---------------------------------------------------------------------------------------------------------------------
// switches and counters
namespace
{
	long long s_aiStats[NUM_STATS] = {};

	const char* const s_aszStats[NUM_STATS] =
	{
		"path_calls", "path_built", "path_refused", "path_taken", "path_dropped", "path_jobs", "path_rows",
		"path_map_reads", "path_compared", "path_mismatches", "path_read_mismatches", "path_microseconds",
		"geo_calls", "geo_built", "geo_refused", "geo_taken", "geo_compared", "geo_mismatches", "geo_microseconds",
		"lanes"
	};

	bool ReadSwitch(const char* szName)
	{
		char szValue[16] = {};
		const DWORD n = GetEnvironmentVariableA(szName, szValue, sizeof(szValue));
		if (n == 0 || n >= sizeof(szValue))
			return false;
		return strcmp(szValue, "1") == 0 || _stricmp(szValue, "on") == 0;
	}

	struct ReportDir
	{
		char szPath[MAX_PATH + 64];
		ReportDir()
		{
			szPath[0] = 0;
			char szDir[MAX_PATH] = {};
			const DWORD n = GetEnvironmentVariableA("VP64_MT_AI_C3_DIR", szDir, sizeof(szDir));
			if (n == 0 || n >= sizeof(szDir))
				return;
			_snprintf_s(szPath, sizeof(szPath), _TRUNCATE, "%s\\VP64MtAiC3-%lu.txt", szDir, (unsigned long)GetCurrentProcessId());
		}
	};

	const char* ReportPath()
	{
		static const ReportDir s_kDir;
		return s_kDir.szPath[0] ? s_kDir.szPath : NULL;
	}

	// G4 is on for this update: C1's key, lanes and guard, not a path finder test build
	bool PathOn()
	{
		if (VP64_MT_AI_C3_TEST_BUILD)
			return false;
		return VP64MtAi::ItemOn(VP64MtAi::ITEM_PARALLEL_DISTANCE);
	}
}

bool Verify()
{
	static const bool s_bVerify = ReadSwitch("VP64_MT_AI_C3_VERIFY");
	return s_bVerify;
}

void Count(Stat eStat, long long iAmount)
{
	s_aiStats[eStat] += iAmount;
}

void Flush()
{
	const char* szPath = ReportPath();
	if (!szPath)
		return;
	FILE* pFile = NULL;
	if (fopen_s(&pFile, szPath, "w") != 0 || pFile == NULL)
		return;
	fprintf(pFile, "keys %s %d %s %d lanes %d test_build %d\nverify %d\n",
		VP64MtAi::Info(VP64MtAi::ITEM_PARALLEL_DISTANCE).szKey, VP64MtAi::KeyOn(VP64MtAi::ITEM_PARALLEL_DISTANCE) ? 1 : 0,
		VP64MtAi::Info(VP64MtAi::ITEM_PARALLEL_GEOMETRY).szKey, VP64MtAi::KeyOn(VP64MtAi::ITEM_PARALLEL_GEOMETRY) ? 1 : 0,
		VP64MtAi::Lanes(), VP64_MT_AI_C3_TEST_BUILD, Verify() ? 1 : 0);
	for (int i = 0; i < NUM_STATS; i++)
		fprintf(pFile, "%s %lld\n", s_aszStats[i], s_aiStats[i]);
	fclose(pFile);
}

void MaybeFlush()
{
	if (!ReportPath())
		return;
	static ULONGLONG s_uLast = 0;
	const ULONGLONG uNow = GetTickCount64();
	if (s_uLast != 0 && uNow - s_uLast < 1000)
		return;
	s_uLast = uNow;
	Flush();
}

// ---------------------------------------------------------------------------------------------------------------------
// G4: the step answers and the private finder (workers read only the grid and their own finder; nothing here calls
// the live map or the live game from a worker)
namespace
{
	// which plots the configured army step cost reads the closest-city-by-plots map for (CvGame::
	// GetClosestCityDistanceInPlots, which rebuilds that map when it is dirty): ArmyStepCost for an owned destination
	// plot; P5's VP64P5ArmyStepCost (VP64P5ArmyPlotFlags) for an owned plot on either side, the first time in a search.
	// Both only without MOVEFLAG_IGNORE_ENEMIES, which this update's search data never has.
	enum ReadRule
	{
		READ_DESTINATION = 0,
		READ_EITHER_SIDE
	};

	// one update's search data and the configured callbacks' answers for every step of the map (game thread)
	struct PathGrid
	{
		int iWidth, iHeight;
		bool bWrapX, bWrapY;
		SPathFinderUserData kData;			// stock's: SPathFinderUserData(NO_PLAYER, ePath, NO_PLAYER, iMaxTurns)
		CvAHeuristic pfHeuristic;			// what Configure installs (no destination here: never called, kept as stock)
		int iBasicPlotCost;					// what Configure sets
		ReadRule eReadRule;
		std::vector<int> vValidRoot;		// [plot]: udValid(NULL, plot)
		std::vector<int> vValid;			// [plot * 6 + i]: udValid(plot, its neighbour i)
		std::vector<int> vCost;				// [plot * 6 + i]: udCost(plot, its neighbour i)
		int iMinCost;						// the smallest cost of vCost that is not negative (a negative cost forbids the step)
		std::vector<unsigned char> vOwned;	// [plot]: CvPlot::isOwned
		PathGrid() : iWidth(0), iHeight(0), bWrapX(false), bWrapY(false), kData(NO_PLAYER, PT_ARMY_MIXED, NO_PLAYER, 0),
			pfHeuristic(NULL), iBasicPlotCost(0), eReadRule(READ_DESTINATION), iMinCost(0) {}
	};

	// a node's coordinates and its turn count are 16-bit; the costs below are summed in LinkChild's int
	bool GridFits(int iWidth, int iHeight)
	{
		return iWidth > 0 && iHeight > 0 && (long long)iWidth * iHeight <= SHRT_MAX;
	}

	// a CvStepFinder whose callbacks answer from the grid; one per lane, used by one thread at a time
	class Finder : public CvStepFinder
	{
	public:
		Finder() : m_pGrid(NULL), m_pJob(NULL)
		{
			m_bVP64MtAiC3Private = true;
		}

		// game thread: the nodes for this map
		bool Fit(int iWidth, int iHeight, bool bWrapX, bool bWrapY)
		{
			if (m_ppaaNodes == NULL || m_iColumns != iWidth || m_iRows != iHeight || m_bWrapX != bWrapX || m_bWrapY != bWrapY)
				Initialize(iWidth, iHeight, bWrapX, bWrapY);
			return m_ppaaNodes != NULL;
		}

		// game thread, once per update (lane 0's finder): Configure as stock's GetPlotsInReach does, check that the
		// configuration is one this copy models (no destination, extra children, begin or end hook; a cost callback whose
		// map read rule is known), and ask its callbacks for every step of the map
		bool Calibrate(PathGrid& g)
		{
			if (!Configure(g.kData))
				return false;
			if (udDestValid != NULL || udGetExtraChildrenFunc != NULL || udInitializeFunc != NULL || udUninitializeFunc != NULL ||
				udCost == NULL || udValid == NULL)
				return false;
#if defined(VP64_SPEED_P5)
			if (udCost == VP64P5ArmyStepCost)
				g.eReadRule = READ_EITHER_SIDE;
			else
#endif
			if (udCost == ArmyStepCost)
				g.eReadRule = READ_DESTINATION;
			else
				return false;
			g.pfHeuristic = udHeuristic;
			g.iBasicPlotCost = m_iBasicPlotCost;
			const CvAStarConst1Func pfCost = udCost;
			const CvAStarConst2Func pfValid = udValid;

			const int nPlots = g.iWidth * g.iHeight;
			g.vValidRoot.assign(nPlots, 0);
			g.vValid.assign((size_t)nPlots * 6, 0);
			g.vCost.assign((size_t)nPlots * 6, 0);

			// a fresh generation, as a search starts one: P5's per-plot memos of this finder are stamped with it
			NextGeneration();
			for (int iY = 0; iY < g.iHeight; iY++)
				for (int iX = 0; iX < g.iWidth; iX++)
				{
					const int iPlot = iY * g.iWidth + iX;
					const CvAStarNode* pNode = GetNodeMutable(iX, iY);
					g.vValidRoot[iPlot] = pfValid(NULL, pNode, m_sData, this);
					for (int i = 0; i < 6; i++)
					{
						const CvAStarNode* pNext = pNode->m_apNeighbors[i];
						if (pNext)
							g.vValid[(size_t)iPlot * 6 + i] = pfValid(pNode, pNext, m_sData, this);
					}
				}

			// the costs: the same callback, with MOVEFLAG_IGNORE_ENEMIES added to this finder's copy of the data. The
			// flag skips only the enemy-city block, which can change a cost only for a set player (ePlayer is NO_PLAYER
			// here) and would read the closest-city map now (that read is made after the batch, when stock makes it)
			m_sData.iFlags |= CvUnit::MOVEFLAG_IGNORE_ENEMIES;
			NextGeneration();
			g.iMinCost = INT_MAX;
			for (int iY = 0; iY < g.iHeight; iY++)
				for (int iX = 0; iX < g.iWidth; iX++)
				{
					const int iPlot = iY * g.iWidth + iX;
					const CvAStarNode* pNode = GetNodeMutable(iX, iY);
					for (int i = 0; i < 6; i++)
					{
						const CvAStarNode* pNext = pNode->m_apNeighbors[i];
						if (pNext)
						{
							const int iCost = pfCost(pNode, pNext, m_sData, this);
							// a negative cost (forbidden) is kept as stock returns it; a cost above this bound could make
							// LinkChild's sums overflow, where stock would compute the same overflow: not modelled
							if (iCost > PATH_BASE_COST * 1000)
								return false;
							g.vCost[(size_t)iPlot * 6 + i] = iCost;
							if (iCost >= 0 && iCost < g.iMinCost)
								g.iMinCost = iCost;
						}
					}
				}
			if (g.iMinCost == INT_MAX)
				g.iMinCost = 0;
			m_sData = g.kData;
			return true;
		}

		// any lane: stock's GetPlotsInReach for this job, on the grid
		void Search(const PathGrid& g, PathJob& kJob);

	private:
		void NextGeneration()
		{
			m_iCurrentGenerationID++;
			if (m_iCurrentGenerationID == 0)
				m_iCurrentGenerationID = 1;
		}

		int Index(const CvAStarNode* pNode) const
		{
			return pNode->m_iY * m_pGrid->iWidth + pNode->m_iX;
		}

		// the slot of the step parent -> node in the grid's tables; -1 when node is not one of parent's neighbours
		static int Step(const CvAStarNode* pParent, const CvAStarNode* pNode)
		{
			for (int i = 0; i < 6; i++)
				if (pParent->m_apNeighbors[i] == pNode)
					return i;
			return -1;
		}

		static int Valid(const CvAStarNode* parent, const CvAStarNode* node, const SPathFinderUserData&, const CvAStar* finder);
		static int Cost(const CvAStarNode* parent, const CvAStarNode* node, const SPathFinderUserData&, CvAStar* finder);

		// FindPathWithCurrentConfiguration for a search without a destination and without the begin, end and
		// destination hooks (Calibrate checked them), less its debug block (path log, run-time histogram: globals)
		void Flood(int iXstart, int iYstart);

		const PathGrid* m_pGrid;
		mutable PathJob* m_pJob;
	};
}

// one city's search: the inputs (game thread), the rows and the flags (its lane)
struct PathJob
{
	int iX, iY, iPlot, iOwner, iCity;
	std::vector<PathRow> vRows;
	bool bReadsMap;		// stock's cost callback would read the closest-city map in this search
	bool bBad;			// a step the grid has no answer for: the batch is not used
	PathJob() : iX(0), iY(0), iPlot(-1), iOwner(-1), iCity(-1), bReadsMap(false), bBad(false) {}
};

namespace
{
	int Finder::Valid(const CvAStarNode* parent, const CvAStarNode* node, const SPathFinderUserData&, const CvAStar* finder)
	{
		const Finder& kSelf = *static_cast<const Finder*>(finder);
		const PathGrid& g = *kSelf.m_pGrid;
		const int iTo = kSelf.Index(node);
		if (parent == NULL)
			return g.vValidRoot[iTo];
		// P5's PF13 (CvAStar::CreateChildren skips such a child only for P5's own cost callback, which a private finder
		// does not install): a child whose known cost is at most this node's plus the smallest step of the map cannot be
		// linked (LinkChild returns NS_OBSOLETE, or NS_FORBIDDEN for a negative cost, and changes nothing; a step finder
		// adds no stop node), so the look-up of its cost is left out. The map read of bReadsMap is not lost: a node with a
		// known cost above 0 was linked through Cost in this search, and so was every parent but the start node, whose
		// own children are new when it is expanded.
		if (node->m_iKnownCost > 0 && parent->m_iKnownCost + g.iMinCost >= node->m_iKnownCost)
			return FALSE;
		const int i = Step(parent, node);
		if (i < 0)
		{
			kSelf.m_pJob->bBad = true;
			return FALSE;
		}
		return g.vValid[(size_t)kSelf.Index(parent) * 6 + i];
	}

	int Finder::Cost(const CvAStarNode* parent, const CvAStarNode* node, const SPathFinderUserData&, CvAStar* finder)
	{
		Finder& kSelf = *static_cast<Finder*>(finder);
		const PathGrid& g = *kSelf.m_pGrid;
		const int iFrom = kSelf.Index(parent);
		const int iTo = kSelf.Index(node);
		// stock's callback reads the closest-city map at this step (see ReadRule)
		if (g.vOwned[iTo] || (g.eReadRule == READ_EITHER_SIDE && g.vOwned[iFrom]))
			kSelf.m_pJob->bReadsMap = true;
		const int i = Step(parent, node);
		if (i < 0)
		{
			kSelf.m_pJob->bBad = true;
			return -1;
		}
		return g.vCost[(size_t)iFrom * 6 + i];
	}

	void Finder::Flood(int iXstart, int iYstart)
	{
		NextGeneration();
		m_iXdest = -1;
		m_iYdest = -1;
		m_iXstart = iXstart;
		m_iYstart = iYstart;
		SanitizeFlags();
		Reset();
		if (!isValid(iXstart, iYstart))
			return;
		CvAStar& kBase = *this;
		kBase.NodeAddedToPath(NULL, GetNodeMutable(iXstart, iYstart), 0, ASNC_INITIALADD);
		while (true)
		{
			m_iRounds++;
			m_pBest = GetBest();
			if (m_pBest == NULL)
				break;
			// no destination: IsPathDest is false and m_iDestHitCount stays 0 (kept as stock's loop has them)
			if (IsPathDest(m_pBest->m_iX, m_pBest->m_iY))
				break;
			if (m_iDestHitCount > 2 && !IsApproximateMode())
				break;
			CreateChildren(m_pBest);
		}
	}

	void Finder::Search(const PathGrid& g, PathJob& kJob)
	{
		m_pGrid = &g;
		m_pJob = &kJob;
		m_sData = g.kData;
		SetFunctionPointers(NULL, g.pfHeuristic, Cost, Valid, NULL, NULL, NULL);
		m_iBasicPlotCost = g.iBasicPlotCost;
		Flood(kJob.iX, kJob.iY);
		// GetPlotsInReach's walk over the closed nodes
		const CvAStar& kBase = *this;
		kJob.vRows.reserve(m_closedNodes.size());
		for (std::vector<CvAStarNode*>::const_iterator it = m_closedNodes.begin(); it != m_closedNodes.end(); ++it)
		{
			const CvAStarNode* temp = *it;
			if (temp->m_iTurns > m_sData.iMaxTurns)
				continue;
			if (temp->m_iTurns == m_sData.iMaxTurns && temp->m_iMoves < m_sData.iMinMovesLeft)
				continue;
			if (!kBase.CanEndTurnAtNode(temp))
				continue;
			PathRow kRow;
			kRow.iPlot = Index(temp);
			kRow.iSteps = temp->m_iTurns;
			kRow.iMoves = temp->m_iMoves;
			kRow.iKnownCost = (int)temp->m_iKnownCost;
			kJob.vRows.push_back(kRow);
		}
		m_pGrid = NULL;
		m_pJob = NULL;
	}

	// the lanes' finders, kept between updates (a batch uses lanes 0 .. its width - 1); game thread only
	struct Workspace
	{
		std::unique_ptr<Finder> apFinders[VP64MtAi::MaxLanes];
		bool bBuilding;
		Workspace() : bBuilding(false) {}
		void Discard()
		{
			for (int i = 0; i < VP64MtAi::MaxLanes; i++)
				apFinders[i].reset();
		}
	};

	Workspace& TheWorkspace()
	{
		static Workspace s_kWorkspace;
		return s_kWorkspace;
	}

	struct BuildingScope
	{
		bool& bFlag;
		explicit BuildingScope(bool& b) : bFlag(b) { bFlag = true; }
		~BuildingScope() { bFlag = false; }
	};
}

bool Release()
{
	Workspace& kSpace = TheWorkspace();
	if (kSpace.bBuilding)
		return false;
	kSpace.Discard();
	Flush();
	return true;
}

// one update's batch (game thread)
struct PathWork
{
	PathGrid kGrid;
	std::vector<PathJob> vJobs;
	Finder* apFinders[VP64MtAi::MaxLanes];
	int iWidth;
	volatile LONG iBadLane;
	bool bReady;			// every job's rows are usable
	bool bVerify;
	size_t iNext;			// the next job Take hands out (verify mode: Check compares)
	bool bDirtyBefore;		// verify mode: the closest-city map was dirty before stock's loop
	bool bDirtyKnown;
	PathWork() : iWidth(0), iBadLane(0), bReady(false), bVerify(false), iNext(0), bDirtyBefore(false), bDirtyKnown(false)
	{
		for (int i = 0; i < VP64MtAi::MaxLanes; i++)
			apFinders[i] = NULL;
	}
	// the first job whose search stock's cost callback would make read the closest-city map; npos: none
	size_t FirstRead() const
	{
		for (size_t i = 0; i < vJobs.size(); i++)
			if (vJobs[i].bReadsMap)
				return i;
		return (size_t)-1;
	}
};

namespace
{
	void SearchJob(void* pContext, int iJob, int iLane)
	{
		PathWork& kWork = *static_cast<PathWork*>(pContext);
		if (iLane < 0 || iLane >= kWork.iWidth)
		{
			InterlockedExchange(&kWork.iBadLane, 1);
			return;
		}
		kWork.apFinders[iLane]->Search(kWork.kGrid, kWork.vJobs[iJob]);
	}

	// the update's inputs, read once on the game thread (each read is a plain read of the map, a plot, a player or a
	// city; nothing is filled lazily)
	bool Capture(PathWork& kWork, PathType ePath, int iMaxTurns)
	{
		CvMap& kMap = GC.getMap();
		PathGrid& g = kWork.kGrid;
		g.iWidth = kMap.getGridWidth();
		g.iHeight = kMap.getGridHeight();
		g.bWrapX = kMap.isWrapX();
		g.bWrapY = kMap.isWrapY();
		// stock's search data (CvDistanceMapByPathLength::Update): no player, so unrevealed plots and foreign
		// territory may be crossed
		g.kData = SPathFinderUserData(NO_PLAYER, ePath, NO_PLAYER, iMaxTurns);
		if ((ePath != PT_ARMY_MIXED && ePath != PT_ARMY_LAND && ePath != PT_ARMY_WATER) || !GridFits(g.iWidth, g.iHeight))
			return false;
		const int nPlots = kMap.numPlots();
		if (nPlots != g.iWidth * g.iHeight)
			return false;
		g.vOwned.assign(nPlots, 0);
		for (int i = 0; i < nPlots; i++)
		{
			const CvPlot& kPlot = *kMap.plotByIndexUnchecked(i);
			if (kPlot.GetPlotIndex() != i || kPlot.getX() + kPlot.getY() * g.iWidth != i)
				return false;
			g.vOwned[i] = kPlot.isOwned() ? 1 : 0;
		}
		// the cities in the update's loop order (every player, barbarians included; a city without a plot has no
		// search in stock either)
		for (int iPlayer = 0; iPlayer < MAX_PLAYERS; iPlayer++)
		{
			CvPlayer& kPlayer = GET_PLAYER((PlayerTypes)iPlayer);
			if (!kPlayer.isAlive())
				continue;
			int iCityLoop = 0;
			for (CvCity* pCity = kPlayer.firstCity(&iCityLoop); pCity != NULL; pCity = kPlayer.nextCity(&iCityLoop))
			{
				const CvPlot* pPlot = pCity->plot();
				if (!pPlot)
					continue;
				PathJob kJob;
				kJob.iX = pPlot->getX();
				kJob.iY = pPlot->getY();
				kJob.iPlot = pPlot->GetPlotIndex();
				kJob.iOwner = iPlayer;
				kJob.iCity = pCity->GetID();
				kWork.vJobs.push_back(kJob);
			}
		}
		return true;
	}

	// every job's rows, or false (then nothing is used)
	bool BuildRows(PathWork& kWork, VP64MtAi::Report& kReport)
	{
		kReport = VP64MtAi::Report();
		Workspace& kSpace = TheWorkspace();
		if (kSpace.bBuilding || kWork.vJobs.size() > (size_t)INT_MAX)
			return false;
		const int iJobs = (int)kWork.vJobs.size();
		const BuildingScope kScope(kSpace.bBuilding);
		try
		{
			// lane 0's finder asks the configured callbacks (also with no city: nothing to search, nothing to read)
			if (!kSpace.apFinders[0])
				kSpace.apFinders[0].reset(new Finder());
			if (!kSpace.apFinders[0]->Fit(kWork.kGrid.iWidth, kWork.kGrid.iHeight, kWork.kGrid.bWrapX, kWork.kGrid.bWrapY) ||
				!kSpace.apFinders[0]->Calibrate(kWork.kGrid))
				return false;	// stock's configuration is not one this copy models: nothing ran
			if (iJobs == 0)
				return true;
			const int iWidth = (std::min)(iJobs, VP64MtAi::ForegroundLanes(VP64MtAi::Lanes()));
			if (iWidth <= 0)
				return false;
			kWork.iWidth = iWidth;
			kWork.iBadLane = 0;
			for (int iLane = 0; iLane < iWidth; iLane++)
			{
				if (!kSpace.apFinders[iLane])
					kSpace.apFinders[iLane].reset(new Finder());
				if (!kSpace.apFinders[iLane]->Fit(kWork.kGrid.iWidth, kWork.kGrid.iHeight, kWork.kGrid.bWrapX, kWork.kGrid.bWrapY))
					return false;
				kWork.apFinders[iLane] = kSpace.apFinders[iLane].get();
			}
			if (VP64MtAi::Run("distance-path", GC.getGame().getGameTurn(), (int)NO_PLAYER, iJobs, &kWork, SearchJob, iWidth, kReport) &&
				kReport.ok && kReport.completed == iJobs && kWork.iBadLane == 0)
			{
				for (int i = 0; i < iJobs; i++)
					if (kWork.vJobs[i].bBad)
						return false;
				return true;
			}
		}
		catch (...)
		{
		}
		// a job that threw may have left a node outside its finder's lists: every lane's finder starts again
		kSpace.Discard();
		return false;
	}

	// one step finder search answered by a private finder: the shared step finder's generation id moves as
	// GetPlotsInReach's FindPathWithCurrentConfiguration would move it
	void RetireStepSearch()
	{
		GC.GetStepFinder().VP64MtAiC3RetireSearch();
	}
}

PathBatch::PathBatch() : m_pWork(NULL), m_bLocked(false)
{
}

PathBatch::~PathBatch()
{
	if (m_bLocked)
		gDLL->ReleaseGameCoreLock();
	m_bLocked = false;
	delete m_pWork;
	m_pWork = NULL;
	MaybeFlush();
}

bool PathBatch::Build(PathType ePath, int iMaxTurns)
{
	if (m_pWork || !PathOn())
		return false;
	Count(STAT_PATH_CALLS);
	// stock's GetPlotsInReach takes the game-core lock for each search; here from the snapshot to the update's end
	if (!gDLL->HasGameCoreLock())
	{
		gDLL->GetGameCoreLock();
		m_bLocked = true;
	}
	PathWork* pWork = new PathWork();
	m_pWork = pWork;
	pWork->bVerify = Verify();
	try
	{
		VP64MtAi::Report kReport;
		pWork->bReady = Capture(*pWork, ePath, iMaxTurns) && BuildRows(*pWork, kReport);
		if (pWork->bReady)
		{
			size_t nRows = 0;
			for (size_t i = 0; i < pWork->vJobs.size(); i++)
				nRows += pWork->vJobs[i].vRows.size();
			Count(STAT_PATH_BUILT);
			Count(STAT_PATH_JOBS, (long long)pWork->vJobs.size());
			Count(STAT_PATH_ROWS, (long long)nRows);
			Count(STAT_PATH_MICROSECONDS, kReport.microseconds);
			Count(STAT_LANES, kReport.lanes);
		}
	}
	catch (...)
	{
		pWork->bReady = false;
	}
	if (!pWork->bReady)
	{
		Count(STAT_PATH_REFUSED);
		pWork->vJobs.clear();
		return false;
	}
#if defined(VP64_SPEED_P3)
	if (pWork->bVerify)
	{
		pWork->bDirtyBefore = GC.getGame().VP64IsClosestCityPlotsMapDirty();
		pWork->bDirtyKnown = true;
	}
#endif
	return true;
}

bool PathBatch::Verifying() const
{
	return m_pWork && m_pWork->bVerify;
}

const std::vector<PathRow>* PathBatch::Take(int iPlayer, const CvCity* pCity)
{
	static const std::vector<PathRow> s_vNone;
	if (!m_pWork || !m_pWork->bReady || m_pWork->bVerify || !pCity)
		return NULL;
	PathWork& w = *m_pWork;
	const CvPlot* pPlot = pCity->plot();
	// stock's GetPlotsInReach(NULL, ...) returns no rows and runs no search
	if (!pPlot)
		return &s_vNone;
	if (w.iNext >= w.vJobs.size())
		return NULL;
	const PathJob& kJob = w.vJobs[w.iNext];
	if (kJob.iOwner != iPlayer || kJob.iCity != pCity->GetID() || kJob.iPlot != pPlot->GetPlotIndex())
	{
		w.bReady = false;
		Count(STAT_PATH_DROPPED);
		return NULL;
	}
	w.iNext++;
	return &kJob.vRows;
}

bool PathBatch::Finish()
{
	if (!m_pWork || !m_pWork->bReady || m_pWork->bVerify)
		return false;
	PathWork& w = *m_pWork;
	if (w.iNext != w.vJobs.size())
	{
		w.bReady = false;
		Count(STAT_PATH_DROPPED);
		return false;
	}
	// the read stock's cost callback makes in the first search that reaches it: it rebuilds the closest-city map if
	// it is dirty (nothing between that search and now changes what the rebuild reads), else it only reads
	const size_t iRead = w.FirstRead();
	if (iRead != (size_t)-1)
	{
		GC.getGame().GetClosestCityDistanceInPlots(GC.getMap().plotByIndexUnchecked(w.vJobs[iRead].iPlot));
		Count(STAT_PATH_MAP_READS);
	}
	for (size_t i = 0; i < w.vJobs.size(); i++)
		RetireStepSearch();
	Count(STAT_PATH_TAKEN);
	return true;
}

void PathBatch::Check(int iPlayer, const CvCity* pCity, const ReachablePlots& kStock)
{
	if (!m_pWork || !m_pWork->bReady || !m_pWork->bVerify || !pCity || !pCity->plot())
		return;
	PathWork& w = *m_pWork;
	Count(STAT_PATH_COMPARED);
	if (w.iNext >= w.vJobs.size())
	{
		Count(STAT_PATH_MISMATCHES);
		return;
	}
	const PathJob& kJob = w.vJobs[w.iNext++];
	bool bSame = kJob.iOwner == iPlayer && kJob.iCity == pCity->GetID() && kJob.iPlot == pCity->plot()->GetPlotIndex() &&
		kJob.vRows.size() == kStock.size();
	if (bSame)
	{
		const int iBase = SPath::getNormalizedDistanceBase();
		size_t i = 0;
		for (ReachablePlots::const_iterator it = kStock.begin(); it != kStock.end(); ++it, ++i)
		{
			const PathRow& r = kJob.vRows[i];
			const int iNormalized = (r.iKnownCost * iBase) / w.kGrid.iBasicPlotCost + 1;
			if (it->iPlotIndex != r.iPlot || it->iPathLength != r.iSteps || it->iMovesLeft != r.iMoves ||
				it->iNormalizedDistanceRaw != iNormalized)
			{
				bSame = false;
				break;
			}
		}
	}
	if (!bSame)
		Count(STAT_PATH_MISMATCHES);
}

void PathBatch::CheckEnd()
{
	if (!m_pWork || !m_pWork->bReady || !m_pWork->bVerify)
		return;
	PathWork& w = *m_pWork;
	if (w.iNext != w.vJobs.size())
		Count(STAT_PATH_MISMATCHES);
#if defined(VP64_SPEED_P3)
	// stock's loop rebuilt the closest-city map exactly when it was dirty before and one of its searches read it
	if (w.bDirtyKnown)
	{
		const bool bStockRebuilt = w.bDirtyBefore && !GC.getGame().VP64IsClosestCityPlotsMapDirty();
		const bool bPredicted = w.bDirtyBefore && w.FirstRead() != (size_t)-1;
		if (bStockRebuilt != bPredicted)
			Count(STAT_PATH_READ_MISMATCHES);
	}
#endif
}

// ---------------------------------------------------------------------------------------------------------------------
// G5: the closest city by plot distance (the build's kernel: hex coordinates captured once, stock's tie rule)
namespace
{
	struct Grid
	{
		int iWidth, iHeight;
		bool bWrapX, bWrapY;
	};

	struct Hex
	{
		int x, y, z;
	};

	// xToHexspaceX: odd-r offset coordinates to cube coordinates
	Hex Coordinates(int iX, int iY)
	{
		const int iHexX = iX - (iY >= 0 ? (iY >> 1) : ((iY - 1) / 2));
		Hex h;
		h.x = iHexX;
		h.y = iY;
		h.z = -iHexX - iY;
		return h;
	}

	// every distance stays below SHRT_MAX (stock's default, which its tie rule must never meet: it would pass the default
	// owner to GET_PLAYER). Wrapping y only shortens |dy|, wrapping x only shortens |dx - dz| and keeps dx + dz.
	bool FitsSentinel(const Grid& g)
	{
		return g.iWidth > 0 && g.iHeight > 0 && g.iWidth + 2LL * g.iHeight < SHRT_MAX;
	}

	// plotDistance(city, plot): dy through dyWrap, then x and z wrapped together by the east-west offset
	int Distance(const Grid& g, const Hex& city, const Hex& plot)
	{
		int dx = plot.x - city.x;
		int dy = plot.y - city.y;
		int dz = plot.z - city.z;
		if (g.bWrapY)
		{
			const int iHalf = (int)((unsigned int)g.iHeight >> 1);
			if (dy > iHalf)
				dy -= g.iHeight;
			else if (dy < -iHalf)
				dy += g.iHeight;
		}
		if (g.bWrapX)
		{
			if (dx - dz > g.iWidth)
			{
				dx -= g.iWidth;
				dz += g.iWidth;
			}
			else if (dx - dz < -g.iWidth)
			{
				dx += g.iWidth;
				dz -= g.iWidth;
			}
		}
		return (abs(dx) + abs(dy) + abs(dz)) / 2;
	}

	struct City
	{
		Hex hex;
		int iOwner, iId, iFounded, iMajorSlot;
		bool bFoundById;	// CvPlayer::getCity(id) finds it (SCityTiebreak's test)
	};

	struct Plot
	{
		Hex hex;
		int iOwner;
	};

	struct Closest
	{
		const City* pCity;
		int iDistance;
		Closest() : pCity(NULL), iDistance(SHRT_MAX) {}

		// CvDistanceMap::UpdateDistanceIfLower with SCityTiebreak: lower wins; on a tie the newcomer wins when the
		// tie rule returns 1
		void Consider(const City& kNext, int iNextDistance, int iPlotOwner)
		{
			if (iNextDistance < iDistance || (iNextDistance == iDistance && pCity && NewcomerWins(*pCity, kNext, iPlotOwner)))
			{
				pCity = &kNext;
				iDistance = iNextDistance;
			}
		}

		GeometryValue Result() const
		{
			GeometryValue v;
			if (pCity)
			{
				v.distance = (unsigned short)iDistance;
				v.owner = (unsigned short)pCity->iOwner;
				v.feature = pCity->iId;
			}
			return v;
		}

	private:
		// SCityTiebreak (A = the incumbent, B = the newcomer; 1: B wins): the plot's owner is A's owner: 1; is B's: -1;
		// A's city not found: 1; B's not found: -1; then the earlier founding turn wins; still tied: 0 (A stays)
		static bool NewcomerWins(const City& kIncumbent, const City& kNext, int iPlotOwner)
		{
			if (iPlotOwner == kIncumbent.iOwner)
				return true;
			if (iPlotOwner == kNext.iOwner)
				return false;
			if (!kIncumbent.bFoundById)
				return true;
			if (!kNext.bFoundById)
				return false;
			return kNext.iFounded < kIncumbent.iFounded;
		}
	};

	struct GeometryWork
	{
		Grid kGrid;
		std::vector<Plot> vPlots;
		std::vector<City> vCities;		// in stock's player and city order
		std::vector<GeometryValue> vAll, vMajors;
		std::vector<GeometryValue> avPlayers[MAX_MAJOR_CIVS];
		GeometryValue* apPlayerRows[MAX_MAJOR_CIVS];
		int nJobs, iPlotsPerJob;
		GeometryWork() : nJobs(0), iPlotsPerJob(256)
		{
			for (int i = 0; i < MAX_MAJOR_CIVS; i++)
				apPlayerRows[i] = NULL;
		}
	};

	// game thread: the plots and the cities (each read is a plain read; nothing is filled lazily)
	bool CaptureGeometry(GeometryWork& w)
	{
		const CvMap& kMap = GC.getMap();
		w.kGrid.iWidth = kMap.getGridWidth();
		w.kGrid.iHeight = kMap.getGridHeight();
		w.kGrid.bWrapX = kMap.isWrapX();
		w.kGrid.bWrapY = kMap.isWrapY();
		const int nPlots = kMap.numPlots();
		if (!FitsSentinel(w.kGrid) || (long long)w.kGrid.iWidth * w.kGrid.iHeight != nPlots)
			return false;
		w.vPlots.resize(nPlots);
		for (int i = 0; i < nPlots; i++)
		{
			const CvPlot& kPlot = *kMap.plotByIndexUnchecked(i);
			if (kPlot.getX() < 0 || kPlot.getX() >= w.kGrid.iWidth || kPlot.getY() < 0 || kPlot.getY() >= w.kGrid.iHeight)
				return false;
			w.vPlots[i].hex = Coordinates(kPlot.getX(), kPlot.getY());
			w.vPlots[i].iOwner = kPlot.getOwner();
		}
		for (int iPlayer = 0; iPlayer < MAX_PLAYERS; iPlayer++)
		{
			CvPlayer& kPlayer = GET_PLAYER((PlayerTypes)iPlayer);
			if (!kPlayer.isAlive())
				continue;
			// stock resets an alive slot below MAX_MAJOR_CIVS and fills it only for a major civ
			if (iPlayer < MAX_MAJOR_CIVS)
			{
				w.avPlayers[iPlayer].assign(nPlots, GeometryValue());
				w.apPlayerRows[iPlayer] = &w.avPlayers[iPlayer][0];
			}
			const bool bMajor = kPlayer.isMajorCiv();
			int iCityLoop = 0;
			for (CvCity* pCity = kPlayer.firstCity(&iCityLoop); pCity != NULL; pCity = kPlayer.nextCity(&iCityLoop))
			{
				const CvPlot* pPlot = pCity->plot();
				if (!pPlot || pPlot->getX() < 0 || pPlot->getX() >= w.kGrid.iWidth || pPlot->getY() < 0 ||
					pPlot->getY() >= w.kGrid.iHeight || (bMajor && iPlayer >= MAX_MAJOR_CIVS))
					return false;
				const int iId = pCity->GetID();
				const CvCity* pResolved = kPlayer.getCity(iId);
				City c;
				c.hex = Coordinates(pPlot->getX(), pPlot->getY());
				c.iOwner = iPlayer;
				c.iId = iId;
				c.iFounded = pResolved ? pResolved->getGameTurnFounded() : 0;
				c.iMajorSlot = bMajor ? iPlayer : -1;
				c.bFoundById = pResolved != NULL;
				w.vCities.push_back(c);
			}
		}
		w.vAll.assign(nPlots, GeometryValue());
		w.vMajors.assign(nPlots, GeometryValue());
		w.nJobs = (nPlots + w.iPlotsPerJob - 1) / w.iPlotsPerJob;
		return true;
	}

	// any lane: one range of plots, every city in stock's order; each job writes only its own plots of every map
	void GeometryJob(void* pContext, int iJob, int)
	{
		GeometryWork& w = *static_cast<GeometryWork*>(pContext);
		const int iFirst = iJob * w.iPlotsPerJob;
		const int iLast = (std::min)(iFirst + w.iPlotsPerJob, (int)w.vPlots.size());
		const size_t nCities = w.vCities.size();
		for (int iPlot = iFirst; iPlot < iLast; iPlot++)
		{
			const Plot& kPlot = w.vPlots[iPlot];
			Closest kAll, kMajors, kPlayer;
			int iSlot = -1;
			for (size_t i = 0; i < nCities; i++)
			{
				const City& c = w.vCities[i];
				const int iDistance = Distance(w.kGrid, c.hex, kPlot.hex);
				kAll.Consider(c, iDistance, kPlot.iOwner);
				if (c.iMajorSlot >= 0)
				{
					// a player's cities are consecutive in the list
					if (c.iMajorSlot != iSlot)
					{
						if (iSlot >= 0)
							w.apPlayerRows[iSlot][iPlot] = kPlayer.Result();
						iSlot = c.iMajorSlot;
						kPlayer = Closest();
					}
					kPlayer.Consider(c, iDistance, kPlot.iOwner);
					kMajors.Consider(c, iDistance, kPlot.iOwner);
				}
			}
			if (iSlot >= 0)
				w.apPlayerRows[iSlot][iPlot] = kPlayer.Result();
			w.vAll[iPlot] = kAll.Result();
			w.vMajors[iPlot] = kMajors.Result();
		}
	}
}

bool GeometryOn()
{
	return VP64MtAi::ItemOn(VP64MtAi::ITEM_PARALLEL_GEOMETRY);
}

bool BuildGeometry(CvDistanceMap& kAll, CvDistanceMap& kMajors, std::vector<CvDistanceMap>& vPlayers)
{
	Count(STAT_GEO_CALLS);
	bool bOk = false;
	try
	{
		GeometryWork w;
		VP64MtAi::Report kReport;
		if (CaptureGeometry(w) && w.nJobs > 0)
		{
			const int iWidth = (std::min)(w.nJobs, VP64MtAi::ForegroundLanes(VP64MtAi::Lanes()));
			if (iWidth > 0 && VP64MtAi::Run("distance-geometry", GC.getGame().getGameTurn(), (int)NO_PLAYER, w.nJobs, &w,
				GeometryJob, iWidth, kReport) && kReport.ok && kReport.completed == w.nJobs)
			{
				kAll.VP64MtAiC3Assign(w.vAll);
				kMajors.VP64MtAiC3Assign(w.vMajors);
				vPlayers = std::vector<CvDistanceMap>(MAX_MAJOR_CIVS);
				for (int i = 0; i < MAX_MAJOR_CIVS; i++)
					if (!w.avPlayers[i].empty())
						vPlayers[i].VP64MtAiC3Assign(w.avPlayers[i]);
				Count(STAT_GEO_MICROSECONDS, kReport.microseconds);
				Count(STAT_LANES, kReport.lanes);
				bOk = true;
			}
		}
	}
	catch (...)
	{
		bOk = false;
	}
	Count(bOk ? STAT_GEO_BUILT : STAT_GEO_REFUSED);
	MaybeFlush();
	return bOk;
}
}
