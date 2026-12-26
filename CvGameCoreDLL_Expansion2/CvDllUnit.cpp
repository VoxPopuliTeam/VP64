/*	-------------------------------------------------------------------------------------------------------
	© 1991-2012 Take-Two Interactive Software and its subsidiaries.  Developed by Firaxis Games.  
	Sid Meier's Civilization V, Civ, Civilization, 2K Games, Firaxis Games, Take-Two Interactive Software 
	and their respective logos are all trademarks of Take-Two interactive Software, Inc.  
	All other marks and trademarks are the property of their respective owners.  
	All rights reserved. 
	------------------------------------------------------------------------------------------------------- */
#include "CvGameCoreDLLPCH.h"
#include "CvDllUnit.h"
#include "CvDllContext.h"
#include "CvDllMissionData.h"
#include "CvDllPlot.h"
#include "CvDllUnitInfo.h"

CvDllUnit::CvDllUnit(CvUnit* pUnit)
	: m_uiRefCount(1)
	, m_pUnit(pUnit)
{
	ASSERT(pUnit != NULL, "SHOULD NOT HAPPEN");
}
//------------------------------------------------------------------------------
CvDllUnit::~CvDllUnit()
{
}
//------------------------------------------------------------------------------
void* CvDllUnit::QueryInterface(GUID guidInterface)
{
	if(	guidInterface == ICvUnknown::GetInterfaceId()	||
	    guidInterface == ICvUnit1::GetInterfaceId()		||
		guidInterface == ICvUnit2::GetInterfaceId())
	{
		IncrementReference();
		return this;
	}

	return NULL;
}
//------------------------------------------------------------------------------
unsigned int CvDllUnit::IncrementReference()
{
	++m_uiRefCount;
	return m_uiRefCount;
}
//------------------------------------------------------------------------------
unsigned int CvDllUnit::DecrementReference()
{
	if(m_uiRefCount == 1)
	{
		delete this;
		return 0;
	}
	else
	{
		--m_uiRefCount;
		return m_uiRefCount;
	}
}
//------------------------------------------------------------------------------
unsigned int CvDllUnit::GetReferenceCount() const
{
	return m_uiRefCount;
}
//------------------------------------------------------------------------------
void CvDllUnit::Destroy()
{
	DecrementReference();
}
//------------------------------------------------------------------------------
void CvDllUnit::operator delete(void* p)
{
	CvDllGameContext::Free(p);
}
//------------------------------------------------------------------------------
void* CvDllUnit::operator new(size_t bytes)
{
	return CvDllGameContext::Allocate(bytes);
}
//------------------------------------------------------------------------------
CvUnit* CvDllUnit::GetInstance()
{
	return m_pUnit;
}
//------------------------------------------------------------------------------
int CvDllUnit::GetID() const
{
	return m_pUnit->GetID();
}
//------------------------------------------------------------------------------
PlayerTypes CvDllUnit::GetOwner() const
{
	return m_pUnit->getOwner();
}
//------------------------------------------------------------------------------
int CvDllUnit::GetDamage() const
{
	return m_pUnit->getDamage();
}
//------------------------------------------------------------------------------
int CvDllUnit::GetMoves() const
{
	return m_pUnit->getMoves();
}
//------------------------------------------------------------------------------
bool CvDllUnit::IsSelected() const
{
	return m_pUnit->IsSelected();
}
//------------------------------------------------------------------------------
int CvDllUnit::GetMaxHitPoints() const
{
	return m_pUnit->GetMaxHitPoints();
}
//------------------------------------------------------------------------------
CivilizationTypes CvDllUnit::GetCivilizationType() const
{
	return m_pUnit->getCivilizationType();
}
//------------------------------------------------------------------------------
TeamTypes CvDllUnit::GetTeam() const
{
	return m_pUnit->getTeam();
}
//------------------------------------------------------------------------------
DomainTypes CvDllUnit::GetDomainType() const
{
	return m_pUnit->getDomainType();
}
//------------------------------------------------------------------------------
bool CvDllUnit::IsCombatUnit() const
{
	return m_pUnit->IsCombatUnit();
}
//------------------------------------------------------------------------------
bool CvDllUnit::IsBarbarian() const
{
	return m_pUnit->isBarbarian();
}
//------------------------------------------------------------------------------
bool CvDllUnit::IsHoveringUnit() const
{
	return m_pUnit->IsHoveringUnit();
}
//------------------------------------------------------------------------------
bool CvDllUnit::IsInvisible(TeamTypes eTeam, bool bDebug) const
{
	return m_pUnit->isInvisible(eTeam, bDebug);
}
//------------------------------------------------------------------------------
bool CvDllUnit::CanMoveImpassable() const
{
	return m_pUnit->canMoveImpassable();
}
//------------------------------------------------------------------------------
DirectionTypes CvDllUnit::GetFacingDirection(bool checkLineOfSightProperty) const
{
#if defined(VP64_HIDDEN_EMBARK)
	if (checkLineOfSightProperty)
		return m_pUnit->getFacingDirection(true);
	return (DirectionTypes)VP64HiddenEmbark::VisualFacing(m_pUnit, m_pUnit->getFacingDirection(false));
#else
	return m_pUnit->getFacingDirection(checkLineOfSightProperty);
#endif
}
//------------------------------------------------------------------------------
ICvPlot1* CvDllUnit::GetPlot() const
{
	CvPlot* pkPlot = m_pUnit->plot();
	return (NULL != pkPlot)? new CvDllPlot(pkPlot) : NULL;
}
//------------------------------------------------------------------------------
ICvUnitInfo1* DLLCALL CvDllUnit::GetUnitInfo() const
{
	return new CvDllUnitInfo(&m_pUnit->getUnitInfo());
}
//------------------------------------------------------------------------------
bool CvDllUnit::IsEmbarked() const
{
	return m_pUnit->isEmbarked();
}
//------------------------------------------------------------------------------
bool CvDllUnit::IsGarrisoned() const
{
	return m_pUnit->IsGarrisoned();
}
//------------------------------------------------------------------------------
ICvMissionData1* CvDllUnit::GetHeadMissionData() const
{
	const MissionData* pData = m_pUnit->GetHeadMissionData();
	return (NULL != pData)? new CvDllMissionData(pData) : NULL;
}
//------------------------------------------------------------------------------
UnitCombatTypes CvDllUnit::GetUnitCombatType()
{
	return m_pUnit->getUnitCombatType();
}
//------------------------------------------------------------------------------
int CvDllUnit::GetX() const
{
	return m_pUnit->getX();
}
//------------------------------------------------------------------------------
int CvDllUnit::GetY() const
{
	return m_pUnit->getY();
}
//------------------------------------------------------------------------------
void CvDllUnit::GetPosition(int& iX, int& iY) const
{
	iX = m_pUnit->getX();
	iY = m_pUnit->getY();
}
//------------------------------------------------------------------------------
bool CvDllUnit::CanSwapWithUnitHere(ICvPlot1* pPlot) const
{
	CvPlot* pkPlot = (NULL != pPlot)? static_cast<CvDllPlot*>(pPlot)->GetInstance() : NULL;
	ASSERT(pkPlot != NULL);
	if(pkPlot != NULL)
		return m_pUnit->CanSwapWithUnitHere(*pkPlot);
	else
		return false;
}
//------------------------------------------------------------------------------
bool CvDllUnit::CanEmbarkOnto(ICvPlot1* pOriginPlot, ICvPlot1* pTargetPlot, bool bOverrideEmbarkedCheck) const
{
	CvPlot* pkOriginPlot = (NULL != pOriginPlot)? static_cast<CvDllPlot*>(pOriginPlot)->GetInstance() : NULL;
	CvPlot* pkTargetPlot = (NULL != pTargetPlot)? static_cast<CvDllPlot*>(pTargetPlot)->GetInstance() : NULL;
	ASSERT(pkOriginPlot != NULL);
	ASSERT(pkTargetPlot != NULL);

	if(pkOriginPlot != NULL && pkTargetPlot != NULL)
		return m_pUnit->canEmbarkOnto(*pkOriginPlot, *pkTargetPlot, bOverrideEmbarkedCheck);
	else
		return false;
}
//------------------------------------------------------------------------------
bool CvDllUnit::CanDisembarkOnto(ICvPlot1* pOriginPlot, ICvPlot1* pTargetPlot, bool bOverrideEmbarkedCheck) const
{
	CvPlot* pkOriginPlot = (NULL != pOriginPlot)? static_cast<CvDllPlot*>(pOriginPlot)->GetInstance() : NULL;
	CvPlot* pkTargetPlot = (NULL != pTargetPlot)? static_cast<CvDllPlot*>(pTargetPlot)->GetInstance() : NULL;
	ASSERT(pkOriginPlot != NULL);
	ASSERT(pkTargetPlot != NULL);
	if(pkOriginPlot != NULL && pkTargetPlot != NULL)
		return m_pUnit->canDisembarkOnto(*pkOriginPlot, *pkTargetPlot, bOverrideEmbarkedCheck);
	else
		return false;
}
//------------------------------------------------------------------------------
bool CvDllUnit::IsFirstTimeSelected() const
{
	return m_pUnit->IsFirstTimeSelected();
}
//------------------------------------------------------------------------------
UnitTypes CvDllUnit::GetUnitType() const
{
	return m_pUnit->getUnitType();
}
//------------------------------------------------------------------------------
bool CvDllUnit::IsDelayedDeathExported() const
{
	return m_pUnit->isDelayedDeathExported();
}
//------------------------------------------------------------------------------
bool CvDllUnit::IsBusy() const
{
	return m_pUnit->IsBusy();
}
//------------------------------------------------------------------------------
void CvDllUnit::SetupGraphical()
{
	m_pUnit->setupGraphical();
}
//------------------------------------------------------------------------------
CvString CvDllUnit::GetName() const
{
	return m_pUnit->getName();
}
//------------------------------------------------------------------------------
void CvDllUnit::DoCommand(CommandTypes eCommand, int iData1, int iData2)
{
	m_pUnit->doCommand(eCommand, iData1, iData2);
}
//------------------------------------------------------------------------------
bool CvDllUnit::CanDoInterfaceMode(InterfaceModeTypes eInterfaceMode, bool bTestVisibility)
{
	return m_pUnit->CanDoInterfaceMode(eInterfaceMode, bTestVisibility);
}
//------------------------------------------------------------------------------
IDInfo CvDllUnit::GetIDInfo() const
{
	return m_pUnit->GetIDInfo();
}
//------------------------------------------------------------------------------
int CvDllUnit::MovesLeft() const
{
	return m_pUnit->movesLeft();
}
//------------------------------------------------------------------------------
bool CvDllUnit::CanMoveInto(ICvPlot1* pPlot, byte bMoveFlags) const
{
	CvPlot* pkPlot = (NULL != pPlot)? static_cast<CvDllPlot*>(pPlot)->GetInstance() : NULL;
	if(pkPlot != NULL)
		return m_pUnit->canMoveInto(*pkPlot, bMoveFlags);
	else
		return false;
}
//------------------------------------------------------------------------------
TeamTypes CvDllUnit::GetDeclareWarMove(ICvPlot1* pPlot) const
{
	CvPlot* pkPlot = (NULL != pPlot)? static_cast<CvDllPlot*>(pPlot)->GetInstance() : NULL;
	if(pkPlot != NULL)
		return m_pUnit->GetDeclareWarMove(*pkPlot);
	else
		return NO_TEAM;
}
//------------------------------------------------------------------------------
bool CvDllUnit::ReadyToSelect() const
{
	return m_pUnit->ReadyToSelect();
}
//------------------------------------------------------------------------------
bool CvDllUnit::CanFound() const
{
	return m_pUnit->isFound();
}
//------------------------------------------------------------------------------
bool CvDllUnit::CanWork() const
{
	return m_pUnit->IsWork();
}
//------------------------------------------------------------------------------
bool CvDllUnit::IsTrade() const
{
	return m_pUnit->isTrade();
}
//------------------------------------------------------------------------------
FAutoArchive& CvDllUnit::GetSyncArchive()
{
	return m_pUnit->getSyncArchive();
}

#if defined(VP_OUT_OF_PROCESS)
//------------------------------------------------------------------------------
// The sight of a unit whose variables a received sync check writes (CvOutOfProcessInterface.h says how the host
// calls it). The state: valid, x, y, team, range, see invisible, facing, spare.
#include "CvOutOfProcessInterface.h"
static void RecordUnitSight(const CvUnit& kUnit, int* piState)
{
	const CvPlot* pPlot = kUnit.plot();
	const bool bSees = pPlot != NULL && kUnit.canChangeVisibility();
	piState[0] = bSees ? 1 : 0;
	piState[1] = bSees ? pPlot->getX() : -1;
	piState[2] = bSees ? pPlot->getY() : -1;
	piState[3] = bSees ? (int)kUnit.getTeam() : (int)NO_TEAM;
	piState[4] = bSees ? kUnit.visibilityRange() : 0;
	piState[5] = bSees ? (int)kUnit.getSeeInvisibleType() : (int)NO_INVISIBLE;
	piState[6] = bSees ? (int)kUnit.getFacingDirection(true) : (int)NO_DIRECTION;
	piState[7] = 0;
}

struct SightPlotBefore
{
	CvPlot* pPlot;
	TeamTypes eTeam;
	int iCount;
	int iMax;
};

// Every plot within iRange of (iX, iY) not yet in the list for eTeam, with its raw count and this turn's maximum
static void RecordSightPlots(int iX, int iY, int iRange, TeamTypes eTeam, std::vector<SightPlotBefore>& aOut)
{
	if (eTeam < 0 || eTeam >= MAX_TEAMS)
		return;
	const size_t nFirst = aOut.size();
	for (int iDX = -iRange; iDX <= iRange; iDX++)
	{
		for (int iDY = -iRange; iDY <= iRange; iDY++)
		{
			CvPlot* pPlot = plotXYWithRangeCheck(iX, iY, iDX, iDY, iRange);
			if (pPlot == NULL)
				continue;
			bool bListed = false;
			for (size_t i = 0; i < nFirst && !bListed; i++)
				bListed = aOut[i].pPlot == pPlot && aOut[i].eTeam == eTeam;
			if (bListed)
				continue;
			SightPlotBefore k = {pPlot, eTeam, pPlot->VP64RawVisibilityCount(eTeam), pPlot->VP64RawVisibilityCountThisTurnMax(eTeam)};
			aOut.push_back(k);
		}
	}
}

extern "C" __declspec(dllexport) int DllSyncUnitSight(ICvUnit1* pUnit, int iStep, int* piState, int iStateInts)
{
	if (pUnit == NULL || piState == NULL || iStateInts < VP_SYNC_UNIT_SIGHT_STATE_INTS)
		return -1;
	CvUnit* pkUnit = static_cast<CvDllUnit*>(pUnit)->GetInstance();
	if (pkUnit == NULL)
		return -1;
	if (iStep == VP_SYNC_UNIT_SIGHT_RECORD)
	{
		RecordUnitSight(*pkUnit, piState);
		return 0;
	}
	if (iStep != VP_SYNC_UNIT_SIGHT_MOVE)
		return -1;

	int aiNow[VP_SYNC_UNIT_SIGHT_STATE_INTS];
	RecordUnitSight(*pkUnit, aiNow);
	bool bSame = true;
	for (int i = 0; i < VP_SYNC_UNIT_SIGHT_STATE_INTS; i++)
		bSame = bSame && aiNow[i] == piState[i];
	if (bSame)
		return 0;

	// The plots either sight can reach (changeAdjacentSight looks one ring past the range), with their count and this turn's
	// maximum before the move, for each team involved
	std::vector<SightPlotBefore> aBefore;
	const int iReach = std::max(piState[0] != 0 ? piState[4] : 0, aiNow[0] != 0 ? aiNow[4] : 0) + 2;
	if (piState[0] != 0)
		RecordSightPlots(piState[1], piState[2], iReach, (TeamTypes)piState[3], aBefore);
	if (aiNow[0] != 0 && (piState[0] == 0 || aiNow[1] != piState[1] || aiNow[2] != piState[2] || aiNow[3] != piState[3]))
		RecordSightPlots(aiNow[1], aiNow[2], iReach, (TeamTypes)aiNow[3], aBefore);

	// As CvUnit::setXY: the old sight comes off with what it was made of, then the new one goes on
	if (piState[0] != 0)
	{
		CvPlot* pOldPlot = GC.getMap().plot(piState[1], piState[2]);
		if (pOldPlot != NULL)
			pOldPlot->changeAdjacentSight((TeamTypes)piState[3], piState[4], false, (InvisibleTypes)piState[5], (DirectionTypes)piState[6], pkUnit);
	}
	if (aiNow[0] != 0)
	{
		CvPlot* pNewPlot = GC.getMap().plot(aiNow[1], aiNow[2]);
		if (pNewPlot != NULL)
			pNewPlot->changeAdjacentSight((TeamTypes)aiNow[3], aiNow[4], true, (InvisibleTypes)aiNow[5], (DirectionTypes)aiNow[6], pkUnit);
	}
	// This turn's maximum: what the wrong place added to it comes off with the count (VP reads the maximum for isVisible with
	// MOD_CORE_DELAYED_VISIBILITY, so the wrong place's plots would stay seen on this machine only until the team's next flip)
	for (std::vector<SightPlotBefore>::const_iterator it = aBefore.begin(); it != aBefore.end(); ++it)
		it->pPlot->VP64SyncRepairVisibilityMax(it->eTeam, it->iCount, it->iMax);
	for (int i = 0; i < VP_SYNC_UNIT_SIGHT_STATE_INTS; i++)
		piState[i] = aiNow[i];
	return 1;
}
#endif // VP_OUT_OF_PROCESS
//------------------------------------------------------------------------------