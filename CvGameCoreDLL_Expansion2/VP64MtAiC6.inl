// VP64MtAiC6.inl: child C6 of the "VP64 Multithreaded AI" port (c5-64bit-patch ticket 5637), included at the end of
// CvAStar.cpp inside `#if defined(VP64_MT_AI_C6)` (it uses that file's PATH_BASE_COST and its army step callbacks to
// check the configuration it models). What it does, where it came from and why it cannot change a game: VP64MtAiC6.h.
#include "VP64MtAiC6.h"
#include <memory>

// the path finder's test builds count from every search in globals: the threaded path stays off in them
#if defined(VP64_SPEED_OPENLIST_VERIFY) || defined(VP64_SPEED_OPENLIST_SPOIL_EVERY) || \
	defined(VP64_SPEED_P5_VERIFY) || defined(VP64_SPEED_P5_SPOIL) || defined(VP64_SPEED_P5_SPOIL_EVERY) || \
	defined(VP64_SPEED_OPENLIST_SPOIL) || defined(VP64_SPEED_P6_VERIFY) || defined(VP64_SPEED_P6_SPOIL) || \
	defined(VP64_SPEED_P6_SPOIL_EVERY) || defined(VP64_SPEED_P14_VERIFY) || defined(VP64_SPEED_P14_SPOIL) || \
	defined(VP64_SPEED_P14_SPOIL_EVERY)
#define VP64_MT_AI_C6_TEST_BUILD 1
#else
#define VP64_MT_AI_C6_TEST_BUILD 0
#endif

namespace VP64MtAiC6
{
// ---------------------------------------------------------------------------------------------------------------------
// switches and counters
namespace
{
	long long s_aiStats[NUM_STATS] = {};

	const char* const s_aszStats[NUM_STATS] =
	{
		"calls", "built", "refused", "jobs", "rows_taken", "rows_stock", "dropped", "compared", "mismatches", "paths",
		"microseconds", "lanes"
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
			const DWORD n = GetEnvironmentVariableA("VP64_MT_AI_C6_DIR", szDir, sizeof(szDir));
			if (n == 0 || n >= sizeof(szDir))
				return;
			_snprintf_s(szPath, sizeof(szPath), _TRUNCATE, "%s\\VP64MtAiC6-%lu.txt", szDir, (unsigned long)GetCurrentProcessId());
		}
	};

	const char* ReportPath()
	{
		static const ReportDir s_kDir;
		return s_kDir.szPath[0] ? s_kDir.szPath : NULL;
	}

	// the item is on for this call: C1's key, lanes and guard, the liberation event off, not a path finder test build
	bool On()
	{
		if (VP64_MT_AI_C6_TEST_BUILD)
			return false;
		return VP64MtAi::ItemOn(VP64MtAi::ITEM_PARALLEL_ARMY_PATHS) && !MOD_EVENTS_LIBERATION;
	}
}

bool Verify()
{
	static const bool s_bVerify = ReadSwitch("VP64_MT_AI_C6_VERIFY");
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
	fprintf(pFile, "keys %s %d lanes %d test_build %d\nverify %d\n", VP64MtAi::Info(VP64MtAi::ITEM_PARALLEL_ARMY_PATHS).szKey,
		VP64MtAi::KeyOn(VP64MtAi::ITEM_PARALLEL_ARMY_PATHS) ? 1 : 0, VP64MtAi::Lanes(), VP64_MT_AI_C6_TEST_BUILD, Verify() ? 1 : 0);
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
// the snapshot and the private finder (workers read only the snapshot; nothing here calls the live map)
namespace
{
	enum TileBit
	{
		TILE_WATER = 1,			// CvPlot::isWater
		TILE_ROUTE = 2,			// CvPlot::isRoute
		TILE_ROUGH = 4,			// CvPlot::isRoughGround
		TILE_CITY = 8,			// CvPlot::isCity
		TILE_LAND_OK = 16,		// ArmyStepValidLand's answer for this player (any parent)
		TILE_WATER_OK = 32		// ArmyStepValidWater's answer for this player (any parent)
	};

	// the flags every job has (GetArmyPathsFromCity's); with them ArmyCheckTerritory answers TRUE and ArmyStepCost never
	// doubles a step near an enemy city
	const int kJobFlags = CvUnit::MOVEFLAG_IGNORE_RIGHT_OF_PASSAGE | CvUnit::MOVEFLAG_IGNORE_ENEMIES;
	// the largest army step under kJobFlags (embarkation, 213 %)
	const int kMaxStep = (PATH_BASE_COST * 213) / 100;
	// GetMultiplePaths' failsafe on a path's length
	const size_t kPathNodeLimit = 10000;

	struct Grid
	{
		int iWidth, iHeight;
		bool bWrapX, bWrapY;
		int iTurn, iSlice;
		PlayerTypes ePlayer;
		std::vector<unsigned char> vTiles;	// per plot index (y * width + x)
		std::vector<unsigned char> vDest;	// per plot index: a target plot (GetArmyPathsFromCity's list)
		Grid() : iWidth(0), iHeight(0), bWrapX(false), bWrapY(false), iTurn(0), iSlice(0), ePlayer(NO_PLAYER) {}
	};

	struct Job
	{
		int iX, iY;
		SPathFinderUserData kData;
	};

	typedef std::map<int, SPath> Row;

	bool GridFits(const Grid& kGrid)
	{
		if (kGrid.iWidth <= 0 || kGrid.iHeight <= 0 || kGrid.ePlayer < 0 || kGrid.ePlayer >= MAX_PLAYERS)
			return false;
		// a node's coordinates and its turn count (one per step here) are 16-bit
		const long long iPlots = (long long)kGrid.iWidth * kGrid.iHeight;
		return iPlots <= SHRT_MAX && kGrid.vTiles.size() == (size_t)iPlots && kGrid.vDest.size() == (size_t)iPlots;
	}

	// a job the copy models: GetArmyPathsFromCity's search data, and costs that cannot overflow LinkChild's sum, its
	// range product or GetMultiplePaths' normalization (stock would compute the same values; refusing keeps doubt out)
	bool JobFits(const Grid& kGrid, const Job& kJob)
	{
		const SPathFinderUserData& d = kJob.kData;
		if (kJob.iX < 0 || kJob.iX >= kGrid.iWidth || kJob.iY < 0 || kJob.iY >= kGrid.iHeight)
			return false;
		if ((d.ePath != PT_ARMY_LAND && d.ePath != PT_ARMY_WATER) || d.ePlayer != kGrid.ePlayer || d.eEnemy != NO_PLAYER ||
			d.iUnitID != 0 || d.iFlags != kJobFlags || d.iMaxTurns != INT_MAX || d.iMinMovesLeft != 0 || d.iStartMoves != 0 ||
			d.eBuild != NO_BUILD || d.eRoute != NO_ROUTE || d.eRoutePurpose != NO_ROUTE_PURPOSE || d.bUseRivers ||
			!d.plotsToIgnoreForZOC.empty() || d.iMaxNormalizedDistance < 0)
			return false;
		const long long iUnbounded = (long long)(kGrid.vTiles.size() - 1) * kMaxStep;
		const long long iRange = d.iMaxNormalizedDistance == INT_MAX ? iUnbounded : (long long)d.iMaxNormalizedDistance * PATH_BASE_COST;
		const long long iHighest = (std::min)(iUnbounded, iRange);
		return iRange <= INT_MAX && iHighest <= INT_MAX - kMaxStep && iHighest <= (INT_MAX - 1) / SPath::getNormalizedDistanceBase();
	}

	// a CvStepFinder whose army callbacks read the snapshot; one per lane, used by one thread at a time
	class Finder : public CvStepFinder
	{
	public:
		Finder() : m_pGrid(NULL)
		{
			m_bVP64MtAiC6Private = true;
		}

		// game thread, before a batch: the nodes for this map, and the check that stock's army configuration is the one
		// the copy below models (the callbacks, no extra children, no begin or end hook, the base cost)
		bool Prepare(const Grid& kGrid, const SPathFinderUserData& kLand, const SPathFinderUserData& kWater)
		{
			if (m_ppaaNodes == NULL || m_iColumns != kGrid.iWidth || m_iRows != kGrid.iHeight || m_bWrapX != kGrid.bWrapX || m_bWrapY != kGrid.bWrapY)
				Initialize(kGrid.iWidth, kGrid.iHeight, kGrid.bWrapX, kGrid.bWrapY);
			return StockConfigured(kLand) && StockConfigured(kWater);
		}

		// any lane: stock's GetMultiplePaths for this job, on the snapshot
		void Search(const Grid& kGrid, const Job& kJob, Row& kRow)
		{
			m_pGrid = &kGrid;
			m_sData = kJob.kData;
			SetFunctionPointers(NULL, NULL, Cost, Valid, NULL, NULL, NULL);
			m_iBasicPlotCost = PATH_BASE_COST;
			Flood(kJob.iX, kJob.iY);
			Collect(kGrid, kRow);
			m_pGrid = NULL;
		}

	private:
		bool StockConfigured(const SPathFinderUserData& kData)
		{
			if (!Configure(kData))
				return false;
#if defined(VP64_SPEED_P5)
			CvAStarConst1Func pfCost = VP64P5ArmyStepCost;
			CvAStarConst2Func pfValid = kData.ePath == PT_ARMY_LAND ? VP64P5ArmyStepValidLand : VP64P5ArmyStepValidWater;
#else
			CvAStarConst1Func pfCost = ArmyStepCost;
			CvAStarConst2Func pfValid = kData.ePath == PT_ARMY_LAND ? ArmyStepValidLand : ArmyStepValidWater;
#endif
			return udCost == pfCost && udValid == pfValid && udDestValid == NULL && udGetExtraChildrenFunc == NULL &&
				udInitializeFunc == NULL && udUninitializeFunc == NULL && m_iBasicPlotCost == PATH_BASE_COST;
		}

		int Index(const CvAStarNode* pNode) const
		{
			return pNode->m_iY * m_pGrid->iWidth + pNode->m_iX;
		}

		// ArmyStepValidLand / ArmyStepValidWater for a player under kJobFlags: the start node is valid, every other
		// node by its plot alone
		static int Valid(const CvAStarNode* parent, const CvAStarNode* node, const SPathFinderUserData& data, const CvAStar* finder)
		{
			if (parent == NULL)
				return TRUE;
			const Finder& kSelf = *static_cast<const Finder*>(finder);
			const unsigned char uTile = kSelf.m_pGrid->vTiles[kSelf.Index(node)];
			return (uTile & (data.ePath == PT_ARMY_LAND ? TILE_LAND_OK : TILE_WATER_OK)) != 0 ? TRUE : FALSE;
		}

		// ArmyStepCost under kJobFlags (the same scales in the same order; no enemy-city doubling with
		// MOVEFLAG_IGNORE_ENEMIES)
		static int Cost(const CvAStarNode* parent, const CvAStarNode* node, const SPathFinderUserData&, CvAStar* finder)
		{
			const Finder& kSelf = *static_cast<const Finder*>(finder);
			const unsigned char uFrom = kSelf.m_pGrid->vTiles[kSelf.Index(parent)];
			const unsigned char uTo = kSelf.m_pGrid->vTiles[kSelf.Index(node)];
			int iScale = 100;
			if (uTo & TILE_ROUTE)
				iScale = 54;
			else if (uTo & TILE_ROUGH)
				iScale = 157;
			else if (((uFrom ^ uTo) & TILE_WATER) != 0 && ((uFrom | uTo) & TILE_CITY) == 0)
				iScale = 213;
			else if ((uFrom & uTo & TILE_WATER) != 0)
				iScale = 67;
			return (PATH_BASE_COST * iScale) / 100;
		}

		// FindPathWithCurrentConfiguration for a search without a destination and without the begin, end and
		// destination hooks (Prepare checked them), less its debug block (path log, run-time histogram: globals)
		void Flood(int iXstart, int iYstart)
		{
			m_iCurrentGenerationID++;
			if (m_iCurrentGenerationID == 0)
				m_iCurrentGenerationID = 1;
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

		// GetMultiplePaths' walk over the closed nodes (P5's PF15 form: a target plot takes one closed node)
		void Collect(const Grid& kGrid, Row& kRow)
		{
			const CvAStar& kBase = *this;
			for (std::vector<CvAStarNode*>::const_iterator it = m_closedNodes.begin(); it != m_closedNodes.end(); ++it)
			{
				CvAStarNode* temp = *it;
				if (temp->m_iTurns > m_sData.iMaxTurns)
					continue;
				if (temp->m_iTurns == m_sData.iMaxTurns && temp->m_iMoves < m_sData.iMinMovesLeft)
					continue;
				const int iIndex = Index(temp);
				if (!kGrid.vDest[iIndex] || !kBase.CanEndTurnAtNode(temp))
					continue;

				SPath path;
				path.iTurnSliceGenerated = kGrid.iSlice;
				path.sConfig = m_sData;
				path.iTotalCost = temp->m_iKnownCost;
				path.iNormalizedDistanceRaw = (temp->m_iKnownCost * SPath::getNormalizedDistanceBase()) / m_iBasicPlotCost + 1;
				path.iTotalTurns = temp->m_iTurns;
				size_t nNodes = 0;
				for (const CvAStarNode* pCount = temp; pCount; pCount = pCount->m_pParent)
				{
					nNodes++;
					if (pCount == pCount->m_pParent || nNodes > kPathNodeLimit)
						break;
				}
				path.vPlots.reserve(nNodes);
				for (CvAStarNode* node = temp; node; node = node->m_pParent)
				{
					path.vPlots.push_back(SPathNode(node));
					if (node == node->m_pParent || path.vPlots.size() > kPathNodeLimit)
						break;
				}
				std::reverse(path.vPlots.begin(), path.vPlots.end());
				kRow[iIndex] = std::move(path);
			}
		}

		const Grid* m_pGrid;
	};

	// the lanes' finders, kept between batches (a batch uses lanes 0 .. its width - 1); game thread only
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

	struct Work
	{
		const Grid* pGrid;
		const std::vector<Job>* pJobs;
		std::vector<Row>* pRows;
		Finder* apFinders[VP64MtAi::MaxLanes];
		int iWidth;
		volatile LONG iBadLane;
	};

	void SearchJob(void* pContext, int iJob, int iLane)
	{
		Work& kWork = *static_cast<Work*>(pContext);
		if (iLane < 0 || iLane >= kWork.iWidth)
		{
			InterlockedExchange(&kWork.iBadLane, 1);
			return;
		}
		kWork.apFinders[iLane]->Search(*kWork.pGrid, (*kWork.pJobs)[iJob], (*kWork.pRows)[iJob]);
	}

	struct BuildingScope
	{
		bool& bFlag;
		explicit BuildingScope(bool& b) : bFlag(b) { bFlag = true; }
		~BuildingScope() { bFlag = false; }
	};

	// game thread: every job's row, or false (then nothing is used)
	bool BuildRows(const Grid& kGrid, const std::vector<Job>& vJobs, std::vector<Row>& vRows, VP64MtAi::Report& kReport)
	{
		kReport = VP64MtAi::Report();
		Workspace& kSpace = TheWorkspace();
		// Capture lists each city's land job, then its water job
		if (kSpace.bBuilding || vJobs.size() < 2 || vJobs.size() > (size_t)INT_MAX || !GridFits(kGrid) ||
			vJobs[0].kData.ePath != PT_ARMY_LAND || vJobs[1].kData.ePath != PT_ARMY_WATER)
			return false;
		for (size_t i = 0; i < vJobs.size(); i++)
			if (!JobFits(kGrid, vJobs[i]))
				return false;
		const int iJobs = (int)vJobs.size();
		const int iWidth = (std::min)(iJobs, VP64MtAi::ForegroundLanes(VP64MtAi::Lanes()));
		if (iWidth <= 0)
			return false;
		const BuildingScope kScope(kSpace.bBuilding);
		try
		{
			Work kWork;
			kWork.pGrid = &kGrid;
			kWork.pJobs = &vJobs;
			kWork.iWidth = iWidth;
			kWork.iBadLane = 0;
			for (int i = 0; i < VP64MtAi::MaxLanes; i++)
				kWork.apFinders[i] = NULL;
			for (int iLane = 0; iLane < iWidth; iLane++)
			{
				if (!kSpace.apFinders[iLane])
					kSpace.apFinders[iLane].reset(new Finder());
				if (!kSpace.apFinders[iLane]->Prepare(kGrid, vJobs[0].kData, vJobs[1].kData))
					return false;	// stock's configuration is not the copy's: nothing ran, the finders stay
				kWork.apFinders[iLane] = kSpace.apFinders[iLane].get();
			}
			std::vector<Row> vStaged(vJobs.size());
			kWork.pRows = &vStaged;
			if (VP64MtAi::Run("army-paths", kGrid.iTurn, (int)kGrid.ePlayer, iJobs, &kWork, SearchJob, iWidth, kReport) &&
				kReport.ok && kReport.completed == iJobs && kWork.iBadLane == 0)
			{
				vRows.swap(vStaged);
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

	// GetMultiplePaths' rows compared field by field (SPath::operator== and SPathFinderUserData::operator== leave
	// fields out)
	bool SameData(const SPathFinderUserData& a, const SPathFinderUserData& b)
	{
		return a.ePath == b.ePath && a.eRoute == b.eRoute && a.eBuild == b.eBuild && a.eRoutePurpose == b.eRoutePurpose &&
			a.bUseRivers == b.bUseRivers && a.iFlags == b.iFlags && a.ePlayer == b.ePlayer && a.eEnemy == b.eEnemy &&
			a.iUnitID == b.iUnitID && a.iMaxTurns == b.iMaxTurns && a.iMaxNormalizedDistance == b.iMaxNormalizedDistance &&
			a.iMinMovesLeft == b.iMinMovesLeft && a.iStartMoves == b.iStartMoves && a.plotsToIgnoreForZOC == b.plotsToIgnoreForZOC;
	}

	bool SameRow(const Row& a, const Row& b)
	{
		if (a.size() != b.size())
			return false;
		for (Row::const_iterator ia = a.begin(), ib = b.begin(); ia != a.end(); ++ia, ++ib)
		{
			const SPath& pa = ia->second;
			const SPath& pb = ib->second;
			if (ia->first != ib->first || pa.iTotalCost != pb.iTotalCost || pa.iNormalizedDistanceRaw != pb.iNormalizedDistanceRaw ||
				pa.iTotalTurns != pb.iTotalTurns || pa.iTurnSliceGenerated != pb.iTurnSliceGenerated ||
				!SameData(pa.sConfig, pb.sConfig) || !(pa.vPlots == pb.vPlots))
				return false;
		}
		return true;
	}

	size_t PathCount(const std::vector<Row>& vRows)
	{
		size_t n = 0;
		for (size_t i = 0; i < vRows.size(); i++)
			n += vRows[i].size();
		return n;
	}

	// one step finder search answered by a private finder: the shared step finder's search counters move as
	// GetMultiplePaths' FindPathWithCurrentConfiguration would move them (the generation id; P5's destination stamp)
	void RetireStepSearch()
	{
		CvStepFinder& kStep = GC.GetStepFinder();
		kStep.VP64MtAiC6RetireSearch();
#if defined(VP64_SPEED_P5)
		VP64P5::FinderData& kDest = kStep.VP64P5Data();
		if (++kDest.uDestStamp == 0)
		{
			kDest.vDest.assign(kDest.vDest.size(), VP64P5::DestSlot());
			kDest.uDestStamp = 1;
		}
#endif
	}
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

// ---------------------------------------------------------------------------------------------------------------------
// one UpdateAttackTargets call (game thread)
struct Batch
{
	bool bLocked;				// this object took the game-core lock (stock's GetMultiplePaths takes it per search)
	bool bReady;				// the rows are usable for the next city
	bool bVerify;
	int iSlice;
	size_t iNext;				// the next city's first row
	size_t iCompare;			// verify mode: the rows of the city Take refused last (npos: none)
	std::vector<Job> vJobs;
	std::vector<Row> vRows;
	Batch() : bLocked(false), bReady(false), bVerify(false), iSlice(0), iNext(0), iCompare((size_t)-1) {}
	// the snapshot's rows are no longer read (refused, dropped, or the last city reached): stock's searches from here
	// take the lock themselves, as without the batch
	void Unlock()
	{
		if (bLocked)
			gDLL->ReleaseGameCoreLock();
		bLocked = false;
	}
};

namespace
{
	// GetArmyPathsFromCity's inputs for every city of the player, read once (each read here is a plain read of the
	// plot, the player or the city; nothing is filled lazily)
	void Capture(CvPlayer& kPlayer, Grid& kGrid, std::vector<Job>& vJobs)
	{
		CvMap& kMap = GC.getMap();
		kGrid.iWidth = kMap.getGridWidth();
		kGrid.iHeight = kMap.getGridHeight();
		kGrid.bWrapX = kMap.isWrapX();
		kGrid.bWrapY = kMap.isWrapY();
		kGrid.ePlayer = kPlayer.GetID();
		kGrid.iTurn = GC.getGame().getGameTurn();
		kGrid.iSlice = GC.getGame().getTurnSlice();
		const TeamTypes eTeam = kPlayer.getTeam();
		const bool bMountain = kPlayer.CanCrossMountain();
		const bool bIce = kPlayer.CanCrossIce();
		const int iPlots = kMap.numPlots();
		if (iPlots != kGrid.iWidth * kGrid.iHeight)
			return;	// GridFits refuses
		kGrid.vTiles.assign(iPlots, 0);
		kGrid.vDest.assign(iPlots, 0);
		for (int i = 0; i < iPlots; i++)
		{
			const CvPlot& kPlot = *kMap.plotByIndexUnchecked(i);
			if (kPlot.GetPlotIndex() != i || kPlot.getX() + kPlot.getY() * kGrid.iWidth != i)
			{
				kGrid.vTiles.clear();	// GridFits refuses
				return;
			}
			const bool bWater = kPlot.isWater();
			unsigned char uTile = (bWater ? TILE_WATER : 0) | (kPlot.isRoute() ? TILE_ROUTE : 0) |
				(kPlot.isRoughGround() ? TILE_ROUGH : 0) | (kPlot.isCity() ? TILE_CITY : 0);
			if (kPlot.isRevealed(eTeam))
			{
				// ArmyStepValidLand: revealed, land, a mountain only for a player who may cross it; territory TRUE
				if (!bWater && (bMountain || !kPlot.isMountain()))
					uTile |= TILE_LAND_OK;
				// ArmyStepValidWater: revealed, water or a coastal city or passable improvement, ice only for a player who
				// may cross it (deep water is refused only with MOVEFLAG_NO_OCEAN, not in kJobFlags); territory TRUE
				if ((bWater || kPlot.isCoastalCityOrPassableImprovement(kGrid.ePlayer, false, true)) && (bIce || !kPlot.isIce()))
					uTile |= TILE_WATER_OK;
			}
			kGrid.vTiles[i] = uTile;
		}
		// GetArmyPathsFromCity's target list: other teams' cities (allied city states left out) next to a plot we know
		for (int iPlayer = 0; iPlayer < MAX_PLAYERS; ++iPlayer)
		{
			CvPlayer& kLoopPlayer = GET_PLAYER((PlayerTypes)iPlayer);
			if (kLoopPlayer.getTeam() == eTeam)
				continue;
			if (kLoopPlayer.GetMinorCivAI()->GetAlly() == kGrid.ePlayer)
				continue;
			int iCity = 0;
			for (CvCity* pDestCity = kLoopPlayer.firstCity(&iCity); pDestCity != NULL; pDestCity = kLoopPlayer.nextCity(&iCity))
				if (pDestCity->plot()->isCity() && pDestCity->plot()->isAdjacentRevealed(eTeam))
					kGrid.vDest[pDestCity->plot()->GetPlotIndex()] = 1;
		}
		// GetArmyPathsFromCity's search data, land then water per city, in UpdateAttackTargets' city order
		int iCityLoop = 0;
		for (CvCity* pCity = kPlayer.firstCity(&iCityLoop); pCity != NULL; pCity = kPlayer.nextCity(&iCityLoop))
		{
			for (int iWater = 0; iWater < 2; iWater++)
			{
				const bool bWaterPath = iWater != 0;
				Job kJob;
				kJob.iX = pCity->getX();
				kJob.iY = pCity->getY();
				kJob.kData = SPathFinderUserData(kGrid.ePlayer, bWaterPath ? PT_ARMY_WATER : PT_ARMY_LAND, NO_PLAYER, INT_MAX);
				kJob.kData.iMaxNormalizedDistance = kPlayer.GetTrade()->GetTradeRouteRange(bWaterPath ? DOMAIN_SEA : DOMAIN_LAND, pCity);
				kJob.kData.iFlags |= CvUnit::MOVEFLAG_IGNORE_RIGHT_OF_PASSAGE;
				kJob.kData.iFlags |= CvUnit::MOVEFLAG_IGNORE_ENEMIES;
				vJobs.push_back(kJob);
			}
		}
	}
}

ArmyPaths::ArmyPaths(CvPlayer& kPlayer) : m_pBatch(NULL)
{
	if (kPlayer.getNumCities() <= 0 || !On())
		return;
	Count(STAT_CALLS);
	Batch* pBatch = new Batch();
	m_pBatch = pBatch;
	pBatch->bVerify = Verify();
	if (!gDLL->HasGameCoreLock())
	{
		gDLL->GetGameCoreLock();
		pBatch->bLocked = true;
	}
	try
	{
		Grid kGrid;
		Capture(kPlayer, kGrid, pBatch->vJobs);
		pBatch->iSlice = kGrid.iSlice;
		VP64MtAi::Report kReport;
		pBatch->bReady = BuildRows(kGrid, pBatch->vJobs, pBatch->vRows, kReport) && pBatch->vRows.size() == pBatch->vJobs.size();
		if (pBatch->bReady)
		{
			Count(STAT_BUILT);
			Count(STAT_JOBS, (long long)pBatch->vJobs.size());
			Count(STAT_PATHS, (long long)PathCount(pBatch->vRows));
			Count(STAT_MICROSECONDS, kReport.microseconds);
			Count(STAT_LANES, kReport.lanes);
		}
	}
	catch (...)
	{
		pBatch->bReady = false;
	}
	if (!pBatch->bReady)
	{
		Count(STAT_REFUSED);
		pBatch->vRows.clear();
		pBatch->Unlock();
	}
}

ArmyPaths::~ArmyPaths()
{
	if (!m_pBatch)
		return;
	m_pBatch->Unlock();
	delete m_pBatch;
	m_pBatch = NULL;
	MaybeFlush();
}

bool ArmyPaths::Take(const CvCity* pCity, std::map<int, SPath>& kLand, std::map<int, SPath>& kWater)
{
	if (!m_pBatch)
		return false;
	Batch& b = *m_pBatch;
	const size_t i = b.iNext;
	b.iNext += 2;
	b.iCompare = (size_t)-1;
	if (b.bReady && (i + 1 >= b.vRows.size() || b.vJobs[i].iX != pCity->getX() || b.vJobs[i].iY != pCity->getY() ||
		b.vJobs[i].kData.ePath != PT_ARMY_LAND || b.vJobs[i + 1].iX != pCity->getX() || b.vJobs[i + 1].iY != pCity->getY() ||
		b.vJobs[i + 1].kData.ePath != PT_ARMY_WATER || GC.getGame().getTurnSlice() != b.iSlice))
	{
		b.bReady = false;
		b.vRows.clear();
		Count(STAT_DROPPED);
	}
	if (!b.bReady)
	{
		b.Unlock();
		Count(STAT_ROWS_STOCK, 2);
		return false;
	}
	if (i + 2 >= b.vRows.size())
		b.Unlock();
	if (b.bVerify)
	{
		b.iCompare = i;
		Count(STAT_ROWS_STOCK, 2);
		return false;
	}
	kLand.swap(b.vRows[i]);
	kWater.swap(b.vRows[i + 1]);
	RetireStepSearch();
	RetireStepSearch();
	Count(STAT_ROWS_TAKEN, 2);
	return true;
}

void ArmyPaths::Check(const std::map<int, SPath>& kLand, const std::map<int, SPath>& kWater)
{
	if (!m_pBatch || m_pBatch->iCompare == (size_t)-1)
		return;
	Batch& b = *m_pBatch;
	const size_t i = b.iCompare;
	b.iCompare = (size_t)-1;
	if (i + 1 >= b.vRows.size())
		return;
	Count(STAT_COMPARED, 2);
	if (!SameRow(b.vRows[i], kLand))
		Count(STAT_MISMATCHES);
	if (!SameRow(b.vRows[i + 1], kWater))
		Count(STAT_MISMATCHES);
}
}
