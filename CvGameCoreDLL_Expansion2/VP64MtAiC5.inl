// VP64MtAiC5.inl: child C5 of the "VP64 Multithreaded AI" port (c5-64bit-patch ticket 5636), included at the end of
// CvAStar.cpp inside `#if defined(VP64_MT_AI_C5)`. What it does, where it came from and why it is exact: VP64MtAiC5.h.

// ---------------------------------------------------------------------------------------------------------------------
// keys, guard, flood request, counters
namespace VP64MtAiC5
{
	static bool ReadSwitch(const char* szName)
	{
		char szValue[16] = {};
		const DWORD n = GetEnvironmentVariableA(szName, szValue, sizeof(szValue));
		if (n == 0 || n >= sizeof(szValue))
			return false;
		return strcmp(szValue, "1") == 0 || _stricmp(szValue, "on") == 0;
	}

	struct Keys
	{
		bool abOn[NUM_KEYS];
		Keys()
		{
			abOn[KEY_REACH_NO_INDEX] = ReadSwitch("VP64_AI_REACH_NO_INDEX");
			abOn[KEY_MIXED_FLOOD] = ReadSwitch("VP64_AI_MIXED_FLOOD");
		}
	};

	bool KeyOn(Key eKey)
	{
		static const Keys s_kKeys;
		return s_kKeys.abOn[eKey];
	}

	bool Guard()
	{
		return !MOD_CORE_DEBUGGING && CvGame::IsGameCoreUpdate() && !GC.getGame().isGameMultiPlayer();
	}

	static const void* s_pFloodRequest = NULL;

	void RequestFlood(const void* pFinder)
	{
		s_pFloodRequest = pFinder;
	}

	bool TakeFloodRequest(const void* pFinder)
	{
		if (s_pFloodRequest == NULL || s_pFloodRequest != pFinder)
			return false;
		s_pFloodRequest = NULL;
		return true;
	}

	// [site][0] stock, [site][1] without the index, [site][2] flood asked; floods run and refused by the finder's guard
	static long long s_aiReach[NUM_SITES][3] = {};
	static long long s_aiFlood[2] = {};

	// VP64_MT_AI_C5_DIR (tests only): the counters go to <dir>/VP64MtAiC5-<pid>.txt, rewritten at most once a second while
	// they change and at unload. The server ends with TerminateProcess, which runs no static destructor of the DLL, so
	// the unload write alone never happens there.
	struct ReportDir
	{
		char szPath[MAX_PATH + 64];
		ReportDir()
		{
			szPath[0] = 0;
			char szDir[MAX_PATH] = {};
			const DWORD n = GetEnvironmentVariableA("VP64_MT_AI_C5_DIR", szDir, sizeof(szDir));
			if (n == 0 || n >= sizeof(szDir))
				return;
			_snprintf_s(szPath, sizeof(szPath), _TRUNCATE, "%s\\VP64MtAiC5-%lu.txt", szDir, (unsigned long)GetCurrentProcessId());
		}
	};

	static const char* ReportPath()
	{
		static const ReportDir s_kDir;
		return s_kDir.szPath[0] ? s_kDir.szPath : NULL;
	}

	static void WriteReport()
	{
		const char* szPath = ReportPath();
		if (!szPath)
			return;
		FILE* pFile = NULL;
		if (fopen_s(&pFile, szPath, "w") != 0 || pFile == NULL)
			return;
		static const char* const aszSite[NUM_SITES] = { "tactical_reinforcement", "tactical_harass", "sim_moves", "sim_support", "explorer" };
		fprintf(pFile, "key AiReachNoIndex %d\nkey AiMixedFlood %d\n", KeyOn(KEY_REACH_NO_INDEX) ? 1 : 0, KeyOn(KEY_MIXED_FLOOD) ? 1 : 0);
#if defined(VP64_SPEED_P5) && !defined(VP64_SPEED_P5_VERIFY) && !defined(VP64_SPEED_P5_SPOIL) && !defined(VP64_SPEED_P5_SPOIL_EVERY)
		fprintf(pFile, "flood compiled 1\n");
#else
		fprintf(pFile, "flood compiled 0\n");
#endif
		for (int i = 0; i < NUM_SITES; i++)
			fprintf(pFile, "site %s stock %lld no_index %lld flood_asked %lld\n", aszSite[i], s_aiReach[i][0], s_aiReach[i][1], s_aiReach[i][2]);
		fprintf(pFile, "flood ran %lld refused %lld\n", s_aiFlood[0], s_aiFlood[1]);
		fclose(pFile);
	}

	static void MaybeWriteReport()
	{
		if (!ReportPath())
			return;
		static ULONGLONG s_uLast = 0;
		const ULONGLONG uNow = GetTickCount64();
		if (s_uLast != 0 && uNow - s_uLast < 1000)
			return;
		s_uLast = uNow;
		WriteReport();
	}

	void CountReach(Site eSite, bool bNoIndex, bool bFloodAsked)
	{
		if (!bNoIndex && !bFloodAsked)
			s_aiReach[eSite][0]++;
		if (bNoIndex)
			s_aiReach[eSite][1]++;
		if (bFloodAsked)
			s_aiReach[eSite][2]++;
		MaybeWriteReport();
	}

	void CountFlood(bool bRan)
	{
		s_aiFlood[bRan ? 0 : 1]++;
		MaybeWriteReport();
	}

	struct Report
	{
		~Report()
		{
			WriteReport();
		}
	};
	static Report s_kReport;
}

// ---------------------------------------------------------------------------------------------------------------------
// G7 and G8: CvPathFinder::GetPlotsInReach for a caller that only walks the result. With both keys off (or the guard
// refusing) it is the stock call. Otherwise the stock body below (the same statements as GetPlotsInReach), with the
// flood asked for at the two army mixed sites (G8) and createIndex left out (G7).
ReachablePlots CvPathFinder::VP64GetPlotsInReachForWalk(const CvPlot* pStartPlot, const SPathFinderUserData& data, int iSite)
{
	if (!pStartPlot)
		return ReachablePlots();

	return VP64GetPlotsInReachForWalk(pStartPlot->getX(), pStartPlot->getY(), data, iSite);
}

ReachablePlots CvPathFinder::VP64GetPlotsInReachForWalk(int iXstart, int iYstart, const SPathFinderUserData& data, int iSite)
{
	const VP64MtAiC5::Site eSite = (VP64MtAiC5::Site)iSite;
	const bool bGuard = (VP64MtAiC5::KeyOn(VP64MtAiC5::KEY_REACH_NO_INDEX) || VP64MtAiC5::KeyOn(VP64MtAiC5::KEY_MIXED_FLOOD)) &&
		VP64MtAiC5::Guard();
	const bool bNoIndex = bGuard && VP64MtAiC5::KeyOn(VP64MtAiC5::KEY_REACH_NO_INDEX);
	const bool bFlood = bGuard && VP64MtAiC5::KeyOn(VP64MtAiC5::KEY_MIXED_FLOOD) &&
		(eSite == VP64MtAiC5::SITE_TACTICAL_RECRUIT || eSite == VP64MtAiC5::SITE_TACTICAL_HARASS);
	VP64MtAiC5::CountReach(eSite, bNoIndex, bFlood);
	if (!bNoIndex && !bFlood)
		return GetPlotsInReach(iXstart, iYstart, data);

	//make sure we don't call this from dll and lua at the same time
	bool bHadLock = gDLL->HasGameCoreLock();
	if(!bHadLock)
		gDLL->GetGameCoreLock();

	if (!Configure(data))
	{
		if(!bHadLock)
			gDLL->ReleaseGameCoreLock();
		return ReachablePlots();
	}

	ReachablePlots plots;

	//there is no destination! the return value will always be false
	if (bFlood)
		VP64MtAiC5::RequestFlood(static_cast<const CvAStar*>(this));
	CvAStar::FindPathWithCurrentConfiguration(iXstart, iYstart, -1, -1);
	VP64MtAiC5::TakeFloodRequest(static_cast<const CvAStar*>(this)); // not taken when the search did not start

	//iterate all previously touched nodes
	for (std::vector<CvAStarNode*>::const_iterator it=m_closedNodes.begin(); it!=m_closedNodes.end(); ++it)
	{
		CvAStarNode* temp = *it;

		bool bValid = true;

		if (temp->m_iTurns > data.iMaxTurns)
			bValid = false;
		else if (temp->m_iTurns == data.iMaxTurns && temp->m_iMoves < data.iMinMovesLeft)
			bValid = false;

		//need to check this here, during pathfinding we don't know that we're not just moving through
		//this is practially a PathDestValid check after the fact. also compare the PathCost turn end checks.
		bValid = bValid && CanEndTurnAtNode(temp);

		if (bValid)
		{
			int iNormalizedDistanceRaw = (temp->m_iKnownCost*SPath::getNormalizedDistanceBase()) / m_iBasicPlotCost + 1;
			plots.insertNoIndex( SMovePlot(GC.getMap().plotNum(temp->m_iX, temp->m_iY),temp->m_iTurns,temp->m_iMoves,iNormalizedDistanceRaw) );
		}
	}

	if(!bHadLock)
		gDLL->ReleaseGameCoreLock();

	if (!bNoIndex)
		plots.createIndex();
	return plots;
}

#if defined(VP64_SPEED_P5) && !defined(VP64_SPEED_P5_VERIFY) && !defined(VP64_SPEED_P5_SPOIL) && !defined(VP64_SPEED_P5_SPOIL_EVERY)
// ---------------------------------------------------------------------------------------------------------------------
// G8: may this search run the flood? The search the two tactical sites start: the step finder, PT_ARMY_MIXED through
// P5's memo callbacks, no destination, no callbacks besides cost and validity, the search data the army constructor
// gives, positive step costs (P5's PF14 scales: at least PATH_BASE_COST * 54 / 100) and no heuristic (total = known).
bool CvAStar::VP64MtAiFloodGuard() const
{
	const CvAStar* pStepFinder = &GC.GetStepFinder();
	return this == pStepFinder && !g_bPathFinderLogging && gDLL->HasGameCoreLock() && giKnownCostWeight == 1 &&
		m_iXdest == -1 && m_iYdest == -1 && !udDestValid && !udInitializeFunc && !udUninitializeFunc && !udGetExtraChildrenFunc &&
		udValid == VP64P5ArmyStepValidMixed && udCost == VP64P5ArmyStepCost && m_iBasicPlotCost == PATH_BASE_COST &&
		m_sData.ePath == PT_ARMY_MIXED && m_sData.eRoute == NO_ROUTE && m_sData.eBuild == NO_BUILD &&
		m_sData.eRoutePurpose == NO_ROUTE_PURPOSE && !m_sData.bUseRivers && m_sData.iUnitID == 0 && m_sData.iStartMoves == 0 &&
		m_sData.iMinMovesLeft == 0 && m_sData.iFlags == 0 && m_sData.plotsToIgnoreForZOC.empty() &&
		m_sData.iMaxNormalizedDistance == INT_MAX && m_sData.iMaxTurns > 0 && m_sData.iMaxTurns <= 65535;
}

// G8: the search loop of FindPathWithCurrentConfiguration for that search, called after the start node is on the open
// list. Adapted from the build's LabMixedFlood (its first queue mode: the finder's own open list). Each step names the
// stock statement it stands for; the counters (rounds, tested, processed) move as in stock.
void CvAStar::VP64MtAiMixedFlood()
{
	const bool bWildcard = m_sData.ePlayer == NO_PLAYER;
	const int iLimit = m_sData.iMaxTurns;
	const unsigned int uGen = GetCurrentGenerationID();
	const CvAStarNode* pOrigin = GetNode(m_iXstart, m_iYstart);
	while (true)
	{
		// the stock loop: a round, the best open node; no destination, so no destination test and no destination hit
		m_iRounds++;
		m_pBest = GetBest();
		CvAStarNode* node = m_pBest;
		if (node == NULL)
			return;

		// CreateChildren counts every neighbour as tested. LinkChild's first test refuses every child of a node at the
		// turn limit (a step finder's m_iMoves is always 0), so nothing is linked there; the skipped validity calls
		// only fill P5's per-plot validity memo (PF14), and a step finder adds no stop node
		if (node->m_iTurns + 1 >= iLimit)
		{
			for (int i = 0; i < NUM_DIRECTION_TYPES; i++)
				if (node->m_apNeighbors[i])
					m_iTestedNodes++;
			continue;
		}

		const int iBase = node->m_iKnownCost;
		const int iBound = iBase + (PATH_BASE_COST * 54) / 100;
		for (int i = 0; i < NUM_DIRECTION_TYPES; i++)
		{
			CvAStarNode* check = node->m_apNeighbors[i];
			if (!check)
				continue;
			m_iTestedNodes++;

			// P5's PF13, as in CreateChildren (this also drops every closed node and this node's parent: with positive
			// step costs and no heuristic a closed node's known cost is at most this node's)
			const int iKnown = check->m_iKnownCost;
			if (iKnown > 0 && iKnown <= iBound)
				continue;

			// the start node has known cost 0, which the shortcuts below do not cover: the stock steps
			if (check == pOrigin)
			{
				if (udFunc(udValid, node, check, m_sData) && LinkChild(node, check) == NS_VALID)
					m_iProcessedNodes++;
				continue;
			}

			// a child with a known cost and both cost memos filled in this search: its cost first (a memo read, no
			// other effect); LinkChild would return NS_OBSOLETE whatever the validity answer
			int iCost = 0;
			if (iKnown > 0 && VP64P5Memo(check).uCostGen == uGen && VP64P5Memo(node).uCostGen == uGen)
			{
				iCost = iBase + VP64P5ArmyStepCost(node, check, m_sData, this);
				if (iCost >= iKnown)
					continue;
			}

			// the validity test (ArmyStepValidMixed answers TRUE for a wildcard search before reading anything)
			if (!bWildcard && !udFunc(udValid, node, check, m_sData))
				continue;

			// LinkChild: the step cost (never negative here), the cumulative cost, NS_OBSOLETE
			if (iCost == 0)
			{
				iCost = iBase + VP64P5ArmyStepCost(node, check, m_sData, this);
				if (iKnown > 0 && iCost >= iKnown)
					continue;
			}

			// LinkChild: the child is appended to this node's children (each node is expanded once, so its children are
			// contiguous), then the step finder's NodeAddedToPath (no destination: no heuristic, total = known; moves 0;
			// one more turn) with AddToOpen for a new node, or UpdateOpenNode for an open one
			if (node->m_iNumChildren == 0)
				node->m_iFirstChild = static_cast<unsigned int>(m_childNodes.size());
			m_childNodes.push_back(check);
			node->m_iNumChildren++;
			m_iProcessedNodes++;

			check->m_pParent = node;
			check->m_iKnownCost = iCost;
			check->m_iTotalCost = iCost;
			check->m_iMoves = 0;
			check->m_iTurns = node->m_iTurns + 1;
			if (check->m_bIsOpen)
				UpdateOpenNode(check);
			else
				AddToOpen(check);
		}
	}
}
#endif
