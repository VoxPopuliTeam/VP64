// VP64MtAiC7aThreat.inl: G11 of child C7a (c5-64bit-patch ticket 5638), included at the end of CvDiplomacyAI.cpp inside
// `#if defined(VP64_MT_AI_C7A)`. What it does and why the answer is stock's: VP64MtAiC7aThreat.h.

namespace VP64MtAiC7aThreat
{
	// nothing is set up until Admit: with the key off the caller pays only for the stack space
	Roster::Roster() : m_iCount(0)
	{
	}

	bool Roster::Admit(const std::vector<PlayerTypes>& vEnemies)
	{
		if (vEnemies.empty() || vEnemies.size() > (size_t)MAX_PLAYERS + 1)
			return false;
		for (int i = 0; i < MAX_PLAYERS; i++)
			m_aiFirst[i] = -1;
		for (size_t i = 0; i < vEnemies.size(); i++)
		{
			const int iPlayer = (int)vEnemies[i];
			if (iPlayer < 0 || iPlayer >= MAX_PLAYERS)
				return false;
			// stock's map keeps the first index of a player listed twice (std::map::insert does not replace)
			if (m_aiFirst[iPlayer] < 0)
				m_aiFirst[iPlayer] = (short)i;
		}
		m_iCount = (int)vEnemies.size();
		return true;
	}

	void Roster::Clear()
	{
		for (int i = 0; i < m_iCount; i++)
		{
			m_aTotals[i].iLand = 0;
			m_aTotals[i].iSea = 0;
			m_aTotals[i].iOther = 0;
			m_aTotals[i].bGeneral = false;
			m_aTotals[i].bAdmiral = false;
		}
	}

	int Roster::Index(PlayerTypes ePlayer) const
	{
		return (ePlayer >= 0 && ePlayer < MAX_PLAYERS) ? m_aiFirst[ePlayer] : -1;
	}

	void Roster::NoteGeneral(PlayerTypes ePlayer)
	{
		const int i = Index(ePlayer);
		if (i >= 0)
			m_aTotals[i].bGeneral = true;
	}

	void Roster::NoteAdmiral(PlayerTypes ePlayer)
	{
		const int i = Index(ePlayer);
		if (i >= 0)
			m_aTotals[i].bAdmiral = true;
	}

	int Roster::EnemyPower() const
	{
		int iEnemyPower = 0;
		for (int i = 0; i < m_iCount; i++)
		{
			int iEnemyLandPower = m_aTotals[i].iLand;
			if (m_aTotals[i].bGeneral)
			{
				iEnemyLandPower *= 11;
				iEnemyLandPower /= 10;
			}
			iEnemyPower += iEnemyLandPower;
		}
		for (int i = 0; i < m_iCount; i++)
		{
			int iEnemySeaPower = m_aTotals[i].iSea;
			if (m_aTotals[i].bAdmiral)
			{
				iEnemySeaPower *= 11;
				iEnemySeaPower /= 10;
			}
			iEnemyPower += iEnemySeaPower;
		}
		for (int i = 0; i < m_iCount; i++)
			iEnemyPower += m_aTotals[i].iOther;
		return iEnemyPower;
	}

	// stock's CvCity::IsInDangerFromPlayers (CvCity.cpp), line for line, with the roster in place of the map and the
	// weighted vectors, and the ring plot of iterateRingPlots(plot(), i) for i < MAX_CITY_PLOTS computed from the city's
	// hex coordinates taken once
	bool InDanger(const CvCity& kCity, const std::vector<PlayerTypes>& vEnemies, Roster& kRoster)
	{
		if (vEnemies.empty())
			return false;

		//unit strength doesn't matter if the city is low on hitpoints
		if (kCity.isInDangerOfFalling(true))
			return true;

		//cannot use the tactical zone here, because it's not specific to a certain enemy
		//but we can use the danger plots to exclude some cities
		if (kCity.getDamageTakenThisTurn() == 0 && kCity.getDamageTakenLastTurn() == 0 && GET_PLAYER(kCity.getOwner()).GetPlotDanger(&kCity) == 0)
			return false;

		VP64MtAiC7a::Count(VP64MtAiC7a::SITE_THREAT_ROSTER, VP64MtAiC7a::STAT_TAKEN);
		const TeamTypes eCityTeam = kCity.getTeam();
		int iFriendlyLandPower = kCity.GetPower();
		int iFriendlySeaPower = 0;
		int iFriendlyOtherPower = 0;
		bool bFriendlyGeneralInTheVicinity = false;
		bool bFriendlyAdmiralInTheVicinity = false;
		kRoster.Clear();

		static_assert(RING0_PLOTS == 1 && RING4_PLOTS <= MAX_CITY_PLOTS, "the ring index must be one of the city plot table");
		const CvPlot* pCenter = kCity.plot();
		const bool bVerify = VP64MtAiC7a::Verify();
		const int iCenterY = pCenter ? pCenter->getY() : 0;
		const int iCenterHexX = pCenter ? xToHexspaceX(pCenter->getX(), iCenterY) : 0;
		const int* aiDX = GC.getCityPlotX();
		const int* aiDY = GC.getCityPlotY();
		CvMap& kMap = GC.getMap();
		for (int i = RING0_PLOTS; i < RING4_PLOTS; i++)
		{
			CvPlot* pPlot = NULL;
			if (pCenter)
			{
				const int iPlotY = iCenterY + aiDY[i];
				pPlot = kMap.plot(hexspaceXToX(iCenterHexX + aiDX[i], iPlotY), iPlotY);
			}
			if (bVerify)
			{
				CvPlot* pStock = iterateRingPlots(pCenter, i);
				VP64MtAiC7a::Count(VP64MtAiC7a::SITE_THREAT_RING, VP64MtAiC7a::STAT_COMPARED);
				if (pStock != pPlot)
				{
					VP64MtAiC7a::Count(VP64MtAiC7a::SITE_THREAT_RING, VP64MtAiC7a::STAT_MISMATCHES);
					pPlot = pStock;
				}
			}
			if (!pPlot)
				continue;

			for (int j = 0; j < pPlot->getNumUnits(); j++)
			{
				CvUnit* pUnit = pPlot->getUnitByIndex(j);
				if (pUnit->isDelayedDeath())
					continue;

				if (pUnit->IsCombatUnit() || pUnit->IsCanAttackRanged())
				{
					if (pUnit->getTeam() == eCityTeam)
					{
						DomainTypes eDomainType = pUnit->getDomainType();
						switch (eDomainType)
						{
						case DOMAIN_LAND:
							iFriendlyLandPower += pUnit->GetPower();
							break;
						case DOMAIN_SEA:
							iFriendlySeaPower += pUnit->GetPower();
							break;
						default:
							iFriendlyOtherPower += pUnit->GetPower();
						}
					}
					else
					{
						const int iIndex = kRoster.Index(pUnit->getOwner());
						if (iIndex >= 0)
						{
							DomainTypes eDomainType = pUnit->getDomainType();
							switch (eDomainType)
							{
							case DOMAIN_LAND:
								kRoster.AddLand(iIndex, pUnit->GetPower());
								break;
							case DOMAIN_SEA:
								kRoster.AddSea(iIndex, pUnit->GetPower());
								break;
							default:
								kRoster.AddOther(iIndex, pUnit->GetPower());
							}
						}
					}
				}
				else if (pUnit->canNuke())
				{
					// Is there a high chance of total interception?
					if (pUnit->GetNukeDamageLevel() == 1 && kCity.getNukeInterceptionChance() >= 75)
						continue;

					// Regardless of comparative unit power, a city is in danger if an enemy nuke is nearby.
					if (kRoster.Index(pUnit->getOwner()) >= 0)
						return true;
				}
				if (pUnit->GetGreatGeneralCount() > 0)
				{
					if (pUnit->getTeam() == eCityTeam)
						bFriendlyGeneralInTheVicinity = true;
					else
						kRoster.NoteGeneral(pUnit->getOwner());
				}
				if (pUnit->GetGreatAdmiralCount() > 0)
				{
					if (pUnit->getTeam() == eCityTeam)
						bFriendlyAdmiralInTheVicinity = true;
					else
						kRoster.NoteAdmiral(pUnit->getOwner());
				}
			}
		}

		// Tally up friendly power
		if (bFriendlyGeneralInTheVicinity)
		{
			iFriendlyLandPower *= 11;
			iFriendlyLandPower /= 10;
		}
		if (bFriendlyAdmiralInTheVicinity)
		{
			iFriendlySeaPower *= 11;
			iFriendlySeaPower /= 10;
		}
		int iFriendlyPower = iFriendlyLandPower + iFriendlySeaPower + iFriendlyOtherPower;

		// Final assessment
		return kRoster.EnemyPower() > iFriendlyPower;
	}
}
