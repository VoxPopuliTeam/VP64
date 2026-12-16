// VP64MtAiC7bDiplo.inl: item G13 of child C7b of the "VP64 Multithreaded AI" port (c5-64bit-patch ticket 5639), included
// at the end of CvDiplomacyAI.cpp inside `#if defined(VP64_MT_AI_C7B)`. What it does, where it came from and why it
// cannot change a game: VP64MtAiC7bDiplo.h.

namespace VP64MtAiC7bDiplo
{
	CoopWarTargets::CoopWarTargets(const CvDiplomacyAI& kDiplo, TeamTypes eTargetTeam, bool bDefensive, bool bReverseMode)
		: m_kDiplo(kDiplo)
		, m_eTargetTeam(eTargetTeam)
		, m_bDefensive(bDefensive)
		, m_bReverseMode(bReverseMode)
		, m_bCollected(false)
		, m_iCount(0)
	{
	}

	// Stock's per-player tests of the scan, in its order; the coop-war state each accepted player needs:
	//   normal mode:  a DP of their team: ONGOING (defensive) or ONGOING/PREPARING; else, if their team has a master:
	//                 the master's team >= PREPARING, a DP of the master the same as a DP of theirs.
	//                 Players of their own team are skipped.
	//   reverse mode: a DP of our team, our master's team or a DP of our master: ONGOING. No team is skipped.
	void CoopWarTargets::Collect()
	{
		m_bCollected = true;
		const TeamTypes eMasterTeam = GET_TEAM(m_eTargetTeam).GetMaster();
		const Match ePactMatch = (m_bReverseMode || m_bDefensive) ? MATCH_ONGOING : MATCH_ONGOING_OR_PREPARING;
		for (int iPlayerLoop = 0; iPlayerLoop < MAX_MAJOR_CIVS; iPlayerLoop++)
		{
			const PlayerTypes eLoopPlayer = (PlayerTypes) iPlayerLoop;
			const CvPlayer& kLoopPlayer = GET_PLAYER(eLoopPlayer);
			if (!kLoopPlayer.isAlive() || !kLoopPlayer.isMajorCiv() || kLoopPlayer.getNumCities() <= 0)
				continue;

			const TeamTypes eLoopTeam = kLoopPlayer.getTeam();
			if ((!m_bReverseMode && eLoopTeam == m_eTargetTeam) || !m_kDiplo.IsHasMet(eLoopPlayer))
				continue;

			if (GET_TEAM(eLoopTeam).IsHasDefensivePact(m_eTargetTeam))
			{
				m_aePlayer[m_iCount] = eLoopPlayer;
				m_aeMatch[m_iCount++] = ePactMatch;
			}
			else if (eMasterTeam != NO_TEAM)
			{
				if (eLoopTeam == eMasterTeam)
				{
					m_aePlayer[m_iCount] = eLoopPlayer;
					m_aeMatch[m_iCount++] = m_bReverseMode ? MATCH_ONGOING : MATCH_AT_LEAST_PREPARING;
				}
				else if (GET_TEAM(eLoopTeam).IsHasDefensivePact(eMasterTeam))
				{
					m_aePlayer[m_iCount] = eLoopPlayer;
					m_aeMatch[m_iCount++] = ePactMatch;
				}
			}
		}
	}

	bool CoopWarTargets::AnyMatch(const CvDiplomacyAI& kTeamDiplo, PlayerTypes eAlly)
	{
		if (!m_bCollected)
			Collect();

		if (!VP64MtAiC7b::Verify())
			VP64MtAiC7b::Count(VP64MtAiC7b::SITE_DIPLO_WAR_ALLIES, VP64MtAiC7b::STAT_TAKEN);

		for (int i = 0; i < m_iCount; i++)
		{
			const CoopWarStates eState = kTeamDiplo.GetCoopWarState(eAlly, m_aePlayer[i]);
			switch (m_aeMatch[i])
			{
			case MATCH_ONGOING:
				if (eState == COOP_WAR_STATE_ONGOING)
					return true;
				break;
			case MATCH_ONGOING_OR_PREPARING:
				if (eState == COOP_WAR_STATE_ONGOING || eState == COOP_WAR_STATE_PREPARING)
					return true;
				break;
			case MATCH_AT_LEAST_PREPARING:
				if (eState >= COOP_WAR_STATE_PREPARING)
					return true;
				break;
			}
		}
		return false;
	}

	// stock's text (SelectBestApproachTowardsMajorCiv): the vector, the stable sort, the first entry of the player
	static int StockRanking(const CvDiplomacyAI& kDiplo, const vector<PlayerTypes>& vValidPlayers, PlayerTypes ePlayer,
		CivApproachTypes eApproach)
	{
		CvWeightedVector<PlayerTypes> vePlayerApproachValues;
		for (std::vector<PlayerTypes>::const_iterator it = vValidPlayers.begin(); it != vValidPlayers.end(); ++it)
			vePlayerApproachValues.push_back(*it, kDiplo.GetPlayerStrategicApproachValue(*it, eApproach));

		vePlayerApproachValues.StableSortItems();

		for (int iPlayerRanking = 0; iPlayerRanking < vePlayerApproachValues.size(); iPlayerRanking++)
		{
			if ((PlayerTypes) vePlayerApproachValues.GetElement(iPlayerRanking) == ePlayer)
				return iPlayerRanking;
		}
		return -1;
	}

	// the build's LabDiplomaticRank::Count: a stable sort from highest to lowest puts before the player's first entry every
	// entry of a higher weight and every earlier entry of an equal weight (later entries of the player itself have its
	// weight and stay behind it)
	static int CountRanking(const CvDiplomacyAI& kDiplo, const vector<PlayerTypes>& vValidPlayers, PlayerTypes ePlayer,
		CivApproachTypes eApproach)
	{
		const std::vector<PlayerTypes>::const_iterator itFirst = std::find(vValidPlayers.begin(), vValidPlayers.end(), ePlayer);
		if (itFirst == vValidPlayers.end())
			return -1;

		const int iWeight = kDiplo.GetPlayerStrategicApproachValue(ePlayer, eApproach);
		ASSERT(iWeight >= 0); // CvWeightedVector::push_back's check
		int iRanking = 0;
		for (std::vector<PlayerTypes>::const_iterator it = vValidPlayers.begin(); it != itFirst; ++it)
		{
			const int iLoopWeight = kDiplo.GetPlayerStrategicApproachValue(*it, eApproach);
			ASSERT(iLoopWeight >= 0);
			if (iLoopWeight >= iWeight)
				iRanking++;
		}
		for (std::vector<PlayerTypes>::const_iterator it = itFirst + 1; it != vValidPlayers.end(); ++it)
		{
			const int iLoopWeight = kDiplo.GetPlayerStrategicApproachValue(*it, eApproach);
			ASSERT(iLoopWeight >= 0);
			if (iLoopWeight > iWeight)
				iRanking++;
		}
		return iRanking;
	}

	int ApproachRanking(const CvDiplomacyAI& kDiplo, const vector<PlayerTypes>& vValidPlayers, PlayerTypes ePlayer,
		CivApproachTypes eApproach, bool bOn)
	{
		if (!bOn)
			return StockRanking(kDiplo, vValidPlayers, ePlayer, eApproach);

		const int iCounted = CountRanking(kDiplo, vValidPlayers, ePlayer, eApproach);
		if (VP64MtAiC7b::Verify())
		{
			const int iStock = StockRanking(kDiplo, vValidPlayers, ePlayer, eApproach);
			VP64MtAiC7b::Count(VP64MtAiC7b::SITE_DIPLO_RANK, VP64MtAiC7b::STAT_COMPARED);
			if (iCounted != iStock)
				VP64MtAiC7b::Count(VP64MtAiC7b::SITE_DIPLO_RANK, VP64MtAiC7b::STAT_MISMATCHES);
			return iStock;
		}
		VP64MtAiC7b::Count(VP64MtAiC7b::SITE_DIPLO_RANK, VP64MtAiC7b::STAT_TAKEN);
		return iCounted;
	}
}
