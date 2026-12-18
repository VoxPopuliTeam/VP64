/*	-------------------------------------------------------------------------------------------------------
	© 1991-2012 Take-Two Interactive Software and its subsidiaries.  Developed by Firaxis Games.  
	Sid Meier's Civilization V, Civ, Civilization, 2K Games, Firaxis Games, Take-Two Interactive Software 
	and their respective logos are all trademarks of Take-Two interactive Software, Inc.  
	All other marks and trademarks are the property of their respective owners.  
	All rights reserved. 
	------------------------------------------------------------------------------------------------------- */
#include "CvGameCoreDLLPCH.h"
#include "CvDistanceMap.h"
#include "CvGameCoreUtils.h"
#if defined(VP64_MT_AI_C3)
// C3 of the multithreaded AI port (VP64MtAiC3.h): the two distance maps built in parallel
#include "VP64MtAiC3.h"
#endif
#line 11

// must be included after all other headers
#include "LintFree.h"

struct SCityTiebreak : public STiebreakGenerator
{
	//return 1 if B wins, -1 if A wins
	int operator()(int iPlotIndex, int iOwnerA, int iFeatureA, int iOwnerB, int iFeatureB) const
	{
		CvPlayer& kPlayerA = GET_PLAYER((PlayerTypes)iOwnerA);
		CvPlayer& kPlayerB = GET_PLAYER((PlayerTypes)iOwnerB);

		//first look at ownership
		CvPlot* pPlot = GC.getMap().plotByIndexUnchecked(iPlotIndex);
		if (pPlot->getOwner()==iOwnerA)
			return 1;
		if (pPlot->getOwner() == iOwnerB)
			return -1;

		//it can happen that there is no current city if the plot has never been updated because it's very remote
		CvCity* pA = kPlayerA.getCity(iFeatureA);
		CvCity* pB = kPlayerB.getCity(iFeatureB);
		if (!pA)
			return 1;
		else if (!pB)
			return -1;

		//finally look at the founding dates
		if (pA->getGameTurnFounded() < pB->getGameTurnFounded())
			return -1;
		if (pA->getGameTurnFounded() > pB->getGameTurnFounded())
			return 1;

		//still tied, don't care
		return 0;
	}
};

/// Constructor
CvDistanceMap::CvDistanceMap(void)
{
}

/// Destructor
CvDistanceMap::~CvDistanceMap(void)
{
}

void CvDistanceMap::Reset(int nPlots, unsigned short iDefaultDistance)
{
	m_vData = std::vector< SContent >(nPlots, SContent(iDefaultDistance));
}

void CvDistanceMap::ResetPlot(int iPlotIndex, unsigned short iDefaultDistance)
{
	if ((size_t)iPlotIndex < m_vData.size())
		m_vData[iPlotIndex] = SContent(iDefaultDistance);
}

//	-----------------------------------------------------------------------------------------------
int CvDistanceMap::GetClosestFeatureDistance(const CvPlot& plot)
{
	if ((size_t)plot.GetPlotIndex() < m_vData.size())
		return int( m_vData[ plot.GetPlotIndex() ].distance ); 

	return INT_MAX;
}

//	-----------------------------------------------------------------------------------------------
int CvDistanceMap::GetClosestFeatureID(const CvPlot& plot)
{
	if ((size_t)plot.GetPlotIndex() < m_vData.size())
		return m_vData[ plot.GetPlotIndex() ].feature;

	return -1;
}

//	-----------------------------------------------------------------------------------------------
PlayerTypes CvDistanceMap::GetClosestFeatureOwner(const CvPlot& plot)
{
	if ((size_t)plot.GetPlotIndex() < m_vData.size())
		if (m_vData[plot.GetPlotIndex()].owner != SContent::INVALID)
			return (PlayerTypes)m_vData[plot.GetPlotIndex()].owner;

	return NO_PLAYER;
}

//	-----------------------------------------------------------------------------------------------
bool CvDistanceMap::UpdateDistanceIfLower(int iPlotIndex, int iOwner, int iID, int iDistance, const STiebreakGenerator& tiebreak)
{
	if ((size_t)iPlotIndex < m_vData.size())
	{
		//direct update
		if (iDistance < m_vData[iPlotIndex].distance)
		{
			m_vData[iPlotIndex] = SContent(iDistance,iOwner,iID);
			return true;
		}
		else if (iDistance == m_vData[iPlotIndex].distance)
		{
			int result = tiebreak(iPlotIndex, m_vData[iPlotIndex].owner, m_vData[iPlotIndex].feature, iOwner, iID);
			if (result > 0)
			{
				m_vData[iPlotIndex] = SContent(iDistance,iOwner,iID);
				return true;
			}
		}
	}

	return false;
}

//	-----------------------------------------------------------------------------------------------
void CvDistanceMapWrapper::SetDirty()
{
	m_bDirty = true;
}

int CvDistanceMapWrapper::GetDistance(const CvPlot& plot, bool bAllMajorsOnly, PlayerTypes eSpecificPlayer)
{
	if (IsDirty())
		Update();

#ifdef VPDEBUG
	if (eSpecificPlayer!=NO_PLAYER && !majorPlayers.empty() && (size_t)eSpecificPlayer >= majorPlayers.size())
		OutputDebugString("warning: GetFeatureOwner called for invalid player\n");
#endif

	if (eSpecificPlayer!=NO_PLAYER && (size_t)eSpecificPlayer < majorPlayers.size())
		return majorPlayers[eSpecificPlayer].GetClosestFeatureDistance(plot);
	else if (bAllMajorsOnly)
		return allMajorPlayers.GetClosestFeatureDistance(plot);
	else
		return allPlayers.GetClosestFeatureDistance(plot);
}

int CvDistanceMapWrapper::GetFeatureId(const CvPlot& plot, bool bAllMajorsOnly, PlayerTypes eSpecificPlayer)
{
	if (IsDirty())
		Update();

#ifdef VPDEBUG
	if (eSpecificPlayer!=NO_PLAYER && !majorPlayers.empty() && (size_t)eSpecificPlayer >= majorPlayers.size())
		OutputDebugString("warning: GetFeatureOwner called for invalid player\n");
#endif

	if (eSpecificPlayer!=NO_PLAYER && (size_t)eSpecificPlayer < majorPlayers.size())
		return majorPlayers[eSpecificPlayer].GetClosestFeatureID(plot);
	else if (bAllMajorsOnly)
		return allMajorPlayers.GetClosestFeatureID(plot);
	else
		return allPlayers.GetClosestFeatureID(plot);
}

PlayerTypes CvDistanceMapWrapper::GetFeatureOwner(const CvPlot& plot, bool bAllMajorsOnly, PlayerTypes eSpecificPlayer)
{
	if (IsDirty())
		Update();

	if (eSpecificPlayer!=NO_PLAYER && (size_t)eSpecificPlayer < majorPlayers.size())
		return majorPlayers[eSpecificPlayer].GetClosestFeatureOwner(plot);
	else if (bAllMajorsOnly)
		return allMajorPlayers.GetClosestFeatureOwner(plot);
	else
		return allPlayers.GetClosestFeatureOwner(plot);
}

/// Updates the lookup table
void CvDistanceMapByPathLength::Update()
{
	int iMaxTurns = 36;
	int iVeryFar = iMaxTurns * 2;

	const CvMap& map = GC.getMap();
	int nPlots = map.numPlots();

	//default
	PathType ePathType = PT_ARMY_MIXED;
	if (m_domain == DOMAIN_LAND)
		ePathType = PT_ARMY_LAND;
	if (m_domain == DOMAIN_SEA)
		ePathType = PT_ARMY_WATER;

#if defined(VP64_MT_AI_C3)
	// C3 (VP64MtAiC3.h), key AiParallelDistance: every city's search below runs at once on the executor, and the rows
	// are applied here by stock's own calls in stock's order. Any doubt runs stock below from the start. The batch
	// object lives to the end of this function (verify mode compares stock's rows with it in the loop below).
	VP64MtAiC3::PathBatch kVP64Batch;
	if (kVP64Batch.Build(ePathType, iMaxTurns) && !kVP64Batch.Verifying())
	{
		allPlayers.Reset(nPlots, iVeryFar);
		allMajorPlayers.Reset(nPlots, iVeryFar);
		majorPlayers = vector<CvDistanceMap>(MAX_MAJOR_CIVS);
		bool bVP64Taken = true;
		for (int i = 0; i < MAX_PLAYERS && bVP64Taken; i++)
		{
			CvPlayer& thisPlayer = GET_PLAYER((PlayerTypes)i);
			if (!thisPlayer.isAlive())
				continue;

			if (thisPlayer.isMajorCiv())
				majorPlayers[i].Reset(nPlots, iVeryFar);

			int iCityIndex = 0;
			for(CvCity* pLoopCity = thisPlayer.firstCity(&iCityIndex); pLoopCity != NULL; pLoopCity = thisPlayer.nextCity(&iCityIndex))
			{
				const std::vector<VP64MtAiC3::PathRow>* pRows = kVP64Batch.Take(i, pLoopCity);
				if (!pRows)
				{
					bVP64Taken = false;
					break;
				}
				for (std::vector<VP64MtAiC3::PathRow>::const_iterator it = pRows->begin(); it != pRows->end(); ++it)
				{
					allPlayers.UpdateDistanceIfLower(it->iPlot, i, pLoopCity->GetID(), it->iSteps, SCityTiebreak());
					if (thisPlayer.isMajorCiv())
					{
						majorPlayers[i].UpdateDistanceIfLower(it->iPlot, i, pLoopCity->GetID(), it->iSteps, SCityTiebreak());
						allMajorPlayers.UpdateDistanceIfLower(it->iPlot, i, pLoopCity->GetID(), it->iSteps, SCityTiebreak());
					}
				}
			}
		}
		if (bVP64Taken && kVP64Batch.Finish())
		{
			m_bDirty = false;
			return;
		}
	}
#endif
#line 188
	allPlayers.Reset(nPlots, iVeryFar);
	allMajorPlayers.Reset(nPlots, iVeryFar);
	//initialize to empty
	majorPlayers = vector<CvDistanceMap>(MAX_MAJOR_CIVS);

	//in principle for all players but we filter later
	for (int i = 0; i < MAX_PLAYERS; i++) //include the barbarians!
	{
		CvPlayer& thisPlayer = GET_PLAYER((PlayerTypes)i);
		if (!thisPlayer.isAlive())
			continue;

		if (thisPlayer.isMajorCiv())
			majorPlayers[i].Reset(nPlots, iVeryFar);

		int iCityIndex = 0;
		for(CvCity* pLoopCity = thisPlayer.firstCity(&iCityIndex); pLoopCity != NULL; pLoopCity = thisPlayer.nextCity(&iCityIndex))
		{
			//do not set a player - that way we can traverse unrevealed plots and foreign territory
			SPathFinderUserData data(NO_PLAYER, ePathType, NO_PLAYER, iMaxTurns);
			ReachablePlots turnsFromCity = GC.GetStepFinder().GetPlotsInReach(pLoopCity->plot(), data);
#if defined(VP64_MT_AI_C3)
			kVP64Batch.Check(i, pLoopCity, turnsFromCity);
#endif
#line 209

			for (ReachablePlots::iterator it = turnsFromCity.begin(); it != turnsFromCity.end(); ++it)
			{
				allPlayers.UpdateDistanceIfLower(it->iPlotIndex, i, pLoopCity->GetID(), it->iPathLength, SCityTiebreak());
				if (thisPlayer.isMajorCiv())
				{
					majorPlayers[i].UpdateDistanceIfLower(it->iPlotIndex, i, pLoopCity->GetID(), it->iPathLength, SCityTiebreak());
					allMajorPlayers.UpdateDistanceIfLower(it->iPlotIndex, i, pLoopCity->GetID(), it->iPathLength, SCityTiebreak());
				}
			}
		}
	}

#if defined(VP64_MT_AI_C3)
	kVP64Batch.CheckEnd();
#endif
#line 222
	m_bDirty = false;
}

/// Updates the lookup table
void CvDistanceMapByPlots::Update()
{
	const CvMap& map = GC.getMap();
	int nPlots = map.numPlots();

#if defined(VP64_MT_AI_C3)
	// C3 (VP64MtAiC3.h), key AiParallelGeometry: the plots split into ranges on the executor, each plot's closest city by
	// stock's distance and tie rule. Verify mode keeps the batch's maps and compares them with stock's below.
	const bool bVP64Geometry = VP64MtAiC3::GeometryOn();
	const bool bVP64Verify = bVP64Geometry && VP64MtAiC3::Verify();
	CvDistanceMap kVP64All, kVP64Majors;
	vector<CvDistanceMap> vVP64Players;
	const bool bVP64Built = bVP64Geometry && VP64MtAiC3::BuildGeometry(kVP64All, kVP64Majors, vVP64Players);
	if (bVP64Built && !bVP64Verify)
	{
		allPlayers.VP64MtAiC3Swap(kVP64All);
		allMajorPlayers.VP64MtAiC3Swap(kVP64Majors);
		majorPlayers.swap(vVP64Players);
		VP64MtAiC3::Count(VP64MtAiC3::STAT_GEO_TAKEN);
		m_bDirty = false;
		return;
	}
#endif
#line 231
	allPlayers.Reset(nPlots, SHRT_MAX);
	allMajorPlayers.Reset(nPlots, SHRT_MAX);
	majorPlayers = vector<CvDistanceMap>(MAX_MAJOR_CIVS);

	// since we know there are very few cities compared to the number of plots,
	// we don't need to do the full distance transform
	for (int i = 0; i < MAX_PLAYERS; i++) //include the barbarians!
	{
		CvPlayer& thisPlayer = GET_PLAYER((PlayerTypes)i);
		if (!thisPlayer.isAlive())
			continue;

		if (i < MAX_MAJOR_CIVS)
			majorPlayers[i].Reset(nPlots, SHRT_MAX);

		// for each city
		int iCityIndex = 0;
		for (CvCity* pLoopCity = thisPlayer.firstCity(&iCityIndex); pLoopCity != NULL; pLoopCity = thisPlayer.nextCity(&iCityIndex))
		{
			CvPlot* pCityPlot = pLoopCity->plot();

			for (int iPlotIndex = 0; iPlotIndex < nPlots; iPlotIndex++)
			{
				CvPlot* pPlot = map.plotByIndexUnchecked(iPlotIndex);
				ASSERT(pPlot != NULL, "plotByIndexUnchecked returned null - invalid plot index");

				int iDistance = plotDistance(pCityPlot->getX(), pCityPlot->getY(), pPlot->getX(), pPlot->getY());

				allPlayers.UpdateDistanceIfLower(iPlotIndex, i, pLoopCity->GetID(), iDistance, SCityTiebreak());
				if (thisPlayer.isMajorCiv())
				{
					majorPlayers[i].UpdateDistanceIfLower(iPlotIndex, i, pLoopCity->GetID(), iDistance, SCityTiebreak());
					allMajorPlayers.UpdateDistanceIfLower(iPlotIndex, i, pLoopCity->GetID(), iDistance, SCityTiebreak());
				}
			}
		}
	}

#if defined(VP64_MT_AI_C3)
	if (bVP64Built && bVP64Verify)
	{
		bool bVP64Same = allPlayers.VP64MtAiC3Equal(kVP64All) && allMajorPlayers.VP64MtAiC3Equal(kVP64Majors) &&
			majorPlayers.size() == vVP64Players.size();
		for (size_t iVP64 = 0; bVP64Same && iVP64 < majorPlayers.size(); iVP64++)
			bVP64Same = majorPlayers[iVP64].VP64MtAiC3Equal(vVP64Players[iVP64]);
		VP64MtAiC3::Count(VP64MtAiC3::STAT_GEO_COMPARED);
		if (!bVP64Same)
			VP64MtAiC3::Count(VP64MtAiC3::STAT_GEO_MISMATCHES);
	}
#endif
#line 269
	m_bDirty = false;
}

/// The same as a full update, for one plot only. The owner of the plot decides between cities at the same distance (see SCityTiebreak).
/// Without this the map depends on when it was last updated, so a game which was loaded or joined has another one than the game which went on.
void CvDistanceMapByPlots::UpdatePlot(int iPlotIndex)
{
	// A full update is due anyway
	CvPlot* pPlot = GC.getMap().plotByIndex(iPlotIndex);
	if (IsDirty() || pPlot == NULL)
		return;

	allPlayers.ResetPlot(iPlotIndex, SHRT_MAX);
	allMajorPlayers.ResetPlot(iPlotIndex, SHRT_MAX);

	for (int i = 0; i < MAX_PLAYERS; i++) //include the barbarians!
	{
		CvPlayer& thisPlayer = GET_PLAYER((PlayerTypes)i);
		if (!thisPlayer.isAlive())
			continue;

		if (i < MAX_MAJOR_CIVS)
			majorPlayers[i].ResetPlot(iPlotIndex, SHRT_MAX);

		int iCityIndex = 0;
		for (CvCity* pLoopCity = thisPlayer.firstCity(&iCityIndex); pLoopCity != NULL; pLoopCity = thisPlayer.nextCity(&iCityIndex))
		{
			int iDistance = plotDistance(pLoopCity->getX(), pLoopCity->getY(), pPlot->getX(), pPlot->getY());

			allPlayers.UpdateDistanceIfLower(iPlotIndex, i, pLoopCity->GetID(), iDistance, SCityTiebreak());
			if (thisPlayer.isMajorCiv())
			{
				majorPlayers[i].UpdateDistanceIfLower(iPlotIndex, i, pLoopCity->GetID(), iDistance, SCityTiebreak());
				allMajorPlayers.UpdateDistanceIfLower(iPlotIndex, i, pLoopCity->GetID(), iDistance, SCityTiebreak());
			}
		}
	}
}

void CvDistanceMap::Dump(const char* filename)
{
	ofstream out(filename);
	if (out)
	{
		out << "#x,y,water,owner,id,distance\n"; 
		for (int i=0; i<GC.getMap().numPlots(); i++)
		{
			CvPlot* pPlot =  GC.getMap().plotByIndexUnchecked(i);
			out << pPlot->getX() << "," << pPlot->getY() << "," << (pPlot->isWater() ? 1 : 0) << "," 
				<< GetClosestFeatureOwner(*pPlot) << "," << GetClosestFeatureID(*pPlot) << ","  << GetClosestFeatureDistance(*pPlot) << "\n";
		}
	}
	out.close();

}
#if defined(VP64_MT_AI_C3)
// C3 of the multithreaded AI port (VP64MtAiC3.h)
void CvDistanceMap::VP64MtAiC3Assign(const std::vector<VP64MtAiC3::GeometryValue>& vValues)
{
	m_vData.clear();
	m_vData.reserve(vValues.size());
	for (size_t i = 0; i < vValues.size(); i++)
		m_vData.push_back(SContent((int)vValues[i].distance, (int)vValues[i].owner, vValues[i].feature));
}

bool CvDistanceMap::VP64MtAiC3Equal(const CvDistanceMap& kOther) const
{
	if (m_vData.size() != kOther.m_vData.size())
		return false;
	for (size_t i = 0; i < m_vData.size(); i++)
	{
		const SContent& a = m_vData[i];
		const SContent& b = kOther.m_vData[i];
		if (a.distance != b.distance || a.owner != b.owner || a.feature != b.feature)
			return false;
	}
	return true;
}
#endif
#line 288

