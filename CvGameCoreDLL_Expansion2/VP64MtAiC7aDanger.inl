// VP64MtAiC7aDanger.inl: item G12 of child C7a of the "VP64 Multithreaded AI" port (c5-64bit-patch ticket 5638),
// included at the end of CvDangerPlots.cpp inside `#if defined(VP64_MT_AI_C7A)`. What the item does, where it came from
// and why it cannot change a game: VP64MtAiC7aDanger.h.

namespace VP64MtAiC7aDanger
{
	// ---------------------------------------------------------------------------------------------------------------
	// G12 part 1: the fog ring

	FogRing::FogRing()
		: m_iWidth(0)
		, m_iHeight(0)
	{
		if (!VP64MtAiC7a::On(VP64MtAiC7a::SITE_DANGER_FOG))
			return;

		// stock's loop is j < RING_PLOTS[2] through iterateRingPlots, which reads the ring table for j < MAX_CITY_PLOTS
		const int iTablePlots = MAX_CITY_PLOTS;
		if (RING_PLOTS[2] != FOG_RING_PLOTS || iTablePlots < FOG_RING_PLOTS)
			return;

		const CvMap& kMap = GC.getMap();
		const int iWidth = kMap.getGridWidth();
		const int iHeight = kMap.getGridHeight();
		if (iWidth < 5 || iHeight < 5 || iWidth > 32767 || iHeight > 32767)
			return;

		const int* aiDX = GC.getCityPlotX();
		const int* aiDY = GC.getCityPlotY();
		for (int j = 0; j < FOG_RING_PLOTS; j++)
		{
			const int iDX = aiDX[j];
			const int iDY = aiDY[j];
			// only the radius-2 hexagon: then no ring plot of an inner plot needs a wrap or falls off the map
			if (iDX < -2 || iDX > 2 || iDY < -2 || iDY > 2 || iDX + iDY < -2 || iDX + iDY > 2)
				return;
			for (int iParity = 0; iParity < 2; iParity++)
			{
				// hexspaceXToX(xToHexspaceX(x, y) + dx, y + dy) - x for y = 2k + parity, y + dy >= 0:
				// dx + floor((parity + dy) / 2), computed on a non-negative numerator
				const int iOffX = iDX + (iParity + iDY + 4) / 2 - 2;
				if (iOffX < -2 || iOffX > 2)
					return;
				m_aaiDelta[iParity][j] = iWidth * iDY + iOffX;
			}
		}
		m_iWidth = iWidth;
		m_iHeight = iHeight;
	}

	bool FogRing::Add(std::vector<CvDangerPlotContents>& vDangerPlots, const CvPlot* pHidden, DomainTypes eDomain) const
	{
		if (m_iWidth == 0)
			return false;
		const int iX = pHidden->getX();
		const int iY = pHidden->getY();
		if (iX < 2 || iY < 2 || iX >= m_iWidth - 2 || iY >= m_iHeight - 2)
			return false;

		const CvMap& kMap = GC.getMap();
		const int iCenter = iY * m_iWidth + iX;
		const int* aiDelta = m_aaiDelta[iY & 1];

		if (VP64MtAiC7a::Verify())
		{
			// the same plots as stock's iterateRingPlots, in stock's order; stock's loop then runs
			bool bSame = true;
			for (int j = 0; j < FOG_RING_PLOTS; j++)
			{
				if (iterateRingPlots(pHidden, j) != kMap.plotByIndexUnchecked(iCenter + aiDelta[j]))
					bSame = false;
			}
			VP64MtAiC7a::Count(VP64MtAiC7a::SITE_DANGER_FOG, VP64MtAiC7a::STAT_COMPARED);
			if (!bSame)
				VP64MtAiC7a::Count(VP64MtAiC7a::SITE_DANGER_FOG, VP64MtAiC7a::STAT_MISMATCHES);
			return false;
		}

		// stock's loop body for each ring plot, in stock's order (iterateRingPlots never returns NULL here)
		for (int j = 0; j < FOG_RING_PLOTS; j++)
		{
			const CvPlot* pAttackPlot = kMap.plotByIndexUnchecked(iCenter + aiDelta[j]);
			if (pAttackPlot->getDomain() == eDomain)
				vDangerPlots[pAttackPlot->GetPlotIndex()].m_iFogCount++;
		}
		VP64MtAiC7a::Count(VP64MtAiC7a::SITE_DANGER_FOG, VP64MtAiC7a::STAT_TAKEN);
		return true;
	}

	// ---------------------------------------------------------------------------------------------------------------
	// G12 part 2: the first reach

	namespace
	{
		// the open requests on the game core's path finder, per thread (the build's LabFirst::outer)
		thread_local int t_iFirstOuter = 0;
	}

	bool FirstOuterWanted()
	{
		return VP64MtAi::KeyOn(VP64MtAi::ITEM_DANGER_FIRST_REACH) && gDLL->IsGameCoreThread();
	}

	FirstOuter::FirstOuter(bool bActive) : m_bActive(bActive)
	{
		if (m_bActive)
			t_iFirstOuter++;
	}

	FirstOuter::~FirstOuter()
	{
		if (m_bActive)
			t_iFirstOuter--;
	}

#if defined(VP64_SPEED_DANGER)
	namespace
	{
		typedef unsigned long long u64;

		// one kept reach (the build's LabFirst::Book item)
		struct FirstItem
		{
			VP64Danger::Snap snap;
			int iTeam;
			LONG64 iStamp;
			ReachablePlots rows;
		};

		// the kept reaches of one update, with the build's budget: 16 MB per update, counted with a per-record allowance,
		// no refund for a record dropped
		struct FirstBook
		{
			std::map<u64, FirstItem> entries;
			size_t uRemaining;
			FirstBook() : uRemaining(16u * 1024 * 1024) {}
		};
		const size_t kFirstOverhead = sizeof(FirstItem) + 128;
		const size_t kFirstRowCost = sizeof(SMovePlot) + sizeof(std::pair<int, size_t>);

		// shared with the setters of any thread: a frame is open, the stamp, the setters between their two PlotScope bumps
		volatile LONG s_iFirstOpen = 0;
		volatile LONG64 s_iFirstStamp = 1;
		volatile LONG s_iFirstWriting = 0;

		// the frame: the game core's thread only (CvGame::update, through UpdateScope)
		int s_iFirstDepth = 0;			// nested updates: only the outermost frame keeps anything
		bool s_bFirstBlocked = false;	// nothing more is kept or used in this update
		bool s_bFirstInside = false;	// a FirstReach is in its search
		int s_iFirstTurn = -1;
		int s_iFirstPlots = 0;
		FirstBook* s_pFirstBook = NULL;

		// the package keeps no entries: no state yet (before the process's first turn start) or one that keeps nothing
		// until the next turn start (after a load: VP64Danger::GameReset)
		bool FirstWindow()
		{
			const VP64Danger::State* p = VP64Danger::Get();
			return p == NULL || p->bPartial;
		}

		// nothing changed since iStamp was read, and the lookup is not inside a core finder request
		bool FirstStable(LONG64 iStamp)
		{
			return s_iFirstOpen != 0 && !s_bFirstBlocked && s_iFirstWriting == 0 && s_iFirstStamp == iStamp &&
				t_iFirstOuter == 0 && FirstWindow() && GC.getGame().getGameTurn() == s_iFirstTurn &&
				GC.getMap().numPlots() == s_iFirstPlots;
		}

		// the build's canObserveFirst without its frame test (FirstStable): the danger search of an ordinary unit, whose
		// search raises no Lua hook
		bool FirstAccepts(const CvUnit* pUnit, int iFlags, const PlotIndexContainer& zoc)
		{
			// CvDangerPlots::UpdateDangerSingleUnit's flags
			const int iWanted = CvUnit::MOVEFLAG_IGNORE_STACKING_SELF | CvUnit::MOVEFLAG_IGNORE_STACKING_NEUTRAL |
				CvUnit::MOVEFLAG_IGNORE_ENEMIES | CvUnit::MOVEFLAG_IGNORE_DANGER |
				(MOD_COMBATAI_TWO_PASS_DANGER ? CvUnit::MOVEFLAG_SELECTIVE_ZOC : CvUnit::MOVEFLAG_IGNORE_ZOC);
			if (iFlags != iWanted || !zoc.empty())
				return false;
			if (GC.getGame().isDebugMode() || (GC.getLogging() && GC.getAILogging()))
				return false;
			if (pUnit->getDomainType() == DOMAIN_AIR || pUnit->AI_getUnitAIType() == UNITAI_EXPLORE ||
				pUnit->AI_getUnitAIType() == UNITAI_EXPLORE_SEA ||
				pUnit->isHasPromotion((PromotionTypes)GD_INT_GET(PROMOTION_UNWELCOME_EVANGELIST)))
				return false;
			if (MOD_EVENTS_AIRLIFT || MOD_EVENTS_SEALIFT || MOD_EVENTS_CITY_AIRLIFT || MOD_EVENTS_CITY_SEALIFT)
				return false;
			if (MOD_EVENTS_CAN_MOVE_INTO && pUnit->getUnitInfo().IsSendCanMoveIntoEvent())
				return false;
			return true;
		}

		// the search's closed nodes used an airlift, a sealift or a port change (it read cities anywhere: not kept)
		bool FirstJump()
		{
			const std::vector<CvAStarNode*>& closed = GC.GetPathFinder().VP64ClosedNodes();
			for (std::vector<CvAStarNode*>::const_iterator it = closed.begin(); it != closed.end(); ++it)
			{
				const CvPathNodeCacheData& c = (*it)->m_kCostCacheData;
				if (c.bCanAirliftFromPlotCity || c.bCanSealiftFromPlotCity || c.bCanChangePortFromPlot)
					return true;
			}
			return false;
		}

		void FirstForget(u64 uKey)
		{
			if (s_pFirstBook)
				s_pFirstBook->entries.erase(uKey);
		}

		void FirstStore(u64 uKey, const VP64Danger::Snap& snap, int iTeam, LONG64 iStamp, const ReachablePlots& rows)
		{
			if (!s_pFirstBook)
				s_pFirstBook = new FirstBook();
			FirstBook& kBook = *s_pFirstBook;
			if (kBook.uRemaining < kFirstOverhead || rows.size() > (kBook.uRemaining - kFirstOverhead) / kFirstRowCost)
				return;
			FirstItem kItem;
			kItem.snap = snap;
			kItem.iTeam = iTeam;
			kItem.iStamp = iStamp;
			kItem.rows = rows;
			if (!kBook.entries.insert(std::make_pair(uKey, kItem)).second)
				return;
			kBook.uRemaining -= kFirstOverhead + rows.size() * kFirstRowCost;
		}

		// verify mode: every entry and its lookup position equal
		bool FirstSame(const ReachablePlots& a, const ReachablePlots& b)
		{
			if (a.size() != b.size())
				return false;
			for (ReachablePlots::const_iterator ia = a.begin(), ib = b.begin(); ia != a.end(); ++ia, ++ib)
			{
				if (ia->iPlotIndex != ib->iPlotIndex || ia->iPathLength != ib->iPathLength ||
					ia->iMovesLeft != ib->iMovesLeft || ia->iNormalizedDistanceRaw != ib->iNormalizedDistanceRaw)
					return false;
				if (a.find(ia->iPlotIndex) - a.begin() != b.find(ib->iPlotIndex) - b.begin())
					return false;
			}
			return true;
		}

		struct FirstInsideScope
		{
			FirstInsideScope() { s_bFirstInside = true; }
			~FirstInsideScope() { s_bFirstInside = false; }
		};
	}

	void FirstInvalidate()
	{
		if (s_iFirstOpen != 0)
			InterlockedIncrement64(&s_iFirstStamp);
	}

	void FirstEnterPlot()
	{
		// the key is fixed for the process, so every enter has its exit
		if (!VP64MtAi::KeyOn(VP64MtAi::ITEM_DANGER_FIRST_REACH))
			return;
		InterlockedIncrement(&s_iFirstWriting);
		FirstInvalidate();
	}

	void FirstExitPlot()
	{
		if (!VP64MtAi::KeyOn(VP64MtAi::ITEM_DANGER_FIRST_REACH))
			return;
		FirstInvalidate();
		InterlockedDecrement(&s_iFirstWriting);
	}

	bool FirstOpen()
	{
		return s_iFirstOpen != 0;
	}

	ReachablePlots FirstReach(const CvUnit* pUnit, int iFlags, const PlotIndexContainer& zoc)
	{
		// the frame and the book belong to the game core's thread and its path finder
		if (!gDLL->IsGameCoreThread())
			return VP64Danger::Search(pUnit, iFlags, zoc);
		if (s_bFirstInside || !gDLL->HasGameCoreLock())
		{
			s_bFirstBlocked = true;
			return VP64Danger::Search(pUnit, iFlags, zoc);
		}
		const FirstInsideScope kInside;
		const LONG64 iStamp = s_iFirstStamp;
		const u64 uKey = VP64Danger::UnitKey((int)pUnit->getOwner(), pUnit->GetID());
		if (!FirstStable(iStamp) || !FirstAccepts(pUnit, iFlags, zoc))
		{
			FirstForget(uKey);
			return VP64Danger::Search(pUnit, iFlags, zoc);
		}

		// the same search data GetAllPlotsInReachThisTurn builds (with an empty ZOC list), for the key (as VP64Danger::Reach)
		SPathFinderUserData data(pUnit, iFlags, 1);
		data.iMinMovesLeft = 0;
		if (pUnit->maxMoves() > -1)
			data.iStartMoves = pUnit->maxMoves();
		VP64Danger::Snap snap;
		VP64Danger::Snapshot(pUnit, data, snap);
		const int iTeam = (int)pUnit->getTeam();

		if (s_pFirstBook)
		{
			std::map<u64, FirstItem>::const_iterator it = s_pFirstBook->entries.find(uKey);
			if (it != s_pFirstBook->entries.end() && it->second.iStamp == iStamp && it->second.iTeam == iTeam &&
				it->second.snap.SameKey(snap) && it->second.snap.SameUnit(snap))
			{
				if (VP64MtAiC7a::Verify())
				{
					// stock's search too, compared entry by entry; stock's answer is used (the finder's history is stock's)
					const ReachablePlots kKept = it->second.rows;
					ReachablePlots kFresh = VP64Danger::Search(pUnit, iFlags, zoc);
					VP64MtAiC7a::Count(VP64MtAiC7a::SITE_DANGER_FIRST, VP64MtAiC7a::STAT_COMPARED);
					if (!FirstSame(kKept, kFresh))
						VP64MtAiC7a::Count(VP64MtAiC7a::SITE_DANGER_FIRST, VP64MtAiC7a::STAT_MISMATCHES);
					return kFresh;
				}
				VP64MtAiC7a::Count(VP64MtAiC7a::SITE_DANGER_FIRST, VP64MtAiC7a::STAT_TAKEN);
				return it->second.rows;
			}
			FirstForget(uKey);
		}

		// a miss: search, then keep the answer only if the search was one plain search with nothing changed during it
		const unsigned int uGenBefore = GC.GetPathFinder().GetCurrentGenerationID();
		ReachablePlots result = VP64Danger::Search(pUnit, iFlags, zoc);
		if (GC.GetPathFinder().GetCurrentGenerationID() != VP64Danger::NextGeneration(uGenBefore) || !FirstStable(iStamp) ||
			FirstJump())
			return result;
		FirstStore(uKey, snap, iTeam, iStamp, result);
		return result;
	}
#endif
}

namespace VP64MtAiC7a
{
	void DangerFirstBegin()
	{
#if defined(VP64_SPEED_DANGER)
		using namespace VP64MtAiC7aDanger;
		if (s_iFirstDepth++ > 0)
		{
			// a nested update: the outer frame keeps and uses nothing more
			s_bFirstBlocked = true;
			return;
		}
		s_bFirstBlocked = false;
		if (!FirstWindow() || !On(SITE_DANGER_FIRST))
			return;
		s_iFirstTurn = GC.getGame().getGameTurn();
		s_iFirstPlots = GC.getMap().numPlots();
		InterlockedExchange(&s_iFirstOpen, 1);
#endif
	}

	void DangerFirstEnd()
	{
#if defined(VP64_SPEED_DANGER)
		using namespace VP64MtAiC7aDanger;
		if (--s_iFirstDepth > 0)
			return;
		InterlockedExchange(&s_iFirstOpen, 0);
		delete s_pFirstBook;
		s_pFirstBook = NULL;
		s_bFirstBlocked = false;
#endif
	}
}
