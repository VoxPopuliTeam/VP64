// VP64MtAiC2.inl: child C2 of the "VP64 Multithreaded AI" port (ticket 5633), included at the end of
// CvAStar.cpp inside `#if defined(VP64_MT_AI_C2)`, after the trade package (VP64SpeedTrade.inl): it uses that file's
// PATH_BASE_COST, the four trade path callbacks (to check the configuration it models) and the trade package's store.
// What it does, where it came from and why it cannot change a game: VP64MtAiC2.h.
#include "VP64MtAiC2.h"
#include <memory>

// the path finder's and the trade package's test builds count from every search in globals or compare every search:
// the threaded path stays off in them
#if defined(VP64_SPEED_OPENLIST_VERIFY) || defined(VP64_SPEED_OPENLIST_SPOIL_EVERY) || \
	defined(VP64_SPEED_P5_VERIFY) || defined(VP64_SPEED_P5_SPOIL) || defined(VP64_SPEED_P5_SPOIL_EVERY) || \
	defined(VP64_SPEED_OPENLIST_SPOIL) || defined(VP64_SPEED_P6_VERIFY) || defined(VP64_SPEED_P6_SPOIL) || \
	defined(VP64_SPEED_P6_SPOIL_EVERY) || defined(VP64_SPEED_P14_VERIFY) || defined(VP64_SPEED_P14_SPOIL) || \
	defined(VP64_SPEED_P14_SPOIL_EVERY) || defined(VP64_SPEED_TRADE_VERIFY) || defined(VP64_SPEED_TRADE_SPOIL) || \
	defined(VP64_SPEED_TRADE_SPOIL_EVERY) || defined(VP64_SPEED_OPENLIST_MEASURE)
#define VP64_MT_AI_C2_TEST_BUILD 1
#else
#define VP64_MT_AI_C2_TEST_BUILD 0
#endif

#include "VP64MtAiHooks.h"

namespace VP64MtAiC2
{
// ---------------------------------------------------------------------------------------------------------------------
// switches and counters
namespace
{
	long long s_aiStats[NUM_STATS] = {};

	const char* const s_aszStats[NUM_STATS] =
	{
		"calls", "built", "refused", "small", "jobs", "predicted_hits", "rows_taken", "rows_store", "rows_stock", "dropped",
		"compared", "mismatches", "paths", "microseconds", "capture_microseconds", "lanes", "tested",
		"updates", "search_microseconds", "plan_microseconds",
		"n0", "n1", "n2_3", "n4_7", "n8_15", "n16_31", "n32", "t0", "t1", "t2_3", "t4_7", "t8_15", "t16_31", "t32",
		"b0", "b1", "b2_3", "b4_7", "b8_15", "b16_31", "b32", "w0", "w1", "w2_3", "w4_7", "w8_15", "w16_31", "w32", "snapshot_plots"
	};

	long long Ticks()
	{
		LARGE_INTEGER k;
		QueryPerformanceCounter(&k);
		return k.QuadPart;
	}

	// a counter of microseconds is kept in ticks and written in microseconds
	bool IsTicks(int i)
	{
		return i == STAT_SEARCH_MICROSECONDS || i == STAT_PLAN_MICROSECONDS ||
			i == STAT_CAPTURE_MICROSECONDS || (i >= STAT_T0 && i <= STAT_T32);
	}

	long long Microseconds(long long iTicks)
	{
		LARGE_INTEGER k;
		QueryPerformanceFrequency(&k);
		return (long long)((double)iTicks * 1000000.0 / (double)k.QuadPart);
	}

	int WorkBucket(int iWork)
	{
		return iWork <= 1 ? (iWork <= 0 ? 0 : 1) : iWork < 4 ? 2 : iWork < 8 ? 3 : iWork < 16 ? 4 : iWork < 32 ? 5 : 6;
	}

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
			const DWORD n = GetEnvironmentVariableA("VP64_MT_AI_C2_DIR", szDir, sizeof(szDir));
			if (n == 0 || n >= sizeof(szDir))
				return;
			_snprintf_s(szPath, sizeof(szPath), _TRUNCATE, "%s\\VP64MtAiC2-%lu.txt", szDir, (unsigned long)GetCurrentProcessId());
		}
	};

	const char* ReportPath()
	{
		static const ReportDir s_kDir;
		return s_kDir.szPath[0] ? s_kDir.szPath : NULL;
	}

	// G2 is on for this call: C1's key, lanes and guard, not a test build
	bool On()
	{
		if (VP64_MT_AI_C2_TEST_BUILD)
			return false;
		return VP64MtAi::ItemOn(VP64MtAi::ITEM_PARALLEL_TRADE);
	}
}

bool Verify()
{
	static const bool s_bVerify = ReadSwitch("VP64_MT_AI_C2_VERIFY");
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
	fprintf(pFile, "keys %s %d lanes %d test_build %d\nverify %d\n",
		VP64MtAi::Info(VP64MtAi::ITEM_PARALLEL_TRADE).szKey, VP64MtAi::KeyOn(VP64MtAi::ITEM_PARALLEL_TRADE) ? 1 : 0,
		VP64MtAi::Lanes(), VP64_MT_AI_C2_TEST_BUILD, Verify() ? 1 : 0);
	for (int i = 0; i < NUM_STATS; i++)
		fprintf(pFile, "%s %lld\n", s_aszStats[i], IsTicks(i) ? Microseconds(s_aiStats[i]) : s_aiStats[i]);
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
	// what the four trade path callbacks read of a plot for the searching player (each bit only where a callback can
	// read it; a bit a callback never reads for that plot may stay 0)
	enum CellBit
	{
		CELL_REVEALED = 1 << 0,			// isRevealed(team)
		CELL_CITY = 1 << 1,				// isCity
		CELL_WATER = 1 << 2,			// isWater
		CELL_DEEP = 1 << 3,				// isDeepWater
		CELL_SHALLOW = 1 << 4,			// isShallowWater
		CELL_ICE = 1 << 5,				// isIce
		CELL_OWNED = 1 << 6,			// isOwned
		CELL_AT_WAR = 1 << 7,			// owned, and the player's team is at war with the plot's team
		CELL_CAMP = 1 << 8,				// getRevealedImprovementType(team) is the barbarian camp
		CELL_VALID_MOVE = 1 << 9,		// isValidMovePlot(player, false) (where TradePathLandValid reads it)
		CELL_COASTAL = 1 << 10,			// isCoastalCityOrPassableImprovement(player, false, false)
		CELL_PASSABLE = 1 << 11,		// IsImprovementPassable (where TradePathWaterCost reads it)
		CELL_ROUTE = 1 << 12,			// isRoute
		CELL_ROAD = 1 << 13,			// getRouteType() == ROUTE_ROAD
		CELL_RAILROAD = 1 << 14,		// getRouteType() == ROUTE_RAILROAD
		CELL_WOODS = 1 << 15,			// feature forest or jungle
		CELL_HARD = 1 << 16,			// TradePathLandCost's terrain and feature penalty test
		CELL_OWN_TEAM = 1 << 17,		// getTeam() == the player's team
		CELL_FLAT = 1 << 18				// isFlatlands
	};

	struct Cell
	{
		unsigned int uFlags;
		int iYield;			// TradePathLandCost's min(20, extra yield discount) of this plot as the node (0 unless own)
		int iRiver;			// index into Grid::vRivers, or -1: no river side and no woodland trait
		Cell() : uFlags(0), iYield(0), iRiver(-1) {}
	};

	// per neighbour of a land plot (by plot index): IsAlongSameRiver and isRiverCrossing(directionXY) of stock
	struct RiverEntry
	{
		int aiNeighbor[NUM_DIRECTION_TYPES];	// plotDirection's plot index per direction, -1 off the map
		unsigned char uAlong;					// bit d: IsAlongSameRiver(neighbor d)
		unsigned char uCrossing;				// bit d: isRiverCrossing(directionXY(this, neighbor d))
	};

	// GetMultiplePaths' failsafe on a path's length
	const size_t kPathNodeLimit = 10000;
	// a batch with fewer searches than this is left to stock: the snapshot reads the whole map, which fewer searches do not
	// pay back (set by counted work on a huge map, not by times: the patch's notes on child C2, 4a)
	const int kMinJobs = 8;

	int MinJobs()
	{
		static int s_iMin = 0;
		if (s_iMin == 0)
		{
			char szValue[16] = {};
			const DWORD n = GetEnvironmentVariableA("VP64_MT_AI_C2_MINJOBS", szValue, sizeof(szValue));
			const int iValue = (n == 0 || n >= sizeof(szValue)) ? 0 : atoi(szValue);
			s_iMin = iValue > 0 ? iValue : kMinJobs;
		}
		return s_iMin;
	}

	struct Grid
	{
		int iWidth, iHeight;
		bool bWrapX, bWrapY;
		int iTurn, iSlice;
		PlayerTypes ePlayer;
		bool bCanCrossOcean, bCanCrossMountain, bRiverTradeRoad, bWoodland, bAltIroquois;
		std::vector<Cell> vCells;			// per plot index (y * width + x)
		std::vector<RiverEntry> vRivers;
		std::vector<unsigned char> vDest;	// per plot index: in UpdateTradePathCache's destination list
		Grid() : iWidth(0), iHeight(0), bWrapX(false), bWrapY(false), iTurn(0), iSlice(0), ePlayer(NO_PLAYER),
			bCanCrossOcean(false), bCanCrossMountain(false), bRiverTradeRoad(false), bWoodland(false), bAltIroquois(false) {}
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
		// a node's coordinates and its turn count (one per step in the step finder) are 16-bit
		const long long iPlots = (long long)kGrid.iWidth * kGrid.iHeight;
		return iPlots <= SHRT_MAX && kGrid.vCells.size() == (size_t)iPlots && kGrid.vDest.size() == (size_t)iPlots;
	}

	// a job the copy models: UpdateTradePathCache's search data, and costs that cannot overflow LinkChild's sum, its
	// range product or GetMultiplePaths' normalization (stock would compute the same values; refusing
	// keeps doubt out). The largest step is a canal (12 bases on water) or a penalized land step (1.5 bases).
	bool JobFits(const Grid& kGrid, const Job& kJob)
	{
		const SPathFinderUserData& d = kJob.kData;
		if (kJob.iX < 0 || kJob.iX >= kGrid.iWidth || kJob.iY < 0 || kJob.iY >= kGrid.iHeight)
			return false;
		if ((d.ePath != PT_TRADE_WATER && d.ePath != PT_TRADE_LAND) || d.ePlayer != kGrid.ePlayer || d.eEnemy != NO_PLAYER ||
			d.iUnitID != 0 || d.iFlags != 0 || d.iMaxTurns != INT_MAX || d.iMinMovesLeft != 0 || d.iStartMoves != 0 ||
			d.eBuild != NO_BUILD || d.eRoute != NO_ROUTE || d.eRoutePurpose != NO_ROUTE_PURPOSE || d.bUseRivers ||
			!d.plotsToIgnoreForZOC.empty() || d.iMaxNormalizedDistance < 0)
			return false;
		const long long iMaxStep = PATH_BASE_COST * 12LL;
		const long long iUnbounded = (long long)(kGrid.vCells.size() - 1) * iMaxStep;
		const long long iRange = d.iMaxNormalizedDistance == INT_MAX ? iUnbounded : (long long)d.iMaxNormalizedDistance * PATH_BASE_COST;
		const long long iHighest = (std::min)(iUnbounded, iRange);
		return iRange <= INT_MAX && iHighest <= INT_MAX - iMaxStep && iHighest <= (INT_MAX - 1) / SPath::getNormalizedDistanceBase();
	}

	// a CvStepFinder whose trade callbacks read the snapshot; one per lane, used by one thread at a time
	class Finder : public CvStepFinder
	{
	public:
		Finder() : m_pGrid(NULL), m_pTouched(NULL), m_uTouchGen(0), m_iRiverMiss(0) {}

		// game thread, before a batch: the nodes for this map, and the check that stock's trade configuration is the
		// one the copy below models (the callbacks and hooks, no destination test, no extra children, the base cost)
		bool Prepare(const Grid& kGrid, const SPathFinderUserData& kWater, const SPathFinderUserData& kLand)
		{
			if (m_ppaaNodes == NULL || m_iColumns != kGrid.iWidth || m_iRows != kGrid.iHeight || m_bWrapX != kGrid.bWrapX || m_bWrapY != kGrid.bWrapY)
				Initialize(kGrid.iWidth, kGrid.iHeight, kGrid.bWrapX, kGrid.bWrapY);
			if (m_vTouchStamp.size() != kGrid.vCells.size())
			{
				m_vTouchStamp.assign(kGrid.vCells.size(), 0u);
				m_uTouchGen = 0;
			}
			return StockConfigured(kWater) && StockConfigured(kLand);
		}

		// any lane: stock's GetMultiplePaths for this job, on the snapshot; vTouched gets the plots stock's callbacks
		// would have touched (the trade package's record); false: a neighbour outside the snapshot's model
		bool Search(const Grid& kGrid, const Job& kJob, Row& kRow, std::vector<int>& vTouched,
			long long& iTested)
		{
			const bool bWater = kJob.kData.ePath == PT_TRADE_WATER;
			m_pGrid = &kGrid;
			m_sData = kJob.kData;
			SetFunctionPointers(NULL, NULL, bWater ? WaterCost : LandCost, bWater ? WaterValid : LandValid, NULL, NULL, NULL);
			m_iBasicPlotCost = PATH_BASE_COST;
			m_iRiverMiss = 0;
			vTouched.clear();
			m_pTouched = &vTouched;
			if (++m_uTouchGen == 0)
			{
				std::fill(m_vTouchStamp.begin(), m_vTouchStamp.end(), 0u);
				m_uTouchGen = 1;
			}
			Flood(kJob.iX, kJob.iY);
			Collect(kGrid, kRow);
			iTested = m_iTestedNodes;
			m_pTouched = NULL;
			m_pGrid = NULL;
			return m_iRiverMiss == 0;
		}

	private:
		bool StockConfigured(const SPathFinderUserData& kData)
		{
			if (!Configure(kData))
				return false;
			const bool bWater = kData.ePath == PT_TRADE_WATER;
			if (!bWater && kData.ePath != PT_TRADE_LAND)
				return false;
			return udCost == (bWater ? TradePathWaterCost : TradePathLandCost) &&
				udValid == (bWater ? TradePathWaterValid : TradePathLandValid) &&
				udInitializeFunc == TradePathInitialize && udUninitializeFunc == TradePathUninitialize &&
				udDestValid == NULL && udGetExtraChildrenFunc == NULL && m_iBasicPlotCost == PATH_BASE_COST;
		}

		int Index(const CvAStarNode* pNode) const
		{
			return pNode->m_iY * m_pGrid->iWidth + pNode->m_iX;
		}

		// the trade package's touch hook (VP64TradeTouch) as stock's callbacks call it: each plot once per search
		void Touch(int iIndex) const
		{
			if (m_vTouchStamp[iIndex] != m_uTouchGen)
			{
				m_vTouchStamp[iIndex] = m_uTouchGen;
				m_pTouched->push_back(iIndex);
			}
		}

		// the river answers of the step from a to b, from a's entry (stock asks a: IsAlongSameRiver(b) and
		// isRiverCrossing(directionXY(a, b)))
		bool RiverBits(const Cell& kFrom, int iTo, bool& bAlong, bool& bCrossing) const
		{
			bAlong = false;
			bCrossing = false;
			if (kFrom.iRiver < 0)
				return true;	// no river side (IsAlongSameRiver is false for every neighbour) and no woodland trait
			const RiverEntry& e = m_pGrid->vRivers[kFrom.iRiver];
			for (int d = 0; d < NUM_DIRECTION_TYPES; d++)
			{
				if (e.aiNeighbor[d] == iTo)
				{
					bAlong = (e.uAlong >> d) & 1;
					bCrossing = (e.uCrossing >> d) & 1;
					return true;
				}
			}
			return false;
		}

		// TradePathLandValid on the snapshot (with its touches)
		static int LandValid(const CvAStarNode* parent, const CvAStarNode* node, const SPathFinderUserData&, const CvAStar* finder)
		{
			if (parent == NULL)
				return TRUE;
			const Finder& kSelf = *static_cast<const Finder*>(finder);
			const int iFrom = kSelf.Index(parent);
			const int iTo = kSelf.Index(node);
			kSelf.Touch(iFrom);
			kSelf.Touch(iTo);
			const unsigned int uTo = kSelf.m_pGrid->vCells[iTo].uFlags;
			if (!(uTo & CELL_REVEALED))
				return FALSE;
			if (uTo & CELL_CITY)
				return TRUE;
			if (uTo & CELL_WATER)
				return FALSE;
			if (uTo & CELL_CAMP)
				return FALSE;
			if (!(uTo & CELL_VALID_MOVE))
				return FALSE;
			const unsigned int uFrom = kSelf.m_pGrid->vCells[iFrom].uFlags;
			if ((uFrom & CELL_OWNED) && (uFrom & CELL_CITY) && (uFrom & CELL_AT_WAR))
				return FALSE;
			return TRUE;
		}

		// TradePathLandCost on the snapshot (with its touches), the same tests in the same order
		static int LandCost(const CvAStarNode* parent, const CvAStarNode* node, const SPathFinderUserData&, CvAStar* finder)
		{
			const Finder& kSelf = *static_cast<const Finder*>(finder);
			const Grid& g = *kSelf.m_pGrid;
			const int iFrom = kSelf.Index(parent);
			const int iTo = kSelf.Index(node);
			kSelf.Touch(iFrom);
			kSelf.Touch(iTo);
			const Cell& kFrom = g.vCells[iFrom];
			const Cell& kTo = g.vCells[iTo];
			const unsigned int uFrom = kFrom.uFlags;
			const unsigned int uTo = kTo.uFlags;

			int iRouteDiscountTimes120 = 0;
			bool bIgnoreTerrain = false;
			if ((uFrom & CELL_RAILROAD) && (uTo & CELL_ROUTE))
				iRouteDiscountTimes120 = (uTo & CELL_RAILROAD) ? 70 : 54;
			else if ((uFrom & CELL_ROAD) && (uTo & CELL_ROUTE))
				iRouteDiscountTimes120 = 54;
			else
			{
				bool bAlong = false, bCrossing = false;
				const bool bWoodsTest = (uTo & CELL_WOODS) && g.bWoodland && (g.bAltIroquois || (uTo & CELL_OWN_TEAM));
				if (bWoodsTest || kFrom.iRiver >= 0)
				{
					if (!kSelf.RiverBits(kFrom, iTo, bAlong, bCrossing))
					{
						kSelf.m_iRiverMiss++;	// the job's row is refused
						return -1;
					}
				}
				if (bWoodsTest && !bCrossing)
					iRouteDiscountTimes120 = 40;
				else if (bAlong)
				{
					if (g.bRiverTradeRoad)
						iRouteDiscountTimes120 = 40;
					else
						bIgnoreTerrain = true;
				}
				else if (uTo & CELL_CITY)
					bIgnoreTerrain = true;
			}

			iRouteDiscountTimes120 += kTo.iYield;
			if (iRouteDiscountTimes120 > 0)
				bIgnoreTerrain = true;

			int iCost = PATH_BASE_COST * (120 - iRouteDiscountTimes120) / 120;
			if ((uTo & CELL_HARD) && !bIgnoreTerrain)
				iCost += PATH_BASE_COST / 4;
			if (!(uTo & CELL_FLAT) && !bIgnoreTerrain && !g.bCanCrossMountain)
				iCost += PATH_BASE_COST / 4;
			return iCost;
		}

		// TradePathWaterValid on the snapshot (with its touches); MOVEFLAG_PRETEND_CANALS is never set (JobFits)
		static int WaterValid(const CvAStarNode* parent, const CvAStarNode* node, const SPathFinderUserData&, const CvAStar* finder)
		{
			if (parent == NULL)
				return TRUE;
			const Finder& kSelf = *static_cast<const Finder*>(finder);
			const int iFrom = kSelf.Index(parent);
			const int iTo = kSelf.Index(node);
			kSelf.Touch(iFrom);
			kSelf.Touch(iTo);
			const unsigned int uTo = kSelf.m_pGrid->vCells[iTo].uFlags;
			if (!(uTo & CELL_REVEALED))
				return FALSE;
			if ((uTo & CELL_ICE) && !(uTo & CELL_OWNED))
				return FALSE;
			if (uTo & CELL_DEEP)
				return kSelf.m_pGrid->bCanCrossOcean ? TRUE : FALSE;
			else if (uTo & CELL_SHALLOW)
			{
				const unsigned int uFrom = kSelf.m_pGrid->vCells[iFrom].uFlags;
				if ((uFrom & CELL_OWNED) && (uFrom & CELL_AT_WAR) && (uFrom & CELL_COASTAL))
					return FALSE;
				return TRUE;
			}
			else if (uTo & CELL_COASTAL)
				return TRUE;
			return FALSE;
		}

		// TradePathWaterCost on the snapshot (with its touch)
		static int WaterCost(const CvAStarNode*, const CvAStarNode* node, const SPathFinderUserData&, CvAStar* finder)
		{
			const Finder& kSelf = *static_cast<const Finder*>(finder);
			const int iTo = kSelf.Index(node);
			kSelf.Touch(iTo);
			const unsigned int uTo = kSelf.m_pGrid->vCells[iTo].uFlags;
			int iCost = PATH_BASE_COST;
			if ((uTo & CELL_DEEP) && !kSelf.m_pGrid->bCanCrossOcean)
				iCost += PATH_BASE_COST / 3;
			if (!(uTo & CELL_WATER) && !(uTo & CELL_CITY))
			{
				if (uTo & CELL_PASSABLE)
					iCost += PATH_BASE_COST * 3;
				else
					iCost += PATH_BASE_COST * 11;
			}
			return iCost;
		}

		// CvAStar::Reset less its last lines: the path log globals belong to the game thread's finders. A copy, so that
		// Reset itself, which every search of the game runs, keeps the code its PGO profile was trained on
		void ResetPrivate()
		{
#if VP64_MT_AI_C2_TEST_BUILD
			Reset();	// the path finder's test builds: On() is false, no private finder ever searches
#else
			m_pBest = NULL;
			m_iDestHitCount = 0;
#if defined(VP64_SPEED_OPENLIST)
			for (size_t i = 0; i < m_vp64Open.size(); ++i)
				m_vp64Open.node(i)->clear();
			m_vp64Open.clear();
#endif
			for (std::vector<CvAStarNode*>::iterator it = m_openNodes.begin(); it != m_openNodes.end(); ++it)
				(*it)->clear();
			for (std::vector<CvAStarNode*>::iterator it = m_closedNodes.begin(); it != m_closedNodes.end(); ++it)
				(*it)->clear();
			m_openNodes.clear();
			m_closedNodes.clear();
			m_childNodes.clear();
			m_iProcessedNodes = 0;
			m_iTestedNodes = 0;
			m_iRounds = 0;
			m_bAirliftCitiesChecked = false;
			m_bAirliftImprovementsChecked = false;
			m_bSealiftCitiesChecked = false;
			m_bChangePortCitiesChecked = false;
#endif
		}

		// FindPathWithCurrentConfiguration for a search without a destination and without the destination hook (Prepare
		// checked them), less its debug block (path log, run-time histogram: globals) and the begin and end hooks
		// (TradePathInitialize / TradePathUninitialize fill and read only the finder's scratch buffer, which the
		// snapshot callbacks do not read)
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
			ResetPrivate();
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
				if (m_iRiverMiss != 0)
					break;	// the row is refused anyway
			}
		}

		// GetMultiplePaths' walk over the closed nodes (P5's PF15 form: a destination plot takes one closed node)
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
		std::vector<int>* m_pTouched;
		mutable std::vector<unsigned int> m_vTouchStamp;
		unsigned int m_uTouchGen;
		mutable int m_iRiverMiss;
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
		const std::vector<int>* pWork;			// the job index of each executor job
		std::vector<Row>* pRows;				// per job index
		std::vector<std::vector<int> >* pTouched;
		std::vector<long long>* pTested;		// per executor job
		Finder* apFinders[VP64MtAi::MaxLanes];
		int iWidth;
		volatile LONG iBad;
	};

	void SearchJob(void* pContext, int iWork, int iLane)
	{
		Work& kWork = *static_cast<Work*>(pContext);
		if (iLane < 0 || iLane >= kWork.iWidth)
		{
			InterlockedExchange(&kWork.iBad, 1);
			return;
		}
		const int iJob = (*kWork.pWork)[iWork];
		if (!kWork.apFinders[iLane]->Search(*kWork.pGrid, (*kWork.pJobs)[iJob], (*kWork.pRows)[iJob],
			(*kWork.pTouched)[iJob], (*kWork.pTested)[iWork]))
			InterlockedExchange(&kWork.iBad, 1);
	}

	struct BuildingScope
	{
		bool& bFlag;
		explicit BuildingScope(bool& b) : bFlag(b) { bFlag = true; }
		~BuildingScope() { bFlag = false; }
	};

	// game thread: the rows of the jobs vHave marks, or false (then nothing is used)
	bool BuildRows(const Grid& kGrid, const std::vector<Job>& vJobs, const std::vector<unsigned char>& vHave,
		std::vector<Row>& vRows, std::vector<std::vector<int> >& vTouched, VP64MtAi::Report& kReport)
	{
		kReport = VP64MtAi::Report();
		Workspace& kSpace = TheWorkspace();
		// Capture lists each city's water job, then its land job
		if (kSpace.bBuilding || vJobs.size() < 2 || vJobs.size() > (size_t)INT_MAX || vHave.size() != vJobs.size() ||
			!GridFits(kGrid) || vJobs[0].kData.ePath != PT_TRADE_WATER || vJobs[1].kData.ePath != PT_TRADE_LAND)
			return false;
		std::vector<int> vWork;
		for (size_t i = 0; i < vJobs.size(); i++)
		{
			if (!JobFits(kGrid, vJobs[i]))
				return false;
			if (vHave[i])
				vWork.push_back((int)i);
		}
		const int iJobs = (int)vWork.size();
		const int iWidth = (std::min)(iJobs, VP64MtAi::ForegroundLanes(VP64MtAi::Lanes()));
		if (iJobs <= 0 || iWidth <= 0)
			return false;
		const BuildingScope kScope(kSpace.bBuilding);
		try
		{
			Work kWork;
			kWork.pGrid = &kGrid;
			kWork.pJobs = &vJobs;
			kWork.pWork = &vWork;
			kWork.iWidth = iWidth;
			kWork.iBad = 0;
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
			std::vector<std::vector<int> > vStagedTouched(vJobs.size());
			std::vector<long long> vTested(vWork.size(), 0);
			kWork.pRows = &vStaged;
			kWork.pTouched = &vStagedTouched;
			kWork.pTested = &vTested;
			const bool bRan = VP64MtAi::Run("trade-paths", kGrid.iTurn, (int)kGrid.ePlayer, iJobs, &kWork, SearchJob, iWidth, kReport);
			if (bRan && kReport.ok && kReport.completed == iJobs && kWork.iBad == 0)
			{
				vRows.swap(vStaged);
				vTouched.swap(vStagedTouched);
				long long iTested = 0;
				for (size_t i = 0; i < vWork.size(); i++)
					iTested += vTested[i];
				Count(STAT_TESTED, iTested);
				Count((Stat)(STAT_B0 + WorkBucket(iJobs)));
				Count((Stat)(STAT_W0 + WorkBucket(iJobs)), iTested);
				Count(STAT_SNAPSHOT_PLOTS, (long long)kGrid.vCells.size());
				return true;
			}
			// refused by the executor before any job ran, or every job ran to its end (a river neighbour outside the
			// snapshot's model ends a search between rounds, with its nodes in its finder's lists): the finders stay
			if ((!bRan && kReport.completed == 0) || (kReport.ok && kReport.completed == iJobs))
				return false;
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
	// GetMultiplePaths' search would move them (P5's destination stamp; FindPathWithCurrentConfiguration's generation)
	void RetireStepSearch()
	{
		CvStepFinder& kStep = GC.GetStepFinder();
		kStep.VP64MtAiC2RetireSearch();
#if defined(VP64_SPEED_P5)
		VP64P5::FinderData& kDest = kStep.VP64P5Data();
		if (++kDest.uDestStamp == 0)
		{
			kDest.vDest.assign(kDest.vDest.size(), VP64P5::DestSlot());
			kDest.uDestStamp = 1;
		}
#endif
	}

#if defined(VP64_SPEED_TRADE)
	// the trade package's lookup without its effects: would VP64TradeLookup answer this search from its store now?
	// The same tests in the same order (scope, thread, path type, player, flags, the key, the configuration hash, the
	// touched plots' hashes); it fills the package's plot signature memo for this scope's generation (values of the
	// live map, which the real lookup at the row's turn reads again) and its statistics counters, nothing else.
	bool StoreWouldAnswer(const CvPlot* pStart, const SPathFinderUserData& d)
	{
		using namespace VP64Trade;
		if (!g_s.bScope || g_s.bRecording || !pStart || GetCurrentThreadId() != g_s.uThread)
			return false;
		if ((d.ePath != PT_TRADE_WATER && d.ePath != PT_TRADE_LAND) || d.ePlayer != g_s.ePlayer)
			return false;
		if (d.iFlags & CvUnit::MOVEFLAG_PRETEND_CANALS)
			return false;
		if (g_s.iMemoYield != g_iLockYield)
			NewMemoGeneration();
		const unsigned long long uKey = ((unsigned long long)(unsigned int)d.ePlayer << 40) | ((unsigned long long)(unsigned int)d.ePath << 32)
			| (unsigned long long)(unsigned int)pStart->GetPlotIndex();
		std::unordered_map<unsigned long long, Entry>::const_iterator it = g_s.store.find(uKey);
		if (it == g_s.store.end() || it->second.uCfg != Cfg(pStart, d))
			return false;
		return Validate(it->second, TypeIndex(d.ePath));
	}
#endif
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
// one UpdateTradePathCache call (game thread)
struct Batch
{
	bool bLocked;				// this object took the game-core lock (stock's GetMultiplePaths takes it per search)
	bool bReady;				// the rows are usable for the next search
	bool bVerify;
	int iSlice;
	const std::vector<CvPlot*>* pDest;	// UpdateTradePathCache's destination list, and its size at the snapshot
	size_t nDest;
	size_t iNext;				// the next search's job
	size_t iCompare;			// verify mode: the job Take refused last (npos: none)
	std::vector<Job> vJobs;
	std::vector<unsigned char> vHave;	// per job: a worker builds (built) its row
	std::vector<Row> vRows;
	std::vector<std::vector<int> > vTouched;
	Batch() : bLocked(false), bReady(false), bVerify(false), iSlice(0), pDest(NULL), nDest(0), iNext(0), iCompare((size_t)-1) {}
	// the snapshot's rows are no longer read (refused, dropped, or the last search answered): stock's searches from
	// here take the lock themselves, as without the batch
	void Unlock()
	{
		if (bLocked)
			gDLL->ReleaseGameCoreLock();
		bLocked = false;
	}
};

namespace
{
	// UpdateTradePathCache's search data for every city of the player, water then land per city, in the loop's order
	void MakeJobs(CvPlayer& kPlayer, std::vector<Job>& vJobs)
	{
		int iCityLoop = 0;
		for (CvCity* pCity = kPlayer.firstCity(&iCityLoop); pCity != NULL; pCity = kPlayer.nextCity(&iCityLoop))
		{
			for (int iLand = 0; iLand < 2; iLand++)
			{
				const bool bLand = iLand != 0;
				Job kJob;
				kJob.iX = pCity->getX();
				kJob.iY = pCity->getY();
				kJob.kData = SPathFinderUserData(kPlayer.GetID(), bLand ? PT_TRADE_LAND : PT_TRADE_WATER);
				kJob.kData.iMaxNormalizedDistance = kPlayer.GetTrade()->GetTradeRouteRange(bLand ? DOMAIN_LAND : DOMAIN_SEA, pCity);
				vJobs.push_back(kJob);
			}
		}
	}

	// what the four trade callbacks read, for every plot (each read here is a plain read of the plot, the player, the
	// team or the city; the river answers through stock's own CvPlot functions)
	void Capture(CvPlayer& kPlayer, const std::vector<CvPlot*>& vDestPlots, Grid& kGrid)
	{
		CvMap& kMap = GC.getMap();
		kGrid.iWidth = kMap.getGridWidth();
		kGrid.iHeight = kMap.getGridHeight();
		kGrid.bWrapX = kMap.isWrapX();
		kGrid.bWrapY = kMap.isWrapY();
		kGrid.ePlayer = kPlayer.GetID();
		kGrid.iTurn = GC.getGame().getGameTurn();
		kGrid.iSlice = GC.getGame().getTurnSlice();
		// TradePathInitialize's cache for a player and a search without flags
		const TeamTypes eTeam = kPlayer.getTeam();
		CvTeam& kTeam = GET_TEAM(eTeam);
		kGrid.bCanCrossOcean = kPlayer.CanCrossOcean();
		kGrid.bCanCrossMountain = kPlayer.CanCrossMountain();
		CvPlayerTraits* pTraits = kPlayer.GetPlayerTraits();
		kGrid.bRiverTradeRoad = pTraits ? pTraits->IsRiverTradeRoad() : false;
		kGrid.bWoodland = pTraits ? pTraits->IsWoodlandMovementBonus() : false;
		kGrid.bAltIroquois = MOD_BALANCE_ALTERNATE_IROQUOIS_TRAIT;
		const RouteTypes eRouteTypeForImprovement = (kPlayer.GetCurrentEra() >= 4) ? ROUTE_RAILROAD : ROUTE_ROAD;
		const ImprovementTypes eCamp = (ImprovementTypes)GD_INT_GET(BARBARIAN_CAMP_IMPROVEMENT);
		const PlayerTypes ePlayer = kGrid.ePlayer;

		const int iPlots = kMap.numPlots();
		if (iPlots != kGrid.iWidth * kGrid.iHeight)
			return;	// GridFits refuses
		kGrid.vCells.assign(iPlots, Cell());
		kGrid.vRivers.clear();
		kGrid.vDest.assign(iPlots, 0);
		for (int i = 0; i < iPlots; i++)
		{
			CvPlot& kPlot = *kMap.plotByIndexUnchecked(i);
			if (kPlot.GetPlotIndex() != i || kPlot.getX() + kPlot.getY() * kGrid.iWidth != i)
			{
				kGrid.vCells.clear();	// GridFits refuses
				return;
			}
			Cell& c = kGrid.vCells[i];
			unsigned int u = 0;
			const bool bRevealed = kPlot.isRevealed(eTeam);
			const bool bCity = kPlot.isCity();
			const bool bWater = kPlot.isWater();
			const bool bOwned = kPlot.isOwned();
			const TeamTypes ePlotTeam = kPlot.getTeam();
			const bool bAtWar = bOwned && kTeam.isAtWar(ePlotTeam);
			u |= bRevealed ? CELL_REVEALED : 0;
			u |= bCity ? CELL_CITY : 0;
			u |= bWater ? CELL_WATER : 0;
			const bool bDeep = kPlot.isDeepWater();
			const bool bShallow = kPlot.isShallowWater();
			u |= bDeep ? CELL_DEEP : 0;
			u |= bShallow ? CELL_SHALLOW : 0;
			u |= kPlot.isIce() ? CELL_ICE : 0;
			u |= bOwned ? CELL_OWNED : 0;
			u |= bAtWar ? CELL_AT_WAR : 0;
			u |= (ePlotTeam == eTeam) ? CELL_OWN_TEAM : 0;
			// TradePathWaterValid reads the coastal predicate of a node that is neither deep nor shallow water and of an
			// owned parent at war
			if ((!bDeep && !bShallow) || bAtWar)
				u |= kPlot.isCoastalCityOrPassableImprovement(ePlayer, false, false) ? CELL_COASTAL : 0;
			if (!bWater && !bCity)
				u |= kPlot.IsImprovementPassable() ? CELL_PASSABLE : 0;
			if (bRevealed && !bCity && !bWater)
			{
				const bool bCamp = kPlot.getRevealedImprovementType(eTeam) == eCamp;
				u |= bCamp ? CELL_CAMP : 0;
				if (!bCamp)
					u |= kPlot.isValidMovePlot(ePlayer, false) ? CELL_VALID_MOVE : 0;
			}
			const RouteTypes eRoute = kPlot.getRouteType();
			u |= kPlot.isRoute() ? CELL_ROUTE : 0;
			u |= (eRoute == ROUTE_ROAD) ? CELL_ROAD : 0;
			u |= (eRoute == ROUTE_RAILROAD) ? CELL_RAILROAD : 0;
			const FeatureTypes eFeature = kPlot.getFeatureType();
			const TerrainTypes eTerrain = kPlot.getTerrainType();
			u |= (eFeature == FEATURE_FOREST || eFeature == FEATURE_JUNGLE) ? CELL_WOODS : 0;
			if ((eTerrain == TERRAIN_DESERT || eTerrain == TERRAIN_SNOW || eFeature == FEATURE_FOREST || eFeature == FEATURE_JUNGLE || eFeature == FEATURE_MARSH) &&
				eFeature != FEATURE_FLOOD_PLAINS && eFeature != FEATURE_OASIS)
				u |= CELL_HARD;
			u |= kPlot.isFlatlands() ? CELL_FLAT : 0;
			c.uFlags = u;

			// TradePathLandCost's extra yield discount of this plot as the node
			if (kPlot.getOwner() == ePlayer)
			{
				int iExtraYieldDiscount = 0;
				if (bCity)
				{
					const CvCity* pCity = kPlot.getPlotCity();
					for (int iYield = 0; iYield < NUM_YIELD_TYPES; iYield++)
					{
						if (pCity->GetYieldFromPassingTR((YieldTypes)iYield) > 0)
						{
							iExtraYieldDiscount += pCity->GetYieldFromPassingTR((YieldTypes)iYield);
							break;
						}
					}
				}
				if (kPlot.getImprovementType() != NO_IMPROVEMENT)
				{
					for (int iYield = 0; iYield < NUM_YIELD_TYPES; iYield++)
						iExtraYieldDiscount += GC.getImprovementInfo(kPlot.getImprovementType())->GetRouteYieldChanges(eRouteTypeForImprovement, iYield);
				}
				c.iYield = min(20, iExtraYieldDiscount);
			}

			// TradePathLandCost asks a land parent IsAlongSameRiver(node) (false for every node when the parent has no
			// river side: both of its tests start with one of the parent's sides) and, with the woodland trait,
			// isRiverCrossing(directionXY(parent, node))
			if (!bWater || bCity)
			{
				unsigned char uSides = 0;
				for (int d = 0; d < NUM_DIRECTION_TYPES; d++)
					if (kPlot.IsRiverSide((DirectionTypes)d))
						uSides |= (unsigned char)(1 << d);
				if (uSides != 0 || kGrid.bWoodland)
				{
					RiverEntry e;
					e.uAlong = 0;
					e.uCrossing = 0;
					for (int d = 0; d < NUM_DIRECTION_TYPES; d++)
					{
						const CvPlot* pNext = plotDirection(kPlot.getX(), kPlot.getY(), (DirectionTypes)d);
						e.aiNeighbor[d] = pNext ? pNext->GetPlotIndex() : -1;
						if (!pNext)
							continue;
						if (uSides != 0 && kPlot.IsAlongSameRiver(pNext))
							e.uAlong |= (unsigned char)(1 << d);
						if (kGrid.bWoodland && kPlot.isRiverCrossing(directionXY(&kPlot, pNext)))
							e.uCrossing |= (unsigned char)(1 << d);
					}
					c.iRiver = (int)kGrid.vRivers.size();
					kGrid.vRivers.push_back(e);
				}
			}
		}
		for (size_t i = 0; i < vDestPlots.size(); i++)
		{
			const int iIndex = vDestPlots[i] ? vDestPlots[i]->GetPlotIndex() : -1;
			if (iIndex < 0 || iIndex >= iPlots)
			{
				kGrid.vCells.clear();	// GridFits refuses
				return;
			}
			kGrid.vDest[iIndex] = 1;
		}
	}
}

TradePaths::TradePaths(CvPlayer& kPlayer, const std::vector<CvPlot*>& vDestPlots) : m_pBatch(NULL),
	m_bTimed(ReportPath() != NULL), m_iWork(-1), m_iTicks(0), m_iFrom(0)
{
	if (kPlayer.getNumCities() <= 0)
	{
		m_bTimed = false;
		return;
	}
	if (!m_bTimed)
	{
		Open(kPlayer, vDestPlots);
		return;
	}
	const long long iFrom = Ticks();
	Open(kPlayer, vDestPlots);
	m_iTicks += Ticks() - iFrom;
}

void TradePaths::Open(CvPlayer& kPlayer, const std::vector<CvPlot*>& vDestPlots)
{
	if (!On())
		return;
	Count(STAT_CALLS);
	Batch* pBatch = new Batch();
	m_pBatch = pBatch;
	pBatch->bVerify = Verify();
	pBatch->pDest = &vDestPlots;
	pBatch->nDest = vDestPlots.size();
	if (!gDLL->HasGameCoreLock())
	{
		gDLL->GetGameCoreLock();
		pBatch->bLocked = true;
	}
	try
	{
		MakeJobs(kPlayer, pBatch->vJobs);
		// the searches the trade package will answer from its store stay with it (verify mode: every search runs)
		pBatch->vHave.assign(pBatch->vJobs.size(), 1);
		int iWork = (int)pBatch->vJobs.size();
#if defined(VP64_SPEED_TRADE)
		if (!pBatch->bVerify)
		{
			const long long iPlanFrom = Ticks();
			CvMap& kMap = GC.getMap();
			for (size_t i = 0; i < pBatch->vJobs.size(); i++)
			{
				const Job& kJob = pBatch->vJobs[i];
				if (StoreWouldAnswer(kMap.plot(kJob.iX, kJob.iY), kJob.kData))
				{
					pBatch->vHave[i] = 0;
					iWork--;
					Count(STAT_PREDICTED_HITS);
				}
			}
			Count(STAT_PLAN_MICROSECONDS, Ticks() - iPlanFrom);
		}
#endif
		m_iWork = iWork;
		if (iWork < MinJobs())
			Count(STAT_SMALL);
		else
		{
			Grid kGrid;
			const long long iCaptureFrom = Ticks();
			Capture(kPlayer, vDestPlots, kGrid);
			Count(STAT_CAPTURE_MICROSECONDS, Ticks() - iCaptureFrom);
			pBatch->iSlice = kGrid.iSlice;
			VP64MtAi::Report kReport;
			pBatch->bReady = BuildRows(kGrid, pBatch->vJobs, pBatch->vHave, pBatch->vRows, pBatch->vTouched, kReport) &&
				pBatch->vRows.size() == pBatch->vJobs.size() && pBatch->vTouched.size() == pBatch->vJobs.size();
			if (pBatch->bReady)
			{
				Count(STAT_BUILT);
				Count(STAT_JOBS, iWork);
				Count(STAT_PATHS, (long long)PathCount(pBatch->vRows));
				Count(STAT_MICROSECONDS, kReport.microseconds);
				Count(STAT_LANES, kReport.lanes);
			}
			else
				Count(STAT_REFUSED);
		}
	}
	catch (...)
	{
		pBatch->bReady = false;
	}
	if (!pBatch->bReady)
	{
		pBatch->vRows.clear();
		pBatch->vTouched.clear();
		pBatch->Unlock();
	}
}

TradePaths::~TradePaths()
{
	if (m_bTimed)
	{
		Count(STAT_UPDATES);
		Count(STAT_SEARCH_MICROSECONDS, m_iTicks);
		if (m_iWork >= 0)
		{
			Count((Stat)(STAT_N0 + WorkBucket(m_iWork)));
			Count((Stat)(STAT_T0 + WorkBucket(m_iWork)), m_iTicks);
		}
		MaybeFlush();
	}
	if (!m_pBatch)
		return;
	m_pBatch->Unlock();
	delete m_pBatch;
	m_pBatch = NULL;
}

bool TradePaths::Take(const CvPlot* pOrigin, const std::vector<CvPlot*>& vDestPlots, const SPathFinderUserData& kData,
	std::map<int, SPath>& kRow)
{
	if (!m_bTimed)
		return TakeRow(pOrigin, vDestPlots, kData, kRow);
	const long long iFrom = Ticks();
	const bool bTaken = TakeRow(pOrigin, vDestPlots, kData, kRow);
	if (bTaken)
		m_iTicks += Ticks() - iFrom;
	else
		m_iFrom = iFrom;	// stock's search follows; Check ends the part
	return bTaken;
}

bool TradePaths::TakeRow(const CvPlot* pOrigin, const std::vector<CvPlot*>& vDestPlots, const SPathFinderUserData& kData,
	std::map<int, SPath>& kRow)
{
	if (!m_pBatch)
		return false;
	Batch& b = *m_pBatch;
	const size_t i = b.iNext++;
	b.iCompare = (size_t)-1;
	if (b.bReady && (i >= b.vJobs.size() || !pOrigin || b.vJobs[i].iX != pOrigin->getX() || b.vJobs[i].iY != pOrigin->getY() ||
		!SameData(b.vJobs[i].kData, kData) || &vDestPlots != b.pDest || vDestPlots.size() != b.nDest ||
		GC.getGame().getTurnSlice() != b.iSlice))
	{
		b.bReady = false;
		b.vRows.clear();
		b.vTouched.clear();
		Count(STAT_DROPPED);
	}
	if (!b.bReady)
	{
		b.Unlock();
		Count(STAT_ROWS_STOCK);
		return false;
	}
	const bool bLast = i + 1 >= b.vJobs.size();
	if (b.bVerify)
	{
		b.iCompare = i;
		if (bLast)
			b.Unlock();
		Count(STAT_ROWS_STOCK);
		return false;
	}
	bool bTaken = false;
#if defined(VP64_SPEED_TRADE)
	// stock's GetMultiplePaths asks the trade package first (after Configure, whose effects on the shared step finder
	// the next search's Configure overwrites); a hit returns before the search and its counters
	kRow.clear();
	const int iState = VP64TradeLookup(pOrigin, kData, kData, kRow);
	if (iState == 1)
	{
		Count(STAT_ROWS_STORE);
		bTaken = true;
	}
	else if (b.vHave[i])
	{
		kRow.swap(b.vRows[i]);
		if (iState >= 2)
		{
			// the package recorded nothing (no search ran on this thread): its record is the worker's touched plots,
			// the set stock's callbacks would have touched; then stock's store
			VP64Trade::g_s.aRec.swap(b.vTouched[i]);
			VP64TradeStore(iState, kRow, kData);
		}
		RetireStepSearch();
		Count(STAT_ROWS_TAKEN);
		bTaken = true;
	}
	else
	{
		// the store was expected to answer and did not: stock's search looks up again, searches and stores
		if (iState >= 2)
			VP64Trade::g_s.bRecording = false;
		Count(STAT_ROWS_STOCK);
	}
#else
	if (b.vHave[i])
	{
		kRow.swap(b.vRows[i]);
		RetireStepSearch();
		Count(STAT_ROWS_TAKEN);
		bTaken = true;
	}
	else
		Count(STAT_ROWS_STOCK);
#endif
	if (bLast)
		b.Unlock();
	return bTaken;
}

void TradePaths::Check(const std::map<int, SPath>& kRow)
{
	if (m_iFrom != 0)
	{
		m_iTicks += Ticks() - m_iFrom;
		m_iFrom = 0;
	}
	if (!m_pBatch || m_pBatch->iCompare == (size_t)-1)
		return;
	Batch& b = *m_pBatch;
	const size_t i = b.iCompare;
	b.iCompare = (size_t)-1;
	if (i >= b.vRows.size() || !b.vHave[i])
		return;
	Count(STAT_COMPARED);
	if (!SameRow(b.vRows[i], kRow))
		Count(STAT_MISMATCHES);
}
// ---------------------------------------------------------------------------------------------------------------------
// the hooks (VP64MtAiHooks.h, ticket 5892): stock code reaches TradePaths and Release only through this table, which is
// published at load only when the key or the test counters folder is set
namespace
{
	void* HookOpen(CvPlayer& kPlayer, const std::vector<CvPlot*>& vDestPlots)
	{
		return new TradePaths(kPlayer, vDestPlots);
	}

	bool HookTake(void* pHandle, const CvPlot* pOrigin, const std::vector<CvPlot*>& vDestPlots,
		const SPathFinderUserData& kData, std::map<int, SPath>& kRow)
	{
		return static_cast<TradePaths*>(pHandle)->Take(pOrigin, vDestPlots, kData, kRow);
	}

	void HookCheck(void* pHandle, const std::map<int, SPath>& kRow)
	{
		static_cast<TradePaths*>(pHandle)->Check(kRow);
	}

	void HookClose(void* pHandle)
	{
		delete static_cast<TradePaths*>(pHandle);
	}

	const VP64MtAiHooks::TradeTable s_kHooks = { &HookOpen, &HookTake, &HookCheck, &HookClose, &Release };

	// A2: a constructor function, not an object with a dynamic initializer (CvAStar.cpp's static initializer stays as it was)
	__attribute__((constructor)) void InstallHooks()
	{
		if (VP64MtAi::KeyOn(VP64MtAi::ITEM_PARALLEL_TRADE) || ReportPath() != NULL)
			VP64MtAiHooks::g_pTrade = &s_kHooks;
	}
}
}

namespace VP64MtAiHooks
{
	const TradeTable* volatile g_pTrade = NULL;

	// the scope's methods, out of line (A2): UpdateTradePathCache keeps one call for each, as it had to VP64MtAiC2::TradePaths
	VP64_MT_AI_HOOK TradeScope::TradeScope(CvPlayer& kPlayer, const std::vector<CvPlot*>& vDestPlots) : m_pTable(g_pTrade), m_pHandle(NULL)
	{
		if (m_pTable)
			m_pHandle = m_pTable->pfnOpen(kPlayer, vDestPlots);
	}

	VP64_MT_AI_HOOK TradeScope::~TradeScope()
	{
		if (m_pHandle)
			m_pTable->pfnClose(m_pHandle);
	}

	VP64_MT_AI_HOOK bool TradeScope::Take(const CvPlot* pOrigin, const std::vector<CvPlot*>& vDestPlots, const SPathFinderUserData& kData,
		std::map<int, SPath>& kRow)
	{
		return m_pHandle && m_pTable->pfnTake(m_pHandle, pOrigin, vDestPlots, kData, kRow);
	}

	VP64_MT_AI_HOOK void TradeScope::Check(const std::map<int, SPath>& kRow)
	{
		if (m_pHandle)
			m_pTable->pfnCheck(m_pHandle, kRow);
	}

	// CvGame::uninit's hook (as its direct call to VP64MtAiC2::Release was)
	VP64_MT_AI_HOOK bool ReleaseTrade()
	{
		const TradeTable* pTrade = g_pTrade;
		return pTrade ? pTrade->pfnRelease() : true;
	}
}
