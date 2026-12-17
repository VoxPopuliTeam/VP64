// VP64MtAiC7aSight.inl: item G18 of child C7a of the "VP64 Multithreaded AI" port (c5-64bit-patch ticket 5638),
// included at the end of CvTacticalAI.cpp inside `#if defined(VP64_MT_AI_C7A)`. What it does, where it came from and
// why it cannot change a game: VP64MtAiC7aSight.h.

namespace VP64MtAiC7aSight
{
	// ---------------------------------------------------------------------------------------------------------------
	// the kernel (the build's LabSightKernel.h): no game objects. Slots of one source: 0 = the source plot, 1 .. 6 =
	// ring 1 in the direction table's order (NE, E, SE, SW, W, NW), 7 + 2i = ring 2's corner in direction i,
	// 8 + 2i = ring 2's plot between directions i and i + 1 (mod 6).
	static const int HALF_BLOCKED = 0x01000000;	// ChangeKnownAdjacentSight's own constant
	struct Layout { int aiDelta[19]; };			// plot index offsets of the slots for a source row's parity
	struct Height { int iInner, iOuter; };		// seeThroughLevel(true), seeThroughLevel(false)
	struct Source { int iTile, iParity, iTeam, iAlly, iCenter; };	// iCenter = seeFromLevel(iTeam)
	struct Result { int aiLevel[19]; unsigned int uMask; };		// scratchpad values; bit = IncreaseKnownVisibilityCount

	// range 1 and the plot at least 2 from every edge of the grid: rings 1 and 2 exist, nothing wraps
	static inline bool Fits(int iX, int iY, int iWidth, int iHeight, int iRange)
	{
		return iRange == 1 && iWidth >= 8 && iHeight >= 8 && iX >= 2 && iX < iWidth - 2 && iY >= 2 && iY < iHeight - 2;
	}

	// hex-space (dx, dy) to a plot index offset for a source row of the given parity (odd-r offset rows: see
	// xToHexspaceX / hexspaceXToX); 2 + parity + dy >= 0, so C's division is a floor here
	static inline int Offset(int iWidth, int iParity, int iDX, int iDY)
	{
		return iDY * iWidth + iDX + (2 + iParity + iDY) / 2 - 1;
	}

	static Layout MakeLayout(int iWidth, int iParity)
	{
		static const int aiX[6] = { 0, 1, 1, 0, -1, -1 };	// CvGlobals' aiPlotDirectionX
		static const int aiY[6] = { 1, 0, -1, -1, 0, 1 };	// CvGlobals' aiPlotDirectionY
		Layout kLayout;
		kLayout.aiDelta[0] = 0;
		for (int i = 0; i < 6; i++)
		{
			const int j = (i + 1) % 6;
			kLayout.aiDelta[1 + i] = Offset(iWidth, iParity, aiX[i], aiY[i]);
			kLayout.aiDelta[7 + 2 * i] = Offset(iWidth, iParity, 2 * aiX[i], 2 * aiY[i]);
			kLayout.aiDelta[8 + 2 * i] = Offset(iWidth, iParity, aiX[i] + aiX[j], aiY[i] + aiY[j]);
		}
		return kLayout;
	}

	// a ring 2 plot (the extra ring: center test off, seeThroughLevel(false)) seen past inward levels a and b. A corner
	// has one inward plot on ring 1 (a == b); a plot between corners has two whose distances to the line from the source
	// are exactly equal, so stock takes its third branch (half blocked when a != b and the higher is above the plot).
	static inline int Outer(int a, int b, int iTerrain, bool& bVisible)
	{
		const int iLow = a < b ? a : b;
		const int iHigh = a < b ? b : a;
		bVisible = iLow < iTerrain;
		return (bVisible ? iTerrain : iLow) + ((a != b && iHigh > iTerrain) ? HALF_BLOCKED : 0);
	}

	static void Calculate(const Layout& kLayout, const Height* pHeights, const Source& kSource, Result& kOut)
	{
		const Height* pCenter = pHeights + kSource.iTile;
		kOut.aiLevel[0] = 0;
		kOut.uMask = 1u;
		// ring 1: the one inward plot is the source (scratchpad 0 from this call)
		for (int i = 1; i <= 6; i++)
		{
			const int v = pCenter[kLayout.aiDelta[i]].iInner;
			kOut.aiLevel[i] = v > 0 ? v : 0;
			if (v > 0 || kSource.iCenter >= 0)
				kOut.uMask |= 1u << i;
		}
		for (int i = 0; i < 6; i++)
		{
			const int iCorner = 7 + 2 * i;
			const int a = kOut.aiLevel[1 + i];
			const int b = kOut.aiLevel[1 + (i + 1) % 6];
			bool bVisible = false;
			kOut.aiLevel[iCorner] = Outer(a, a, pCenter[kLayout.aiDelta[iCorner]].iOuter, bVisible);
			if (bVisible)
				kOut.uMask |= 1u << iCorner;
			kOut.aiLevel[iCorner + 1] = Outer(a, b, pCenter[kLayout.aiDelta[iCorner + 1]].iOuter, bVisible);
			if (bVisible)
				kOut.uMask |= 1u << (iCorner + 1);
		}
	}

	// ChangeKnownAdjacentSight's visiting order after the source: ring 1 from NE clockwise, then one step NE from ring
	// 1's last plot (NW) to the plot between NW and NE (slot 18), then clockwise from ring 2's NE corner (slots 7 .. 17)
	static inline int SlotOfStep(int iStep)
	{
		return iStep < 7 ? iStep : (iStep == 7 ? 18 : iStep - 1);
	}

	// one synchronous batch (the build's LabSightBatch.h): job j computes sources [128 j, 128 j + 128) from the captured
	// arrays into their own result slots; the cut does not depend on the lane count
	struct Batch
	{
		const Layout* pLayouts;
		const Height* pHeights;
		const Source* pSources;
		Result* pResults;
		int iCount;
		enum { CHUNK = 128 };
		int Jobs() const { return iCount / CHUNK + (iCount % CHUNK != 0 ? 1 : 0); }
		static void Work(void* pContext, int iJob, int)
		{
			const Batch& kBatch = *static_cast<const Batch*>(pContext);
			const int iFirst = iJob * CHUNK;
			const int iEnd = kBatch.iCount - iFirst < CHUNK ? kBatch.iCount : iFirst + CHUNK;
			for (int k = iFirst; k < iEnd; k++)
			{
				const Source& kSource = kBatch.pSources[k];
				Calculate(kBatch.pLayouts[kSource.iParity], kBatch.pHeights, kSource, kBatch.pResults[k]);
			}
		}
	};

	// ---------------------------------------------------------------------------------------------------------------
	// the pass (the build's LabSightPass.h)
	struct PassData
	{
		const CvTacticalAI* pOwner;
		DWORD uThread;
		int iWidth, iHeight, iPlots;
		Layout akLayouts[2];
		std::vector<Height> vHeights;
		std::vector<Source> vSources;
		std::vector<Result> vResults;
		size_t uNext;
		bool bReady;
		PassData() : pOwner(NULL), uThread(0), iWidth(0), iHeight(0), iPlots(0), uNext(0), bReady(false) {}
	};

	// one pass at a time (UpdateVisibility does not nest); the arrays keep their capacity between passes
	static PassData s_kData;
	static PassData* s_pActive = NULL;

	// the build's thresholds; tests only: VP64_MT_AI_C7A_SIGHT_MIN = n (1 .. 1000000) sets all three to n, so that small
	// identity games take the pass and its executor batch too (the thresholds choose when to take it, never what it
	// answers)
	struct Thresholds
	{
		int iPlots, iSources, iThreaded;
		Thresholds() : iPlots(1024), iSources(1024), iThreaded(4096)
		{
			char szValue[16] = {};
			const DWORD n = GetEnvironmentVariableA("VP64_MT_AI_C7A_SIGHT_MIN", szValue, sizeof(szValue));
			if (n == 0 || n >= sizeof(szValue))
				return;
			const int iMin = atoi(szValue);
			if (iMin >= 1 && iMin <= 1000000)
				iPlots = iSources = iThreaded = iMin;
		}
	};
	static const Thresholds& Limits()
	{
		static const Thresholds s_kLimits;
		return s_kLimits;
	}

	// the inputs of every interior border source, in plot order (UpdateVisibility's order); false = no pass
	static bool Capture(PassData& d, TeamTypes eTeam, PlayerTypes ePlayer)
	{
		CvMap& kMap = GC.getMap();
		if (kMap.GetKnownVisibilityScratchpad().size() != (size_t)d.iPlots)
			return false;
		d.akLayouts[0] = MakeLayout(d.iWidth, 0);
		d.akLayouts[1] = MakeLayout(d.iWidth, 1);
		d.vHeights.resize(d.iPlots);
		d.vSources.clear();
		d.vSources.reserve(d.iPlots);
		for (int i = 0; i < d.iPlots; i++)
		{
			CvPlot* pPlot = kMap.plotByIndexUnchecked(i);
			if (pPlot->GetPlotIndex() != i || pPlot->getY() * d.iWidth + pPlot->getX() != i)
				return false;
			Height kHeight;
			kHeight.iInner = pPlot->seeThroughLevel(true);
			kHeight.iOuter = pPlot->seeThroughLevel(false);
			// a ring 1 value read back as half blocked: not the kernel's case
			if (kHeight.iInner >= HALF_BLOCKED)
				return false;
			d.vHeights[i] = kHeight;
			if (!pPlot->isRevealed(eTeam) || !Fits(pPlot->getX(), pPlot->getY(), d.iWidth, d.iHeight, 1))
				continue;
			// UpdateVisibilityFromBorders' own teams
			const TeamTypes eOwner = pPlot->getTeam();
			if (eOwner == NO_TEAM || eOwner == eTeam)
				continue;
			const PlayerTypes eAllyPlayer = GET_TEAM(eOwner).isMinorCiv() ? GET_PLAYER(pPlot->getOwner()).GetMinorCivAI()->GetAlly() : NO_PLAYER;
			TeamTypes eAlly = eAllyPlayer == NO_PLAYER ? NO_TEAM : GET_PLAYER(eAllyPlayer).getTeam();
			if (eAlly == eTeam)
				eAlly = NO_TEAM;
			Source kSource;
			kSource.iTile = i;
			kSource.iParity = pPlot->getY() & 1;
			kSource.iTeam = eOwner;
			kSource.iAlly = eAlly;
			kSource.iCenter = pPlot->seeFromLevel(eOwner);
			d.vSources.push_back(kSource);
		}
		const int iCount = (int)d.vSources.size();
		if (iCount < Limits().iSources)
			return false;
		d.vResults.resize(iCount);
		Batch kBatch;
		kBatch.pLayouts = d.akLayouts;
		kBatch.pHeights = &d.vHeights[0];
		kBatch.pSources = &d.vSources[0];
		kBatch.pResults = &d.vResults[0];
		kBatch.iCount = iCount;
		const int iJobs = kBatch.Jobs();
		if (iCount >= Limits().iThreaded)
		{
			VP64MtAi::Report kReport;
			const bool bDone = VP64MtAi::Run("sight_border", GC.getGame().getGameTurn(), ePlayer, iJobs, &kBatch, &Batch::Work,
				VP64MtAi::Lanes(), kReport);
			// all or nothing: a failed or incomplete batch leaves every border call to stock
			if (!bDone || !kReport.ok || kReport.completed != iJobs)
				return false;
		}
		else
		{
			for (int iJob = 0; iJob < iJobs; iJob++)
				Batch::Work(&kBatch, iJob, 0);
		}
		return true;
	}

	Pass::Pass(const CvTacticalAI* pOwner) : m_pData(NULL), m_bOpened(false)
	{
		if (!MOD_BALANCE_VP || s_pActive != NULL)
			return;
		if (!VP64MtAiC7a::On(VP64MtAiC7a::SITE_SIGHT_PASS))
			return;
		PassData& d = s_kData;
		d.pOwner = pOwner;
		d.uThread = GetCurrentThreadId();
		d.uNext = 0;
		d.bReady = false;
		s_pActive = &d;
		m_pData = &d;
	}

	Pass::~Pass()
	{
		if (!m_pData)
			return;
		PassData& d = *m_pData;
		// a pass that ended with captured sources left over (counted; every published source was exact)
		if (m_bOpened && d.bReady && d.uNext != d.vSources.size())
			VP64MtAiC7a::Count(VP64MtAiC7a::SITE_SIGHT_EXTRA, VP64MtAiC7a::STAT_TAKEN);
		d.bReady = false;
		d.pOwner = NULL;
		if (s_pActive == m_pData)
			s_pActive = NULL;
	}

	void Pass::Prepare(TeamTypes eTeam, PlayerTypes ePlayer)
	{
		if (!m_pData || m_bOpened || eTeam == NO_TEAM)
			return;
		m_bOpened = true;
		PassData& d = *m_pData;
		if (GD_INT_GET(PLOT_VISIBILITY_RANGE) != 1)
			return;
		CvMap& kMap = GC.getMap();
		d.iWidth = kMap.getGridWidth();
		d.iHeight = kMap.getGridHeight();
		d.iPlots = kMap.numPlots();
		if (d.iWidth < 8 || d.iHeight < 8 || d.iWidth * d.iHeight != d.iPlots)
			return;
		// cheap upper bounds first (the build's): no capture on sparse early turns
		if (kMap.getOwnedPlots() < Limits().iPlots || GET_TEAM(eTeam).GetNumRevealedPlots() < Limits().iPlots)
			return;
		bool bReady = false;
		try
		{
			bReady = Capture(d, eTeam, ePlayer);
		}
		catch (...)
		{
			bReady = false;
		}
		d.uNext = 0;
		d.bReady = bReady;
		if (bReady)
			VP64MtAiC7a::Count(VP64MtAiC7a::SITE_SIGHT_PASS, VP64MtAiC7a::STAT_TAKEN);
	}

	// verify mode: stock's call runs; its 19 scratchpad values and the 19 plots' known visibility counts are compared
	// with what the pass would have written and incremented
	static bool VerifyBorder(CvPlot* pPlot, TeamTypes eOwner, TeamTypes eAlly, int iRange, const Layout& kLayout, const Result& kResult)
	{
		CvMap& kMap = GC.getMap();
		const int iTile = pPlot->GetPlotIndex();
		uint8 aauExpected[19][MAX_TEAMS];
		for (int i = 0; i < 19; i++)
		{
			const uint8* pCounts = kMap.plotByIndexUnchecked(iTile + kLayout.aiDelta[i])->VP64MtAiC7aKnownCounts();
			memcpy(aauExpected[i], pCounts, MAX_TEAMS);
			if (kResult.uMask & (1u << i))
			{
				// IncreaseKnownVisibilityCount: saturating at 255, the ally only when there is one
				if (aauExpected[i][eOwner] < 255)
					aauExpected[i][eOwner]++;
				if (eAlly != NO_TEAM && aauExpected[i][eAlly] < 255)
					aauExpected[i][eAlly]++;
			}
		}
		pPlot->ChangeKnownAdjacentSight(eOwner, eAlly, iRange, NO_DIRECTION);
		const vector<int>& vScratch = kMap.GetKnownVisibilityScratchpad();
		bool bSame = true;
		for (int i = 0; i < 19; i++)
		{
			const int iLoop = iTile + kLayout.aiDelta[i];
			if (vScratch[iLoop] != kResult.aiLevel[i])
				bSame = false;
			if (memcmp(aauExpected[i], kMap.plotByIndexUnchecked(iLoop)->VP64MtAiC7aKnownCounts(), MAX_TEAMS) != 0)
				bSame = false;
		}
		VP64MtAiC7a::Count(VP64MtAiC7a::SITE_SIGHT_APPLY, VP64MtAiC7a::STAT_COMPARED);
		if (!bSame)
			VP64MtAiC7a::Count(VP64MtAiC7a::SITE_SIGHT_APPLY, VP64MtAiC7a::STAT_MISMATCHES);
		return true;
	}

	bool Border(const CvTacticalAI* pOwner, CvPlot* pPlot, TeamTypes eOwner, TeamTypes eAlly, int iRange)
	{
		PassData* pData = s_pActive;
		if (!pData || !pData->bReady || pData->pOwner != pOwner || pData->uThread != GetCurrentThreadId())
			return false;
		PassData& d = *pData;
		VP64MtAiC7a::Count(VP64MtAiC7a::SITE_SIGHT_APPLY, VP64MtAiC7a::STAT_CALLS);
		// an edge plot (not captured) or another range: stock
		if (!Fits(pPlot->getX(), pPlot->getY(), d.iWidth, d.iHeight, iRange))
			return false;
		const int iTile = pPlot->GetPlotIndex();
		// the live call must be the next captured source with the same teams and center level; otherwise stock's call
		// here and for the rest of the pass (every source published before was exact)
		if (d.uNext >= d.vSources.size())
		{
			d.bReady = false;
			VP64MtAiC7a::Count(VP64MtAiC7a::SITE_SIGHT_EXTRA, VP64MtAiC7a::STAT_CALLS);
			return false;
		}
		const Source& kSource = d.vSources[d.uNext];
		if (kSource.iTile != iTile || kSource.iTeam != (int)eOwner || kSource.iAlly != (int)eAlly
			|| kSource.iCenter != pPlot->seeFromLevel(eOwner))
		{
			d.bReady = false;
			VP64MtAiC7a::Count(VP64MtAiC7a::SITE_SIGHT_EXTRA, VP64MtAiC7a::STAT_CALLS);
			return false;
		}
		const Result& kResult = d.vResults[d.uNext];
		const Layout& kLayout = d.akLayouts[kSource.iParity];
		d.uNext++;

		if (VP64MtAiC7a::Verify())
			return VerifyBorder(pPlot, eOwner, eAlly, iRange, kLayout, kResult);

		// stock's writes and increments in stock's order: the source (increment, then 0), then the 18 plots (value,
		// then the increment where the mask says so)
		CvMap& kMap = GC.getMap();
		vector<int>& vScratch = kMap.GetKnownVisibilityScratchpad();
		pPlot->IncreaseKnownVisibilityCount(eOwner, eAlly);
		vScratch[iTile] = 0;
		for (int iStep = 1; iStep < 19; iStep++)
		{
			const int iSlot = SlotOfStep(iStep);
			const int iLoop = iTile + kLayout.aiDelta[iSlot];
			vScratch[iLoop] = kResult.aiLevel[iSlot];
			if (kResult.uMask & (1u << iSlot))
				kMap.plotByIndexUnchecked(iLoop)->IncreaseKnownVisibilityCount(eOwner, eAlly);
		}
		VP64MtAiC7a::Count(VP64MtAiC7a::SITE_SIGHT_APPLY, VP64MtAiC7a::STAT_TAKEN);
		return true;
	}
}
