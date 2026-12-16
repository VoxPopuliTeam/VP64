// VP64MtAiC7bC.inl: items G17 and G20 of child C7b of the "VP64 Multithreaded AI" port (c5-64bit-patch ticket 5639),
// included at the end of CvAStar.cpp inside `#if defined(VP64_MT_AI_C7B)`. What the items do, where they came from and
// why they cannot change a game: VP64MtAiC7bC.h.

namespace VP64MtAiC7bC
{
	// ---------------------------------------------------------------------------------------------------------------
	// G17: the mission shortlist and the empty-plot early out

	// the shortlist open on this thread (only the game core's update opens one: VP64MtAiC7b::On), and how many are open on
	// any thread (the fill's quick test: 0 in every search outside a shortlist)
	static thread_local Shortlist* t_pOpenShortlist = NULL;
	static volatile LONG s_iOpenShortlists = 0;

	// no Lua hook a land unit's path search or its node fill can raise (the same test as P14's guard, VP64P14Guard): the
	// airlift and sealift events (CvUnit::getAirliftFromPlot, getSealiftFromPlot, CvCity::CanAirlift, CanSealift, read by
	// UpdateNodeCacheData) and the unit's CanMoveInto event (CvUnit::canMoveInto). canLoad's CanLoadAt event is for air
	// units only (canEnterTerrain), and the city bombard range event runs only in a danger rebuild, which ends the
	// shortlist (ShortlistInterrupt).
	static bool NoSearchHooks(const CvUnit* pUnit)
	{
		if (MOD_EVENTS_AIRLIFT || MOD_EVENTS_SEALIFT || MOD_EVENTS_CITY_AIRLIFT || MOD_EVENTS_CITY_SEALIFT)
			return false;
		if (MOD_EVENTS_CAN_MOVE_INTO && pUnit->getUnitInfo().IsSendCanMoveIntoEvent())
			return false;
		return true;
	}

	// a unit whose node fill cannot depend on the search's destination: the destination only adds MOVEFLAG_ATTACK, and
	// only for a unit that can attack (UpdateNodeCacheData)
	static bool ShortlistUnit(const CvUnit* pUnit)
	{
		return pUnit->getDomainType() == DOMAIN_LAND && !pUnit->IsCombatUnit() && !pUnit->IsCanAttack() &&
			!pUnit->isHuman(ISHUMAN_AI_UNITS) && NoSearchHooks(pUnit);
	}

	// every field UpdateNodeCacheData fills, except the generation id and the end-turn danger (the build's
	// LabSameMessengerFill; the same list as P14's VP64P14SameFill)
	static bool SameFill(const CvPathNodeCacheData& a, const CvPathNodeCacheData& b)
	{
		return a.bIsRevealedToTeam == b.bIsRevealedToTeam && a.bPlotVisibleToTeam == b.bPlotVisibleToTeam &&
			a.bIsNonNativeDomain == b.bIsNonNativeDomain && a.bCanEnterTerrainIntermediate == b.bCanEnterTerrainIntermediate &&
			a.bCanEnterTerrainPermanent == b.bCanEnterTerrainPermanent &&
			a.bCanEnterTerritoryIntermediate == b.bCanEnterTerritoryIntermediate &&
			a.bCanEnterTerritoryPermanent == b.bCanEnterTerritoryPermanent && a.bIsNonEnemyCity == b.bIsNonEnemyCity &&
			a.bIsEnemyCity == b.bIsEnemyCity && a.bCanAirliftFromPlotCity == b.bCanAirliftFromPlotCity &&
			a.bCanAirliftFromPlotImprovement == b.bCanAirliftFromPlotImprovement &&
			a.bCanSealiftFromPlotCity == b.bCanSealiftFromPlotCity && a.bCanChangePortFromPlot == b.bCanChangePortFromPlot &&
			a.bIsVisibleEnemyUnit == b.bIsVisibleEnemyUnit && a.bIsVisibleEnemyCombatUnit == b.bIsVisibleEnemyCombatUnit &&
			a.bIsVisibleNeutralCombatUnit == b.bIsVisibleNeutralCombatUnit &&
			a.bUnitStackingLimitReached == b.bUnitStackingLimitReached && a.bIsValidRoute == b.bIsValidRoute &&
			a.iMoveFlags == b.iMoveFlags && a.plotMovementCostMultiplier == b.plotMovementCostMultiplier &&
			a.plotMovementCostAdder == b.plotMovementCostAdder;
	}

	Shortlist::Shortlist(const CvUnit* pUnit, int iChecks)
		: m_bOpen(false), m_bInterrupted(false), m_pUnit(pUnit), m_iChecks(iChecks), m_iSearches(0), m_iFlags(0), m_iTurn(0),
		  m_iSlice(0), m_iX(0), m_iY(0), m_iMoves(0), m_pBound(NULL), m_uStamp(0)
	{
		// one search keeps nothing for a later one
		if (!pUnit || iChecks < 2)
			return;
		if (t_pOpenShortlist)
		{
			// a shortlist inside a shortlist (not expected): neither keeps anything from here on
			t_pOpenShortlist->Interrupt();
			return;
		}
		if (!VP64MtAiC7b::On(VP64MtAiC7b::SITE_MISSION_SHORTLIST))
			return;
		if (!ShortlistUnit(pUnit) || !gDLL->HasGameCoreLock())
			return;
		try
		{
			// new zeroed records for each shortlist (the map may have changed since the last one)
			m_vRecords.resize((size_t)GC.getMap().numPlots());
		}
		catch (const std::bad_alloc&)
		{
			return;
		}
		m_iTurn = GC.getGame().getGameTurn();
		m_iSlice = GC.getGame().getTurnSlice();
		m_iX = pUnit->getX();
		m_iY = pUnit->getY();
		m_iMoves = pUnit->getMoves();
		m_bOpen = true;
		t_pOpenShortlist = this;
		InterlockedIncrement(&s_iOpenShortlists);
	}

	Shortlist::~Shortlist()
	{
		Close();
	}

	void Shortlist::Close()
	{
		if (!m_bOpen)
			return;
		m_bOpen = false;
		m_pBound = NULL;
		if (t_pOpenShortlist == this)
			t_pOpenShortlist = NULL;
		InterlockedDecrement(&s_iOpenShortlists);
	}

	void Shortlist::Begin(const CvAStar* pFinder, const CvUnit* pUnit)
	{
		if (!m_bOpen || m_bInterrupted)
			return;
		// the search's own data: UnitPathInitialize runs after the generation step, SanitizeFlags and Configure
		const SPathFinderUserData& data = pFinder->GetData();
		const bool bOwn = pFinder == static_cast<const CvAStar*>(&GC.GetPathFinder()) && gDLL->HasGameCoreLock() &&
			pUnit == m_pUnit && data.ePath == PT_UNIT_MOVEMENT && pFinder->HasValidDestination() &&
			data.plotsToIgnoreForZOC.empty() && data.ePlayer == pUnit->getOwner() && data.iUnitID == pUnit->GetID() &&
			pUnit->getX() == m_iX && pUnit->getY() == m_iY && pUnit->getMoves() == m_iMoves &&
			GC.getGame().getGameTurn() == m_iTurn && GC.getGame().getTurnSlice() == m_iSlice && ShortlistUnit(pUnit) &&
			m_iSearches < m_iChecks && (m_iSearches == 0 || data.iFlags == m_iFlags);
		if (!bOwn)
		{
			// another search ran inside the shortlist (another unit, finder or kind of search): keep nothing more
			m_bInterrupted = true;
			m_pBound = NULL;
			return;
		}
		if (m_iSearches == 0)
			m_iFlags = data.iFlags;
		m_iSearches++;
		m_pBound = pFinder;
		m_uStamp = pFinder->GetCurrentGenerationID();
	}

	bool Shortlist::Bound(const CvAStar* pFinder) const
	{
		return m_bOpen && !m_bInterrupted && m_pBound == pFinder && m_uStamp == pFinder->GetCurrentGenerationID();
	}

	bool Shortlist::Restore(CvAStarNode* pNode, unsigned int uGeneration)
	{
		const int iIndex = GC.getMap().plotNum(pNode->m_iX, pNode->m_iY);
		if (iIndex < 0 || (size_t)iIndex >= m_vRecords.size())
		{
			m_bInterrupted = true;
			return false;
		}
		const CvPathNodeCacheData& kRecord = m_vRecords[(size_t)iIndex];
		if (kRecord.iGenerationID == 0)
			return false; // not filled yet in this shortlist: stock's fill runs and Record keeps it
		if (VP64MtAiC7b::Verify())
			return false; // stock's fill runs and Record compares it with the record
		// as stock's fill leaves it: the fill's fields, the end-turn danger unknown (its stale value untouched), this
		// search's generation
		CvPathNodeCacheData& kData = pNode->m_kCostCacheData;
		const int iStaleDanger = kData.iEndTurnDanger;
		kData = kRecord;
		kData.iEndTurnDanger = iStaleDanger;
		kData.bEndTurnDangerKnown = false;
		kData.iGenerationID = uGeneration;
		VP64MtAiC7b::Count(VP64MtAiC7b::SITE_MISSION_SHORTLIST, VP64MtAiC7b::STAT_TAKEN);
		return true;
	}

	void Shortlist::Record(const CvAStarNode* pNode)
	{
		if (!m_bOpen || m_bInterrupted)
			return;
		const int iIndex = GC.getMap().plotNum(pNode->m_iX, pNode->m_iY);
		if (iIndex < 0 || (size_t)iIndex >= m_vRecords.size())
		{
			m_bInterrupted = true;
			return;
		}
		CvPathNodeCacheData& kRecord = m_vRecords[(size_t)iIndex];
		const CvPathNodeCacheData& kData = pNode->m_kCostCacheData;
		if (kRecord.iGenerationID == 0)
		{
			kRecord = kData; // its generation id is the search's, never 0
			return;
		}
		// verify mode: stock's fill ran where the record would have answered
		VP64MtAiC7b::Count(VP64MtAiC7b::SITE_MISSION_SHORTLIST, VP64MtAiC7b::STAT_COMPARED);
		if (!SameFill(kRecord, kData) || kData.bEndTurnDangerKnown)
		{
			VP64MtAiC7b::Count(VP64MtAiC7b::SITE_MISSION_SHORTLIST, VP64MtAiC7b::STAT_MISMATCHES);
			m_bInterrupted = true;
		}
	}

	void ShortlistBegin(const CvAStar* pFinder, const CvUnit* pUnit)
	{
		if (s_iOpenShortlists == 0)
			return;
		Shortlist* pShortlist = t_pOpenShortlist;
		if (pShortlist)
			pShortlist->Begin(pFinder, pUnit);
	}

	Shortlist* ShortlistBound(const CvAStar* pFinder)
	{
		if (s_iOpenShortlists == 0)
			return NULL;
		Shortlist* pShortlist = t_pOpenShortlist;
		return (pShortlist && pShortlist->Bound(pFinder)) ? pShortlist : NULL;
	}

	void ShortlistInterrupt()
	{
		if (s_iOpenShortlists == 0)
			return;
		Shortlist* pShortlist = t_pOpenShortlist;
		if (pShortlist)
			pShortlist->Interrupt();
	}

	bool EmptyPlotFill(const CvPlot* pPlot, const CvUnit* pUnit, bool bPlotOccupancyOverride, CvPathNodeCacheData& kData)
	{
		if (pPlot->headUnitNode() != NULL || !VP64MtAiC7b::On(VP64MtAiC7b::SITE_MISSION_EXTRA))
			return false;
		// CanStackUnitAtPlot is CountStackingUnitsAtPlot(pPlot) < getUnitLimit(), and the count is 0 without a unit
		const bool bLimitReached = pPlot->getUnitLimit() <= 0;
		if (VP64MtAiC7b::Verify())
		{
			// stock's four queries (reads), compared with the early out's answers; stock's text then runs
			const bool bEnemy = !bPlotOccupancyOverride && pPlot->isVisibleEnemyUnit(pUnit);
			const bool bDefender = !bPlotOccupancyOverride && pPlot->isVisibleEnemyDefender(pUnit);
			const bool bNeutral = pPlot->isNeutralUnit(pUnit->getOwner(), true, true);
			const bool bStack = !pUnit->CanStackUnitAtPlot(pPlot);
			VP64MtAiC7b::Count(VP64MtAiC7b::SITE_MISSION_EXTRA, VP64MtAiC7b::STAT_COMPARED);
			if (bEnemy || bDefender || bNeutral || bStack != bLimitReached)
				VP64MtAiC7b::Count(VP64MtAiC7b::SITE_MISSION_EXTRA, VP64MtAiC7b::STAT_MISMATCHES);
			return false;
		}
		// bIsVisibleEnemyUnit, bIsVisibleEnemyCombatUnit and bIsVisibleNeutralCombatUnit keep the false the fill set
		kData.bUnitStackingLimitReached = bLimitReached;
		VP64MtAiC7b::Count(VP64MtAiC7b::SITE_MISSION_EXTRA, VP64MtAiC7b::STAT_TAKEN);
		return true;
	}

	// ---------------------------------------------------------------------------------------------------------------
	// G20: the city connection flood

	// the step finder's searches open now (FindPathWithCurrentConfiguration, on any thread)
	static volatile LONG s_iStepDepth = 0;

	StepDepth::StepDepth(const CvAStar* pFinder) : m_bStep(pFinder == static_cast<const CvAStar*>(&GC.GetStepFinder()))
	{
		if (m_bStep)
			InterlockedIncrement(&s_iStepDepth);
	}

	StepDepth::~StepDepth()
	{
		if (m_bStep)
			InterlockedDecrement(&s_iStepDepth);
	}

	static bool SamePlots(const ReachablePlots& a, const ReachablePlots& b)
	{
		if (a.size() != b.size())
			return false;
		ReachablePlots::const_iterator itB = b.begin();
		for (ReachablePlots::const_iterator itA = a.begin(); itA != a.end(); ++itA, ++itB)
			if (itA->iPlotIndex != itB->iPlotIndex || itA->iPathLength != itB->iPathLength || itA->iMovesLeft != itB->iMovesLeft ||
				itA->iNormalizedDistanceRaw != itB->iNormalizedDistanceRaw)
				return false;
		return true;
	}

	ReachablePlots DirectPlots(int iX, int iY, const SPathFinderUserData& data)
	{
		CvStepFinder& kFinder = GC.GetStepFinder();
		if (!VP64MtAiC7b::On(VP64MtAiC7b::SITE_DIRECT_CONNECTIONS))
			return kFinder.GetPlotsInReach(iX, iY, data);
		const bool bVerify = VP64MtAiC7b::Verify();
		ReachablePlots kFlood;
		if (!kFinder.VP64DirectFlood(iX, iY, data, bVerify, kFlood))
			return kFinder.GetPlotsInReach(iX, iY, data);
		if (!bVerify)
		{
			VP64MtAiC7b::Count(VP64MtAiC7b::SITE_DIRECT_CONNECTIONS, VP64MtAiC7b::STAT_TAKEN);
			return kFlood;
		}
		// verify mode: the flood left the finder as it was (but for the configuration, which stock's call sets again)
		ReachablePlots kStock = kFinder.GetPlotsInReach(iX, iY, data);
		VP64MtAiC7b::Count(VP64MtAiC7b::SITE_DIRECT_CONNECTIONS, VP64MtAiC7b::STAT_COMPARED);
		if (!SamePlots(kFlood, kStock))
			VP64MtAiC7b::Count(VP64MtAiC7b::SITE_DIRECT_CONNECTIONS, VP64MtAiC7b::STAT_MISMATCHES);
		return kStock;
	}
}

// G20: the breadth-first flood of a city connection search, the plots in the order of stock's closed list. False when the
// search does not qualify; then nothing has changed but the configuration (Configure), which stock's call sets again.
bool CvStepFinder::VP64DirectFlood(int iX, int iY, const SPathFinderUserData& data, bool bVerify, ReachablePlots& kOut)
{
	kOut.clear();
	const bool bWater = data.ePath == PT_CITY_CONNECTION_WATER && data.eRoute == NO_ROUTE;
	const bool bRoad = data.ePath == PT_CITY_CONNECTION_LAND && data.eRoute == ROUTE_ROAD;
	const bool bRail = data.ePath == PT_CITY_CONNECTION_LAND && data.eRoute == ROUTE_RAILROAD;
	// UpdateRouteInfo's searches only: no flags, no unit, no turn, distance or move limit
	if (!(bWater || bRoad || bRail) || !data.bUseRivers || data.iFlags != 0 || data.ePlayer == NO_PLAYER || data.iUnitID != 0 ||
		data.eEnemy != NO_PLAYER || data.eBuild != NO_BUILD || data.eRoutePurpose != NO_ROUTE_PURPOSE ||
		!data.plotsToIgnoreForZOC.empty() || data.iMaxTurns != INT_MAX || data.iMaxNormalizedDistance != INT_MAX ||
		data.iMinMovesLeft != 0 || data.iStartMoves != 0)
		return false;

	// as stock's GetPlotsInReach: the game core lock for the whole search
	struct Lock
	{
		const bool bTaken;
		Lock() : bTaken(!gDLL->HasGameCoreLock()) { if (bTaken) gDLL->GetGameCoreLock(); }
		~Lock() { if (bTaken) gDLL->ReleaseGameCoreLock(); }
	} kLock;

	// a step finder search is open (this is a lazy city connection update inside its callbacks): stock's search runs, as
	// it changes the open search's nodes
	if (VP64MtAiC7bC::s_iStepDepth != 0)
		return false;
	CvMap& kMap = GC.getMap();
	if (MOD_CORE_DEBUGGING || this != &GC.GetStepFinder() || giKnownCostWeight != 1 || !IsInitialized(iX, iY, -1, -1) ||
		!isValid(iX, iY) || m_iColumns != kMap.getGridWidth() || m_iRows != kMap.getGridHeight())
		return false;
	// stock's first step (GetPlotsInReach)
	if (!Configure(data))
		return false;
	// no cost function (each step costs PATH_BASE_COST), no destination test, no hooks around the search, the validity
	// function of the path type, the river edges of a road search
	if (udCost != NULL || udDestValid != NULL || udInitializeFunc != NULL || udUninitializeFunc != NULL ||
		udValid != (bWater ? CityConnectionWaterValid : CityConnectionLandValid) ||
		udGetExtraChildrenFunc != (bWater ? NULL : CityConnectionLandGetExtraChildren) || m_iBasicPlotCost != PATH_BASE_COST)
		return false;

	const int iOrigin = kMap.plotNum(iX, iY);
	try
	{
		// a plot is tested once: its validity depends on it alone (the parent only matters for the start, which is
		// admitted unconditionally) and nothing changes during the flood (the validity functions only read)
		std::vector<unsigned char> vTouched((size_t)kMap.numPlots(), 0);
		std::vector<int> vOrder;
		vOrder.reserve(bWater ? (size_t)kMap.numPlots() : 256);
		vTouched[(size_t)iOrigin] = 1;
		vOrder.push_back(iOrigin);
		// the river edges (AddCityConnectionRiverConnections): only for roads, with MOD_BALANCE_RIVER_CITY_CONNECTIONS
		const bool bRivers = bRoad && MOD_BALANCE_RIVER_CITY_CONNECTIONS;
		// per river id: its plots not yet tested that an earlier source plot was too close to (the build's lists)
		std::map<int, std::vector<CvPlot*> > mapPending;
		int iDepth = 0;
		for (size_t iBegin = 0; iBegin < vOrder.size(); ++iDepth)
		{
			const size_t iEnd = vOrder.size();
			// stock's open list: cost = depth * PATH_BASE_COST, heuristic 0 (no destination), ties by y then x
			// (PrNodeIsBetter), so one level comes in ascending plot index (y * width + x)
			std::sort(vOrder.begin() + iBegin, vOrder.end());
			// stock's GetPlotsInReach entry of a node of this level (CvStepFinder::NodeAddedToPath: turns = steps, moves 0)
			const long iKnownCost = (long)(iDepth * PATH_BASE_COST);
			const int iNormalizedDistanceRaw = (iKnownCost * SPath::getNormalizedDistanceBase()) / m_iBasicPlotCost + 1;
			const unsigned short iTurns = (unsigned short)iDepth;
			for (size_t i = iBegin; i < iEnd; ++i)
			{
				const int iIndex = vOrder[i];
				kOut.insertNoIndex(SMovePlot(iIndex, iTurns, 0, iNormalizedDistanceRaw));

				const CvAStarNode* pNode = GetNode(iIndex % m_iColumns, iIndex / m_iColumns);
				// direct neighbors (CreateChildren)
				for (int iDir = 0; iDir < NUM_DIRECTION_TYPES; ++iDir)
				{
					const CvAStarNode* pNext = pNode->m_apNeighbors[iDir];
					if (!pNext)
						continue;
					const int iNext = kMap.plotNum(pNext->m_iX, pNext->m_iY);
					if (vTouched[(size_t)iNext])
						continue;
					vTouched[(size_t)iNext] = 1;
					if (udFunc(udValid, pNode, pNext, m_sData))
						vOrder.push_back(iNext);
				}
				if (!bRivers)
					continue;

				// extra children (CityConnectionLandGetExtraChildren -> AddCityConnectionRiverConnections, road search)
				CvPlot* pFrom = kMap.plotByIndexUnchecked(iIndex);
				if (!pFrom->isFreshWater())
					continue;
				if ((pFrom->getRouteType() == NO_ROUTE || pFrom->IsRoutePillaged()) &&
					!GET_PLAYER(m_sData.ePlayer).GetSameRouteBenefitFromTrait(pFrom, m_sData.eRoute))
					continue;
				for (int iDir = 0; iDir < NUM_DIRECTION_TYPES; ++iDir)
				{
					const int iRiverID = pFrom->GetRiverID((DirectionTypes)iDir);
					if (iRiverID == -1)
						continue;
					std::map<int, std::vector<CvPlot*> >::iterator itPending = mapPending.find(iRiverID);
					if (itPending == mapPending.end())
					{
						CvRiver* pRiver = kMap.GetRiverById(iRiverID);
						if (!pRiver)
							continue;
						// the first source on this river: stock's children are its plots at distance 2 or more; the
						// others wait for a later source
						std::vector<CvPlot*>& vWait = mapPending[iRiverID];
						const std::vector<CvPlot*>& vRiverPlots = pRiver->GetPlots();
						for (size_t j = 0; j < vRiverPlots.size(); ++j)
						{
							CvPlot* pTo = vRiverPlots[j];
							const int iTo = pTo->GetPlotIndex();
							if (vTouched[(size_t)iTo])
								continue;
							if (pTo != pFrom && plotDistance(*pFrom, *pTo) >= 2)
							{
								vTouched[(size_t)iTo] = 1;
								if (udFunc(udValid, pNode, GetNode(pTo->getX(), pTo->getY()), m_sData))
									vOrder.push_back(iTo);
							}
							else
								vWait.push_back(pTo);
						}
					}
					else
					{
						// a later source: the plots the earlier sources did not test (the others are tested already, so
						// stock's repeat of them changes nothing)
						std::vector<CvPlot*>& vWait = itPending->second;
						size_t iKept = 0;
						for (size_t j = 0; j < vWait.size(); ++j)
						{
							CvPlot* pTo = vWait[j];
							const int iTo = pTo->GetPlotIndex();
							if (vTouched[(size_t)iTo])
								continue;
							if (pTo != pFrom && plotDistance(*pFrom, *pTo) >= 2)
							{
								vTouched[(size_t)iTo] = 1;
								if (udFunc(udValid, pNode, GetNode(pTo->getX(), pTo->getY()), m_sData))
									vOrder.push_back(iTo);
							}
							else
								vWait[iKept++] = pTo;
						}
						vWait.resize(iKept);
					}
				}
			}
			iBegin = iEnd;
		}
	}
	catch (const std::bad_alloc&)
	{
		kOut.clear();
		return false;
	}

	if (bVerify)
		return true; // stock's search runs next and leaves the finder as it always does

	// the finder as the next search finds it after stock's: one generation used (FindPathWithCurrentConfiguration), the
	// start and no destination, the node lists reset (stock's next search resets the nodes stock's search left; here no
	// node was touched, so the last search's nodes are reset now)
	m_iCurrentGenerationID++;
	if (m_iCurrentGenerationID == 0)
		m_iCurrentGenerationID = 1;
	m_iXstart = iX;
	m_iYstart = iY;
	m_iXdest = -1;
	m_iYdest = -1;
	Reset();
	return true;
}
