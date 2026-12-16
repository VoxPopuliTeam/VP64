// VP64MtAiC7bReligion.inl: item G16 of child C7b of the "VP64 Multithreaded AI" port (c5-64bit-patch ticket 5639),
// included at the end of CvReligionClasses.cpp inside `#if defined(VP64_MT_AI_C7B)`. What it does, where it came from
// and why it cannot change a game: VP64MtAiC7bReligion.h.

// Would UpdateTradePathCache(eFirst) or UpdateTradePathCache(eSecond), called now on this thread, change anything?
// The build's CvGameTrade::LabPassivePending, with this fork's clear requests: UpdateTradePathCache first carries out
// a clear request this thread has not carried out yet (ClearTradePathsCacheIfRequested, whoever the player), then
// returns for a dead, barbarian or minor player and for a player whose paths were refreshed this turn.
bool CvGameTrade::VP64MtAiC7bPassivePending(PlayerTypes eFirst, PlayerTypes eSecond)
{
	const int iClearRequests = m_iTradePathsClearRequests;
	if ((CvGame::IsGameCoreUpdate() ? m_iTradePathsClearedCore : m_iTradePathsClearedUi) != iClearRequests)
		return true;

	const PlayerTypes aePlayers[2] = { eFirst, eSecond };
	for (int i = 0; i < 2; i++)
	{
		const CvPlayer& kPlayer = GET_PLAYER(aePlayers[i]);
		if (!kPlayer.isAlive() || kPlayer.isBarbarian() || kPlayer.isMinorCiv())
			continue;
		if (GetTradePathsCacheUpdateCounter(aePlayers[i]) != GC.getGame().getGameTurn())
			return true;
	}
	return false;
}

// verify mode: the state UpdateTradePathCache(eFirst / eSecond) changes (this thread's clear count, both players' turn
// of the last refresh)
void CvGameTrade::VP64MtAiC7bPassiveStamp(PlayerTypes eFirst, PlayerTypes eSecond, int aiStamp[3])
{
	aiStamp[0] = CvGame::IsGameCoreUpdate() ? m_iTradePathsClearedCore : m_iTradePathsClearedUi;
	aiStamp[1] = GetTradePathsCacheUpdateCounter(eFirst);
	aiStamp[2] = GetTradePathsCacheUpdateCounter(eSecond);
}

namespace VP64MtAiC7bReligion
{
	bool On()
	{
		return MOD_BALANCE_VP && VP64MtAiC7b::On(VP64MtAiC7b::SITE_RELIGION_PASSIVE);
	}

	bool PassiveSkip(CvGameReligions& kReligions, ReligionTypes eReligion, CvCity* pFromCity, CvCity* pToCity)
	{
		// GetAdjacentCityReligiousPressure gives pressure only from the source city's majority religion
		const ReligionTypes eMajority = pFromCity->GetCityReligions()->GetReligiousMajority();
		if (eMajority == eReligion)
			return false;

		// no trade path refresh or clear pending for either owner (IsCityConnectedToCity's HavePotentialTradePath calls)
		CvGameTrade* pTrade = GC.getGame().GetGameTrade();
		const PlayerTypes eFromPlayer = pFromCity->getOwner();
		const PlayerTypes eToPlayer = pToCity->getOwner();
		if (pTrade->VP64MtAiC7bPassivePending(eFromPlayer, eToPlayer))
			return false;

		// stock's first call of both functions, kept: it may fill GetReligion's index cache. The beliefs' own religion is
		// what GetSpreadDistanceModifier looks up again; only when that is the same slot is nothing else left to fill.
		const CvReligion* pReligion = kReligions.GetReligion(eReligion, eFromPlayer);
		if (!pReligion || pReligion->m_Beliefs.GetReligion() != eReligion)
			return false;

		if (!VP64MtAiC7b::Verify())
		{
			VP64MtAiC7b::Count(VP64MtAiC7b::SITE_RELIGION_PASSIVE, VP64MtAiC7b::STAT_TAKEN);
			return true;
		}

		// verify: stock's two calls as SpreadReligionToOneCity makes them; a mismatch is pressure, a trade route, a
		// changed majority of the source city or a trade path refresh. Stock's text then runs them again (the second
		// run finds the same state) and applies what they give.
		int aiBefore[3];
		int aiAfter[3];
		pTrade->VP64MtAiC7bPassiveStamp(eFromPlayer, eToPlayer, aiBefore);
		bool bConnectedWithTrade = false;
		int iRelativeDistancePercent = 0;
		int iNumTradeRoutes = 0;
		int iPressure = 0;
		if (kReligions.IsCityConnectedToCity(eReligion, pFromCity, pToCity, bConnectedWithTrade, iRelativeDistancePercent))
			iPressure = kReligions.GetAdjacentCityReligiousPressure(eReligion, pFromCity, pToCity, iNumTradeRoutes, true, false, bConnectedWithTrade, iRelativeDistancePercent);
		pTrade->VP64MtAiC7bPassiveStamp(eFromPlayer, eToPlayer, aiAfter);

		VP64MtAiC7b::Count(VP64MtAiC7b::SITE_RELIGION_PASSIVE, VP64MtAiC7b::STAT_COMPARED);
		if (iPressure != 0 || iNumTradeRoutes != 0 || pFromCity->GetCityReligions()->GetReligiousMajority() != eMajority ||
			aiBefore[0] != aiAfter[0] || aiBefore[1] != aiAfter[1] || aiBefore[2] != aiAfter[2])
			VP64MtAiC7b::Count(VP64MtAiC7b::SITE_RELIGION_PASSIVE, VP64MtAiC7b::STAT_MISMATCHES);
		return false;
	}
}
