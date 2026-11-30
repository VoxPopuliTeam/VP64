// VP64SpeedPolicy.inl: the implementation of VP64SpeedPolicy.h. Included once, at the end of CvPolicyAI.cpp, only
// with VP64_SPEED_POLICY.
#if defined(VP64_SPEED_POLICY_VERIFY) || defined(VP64_SPEED_POLICY_SPOIL) || defined(VP64_SPEED_POLICY_SPOIL_EVERY)
#include "VP64SpeedVerify.h"
#endif
#include <climits>

namespace VP64Policy
{
namespace
{
	const int kUnknown = INT_MIN;   // CheckUnitBuildSanity returns an SR_ code (0 to -6) or a weight >= 1
	thread_local DecisionScope* t_pDecision = NULL;

	inline int OriginalSanity(CvPlayer* pPlayer, UnitTypes eUnit)
	{
		return pPlayer->getCapitalCity()->GetCityStrategyAI()->GetUnitProductionAI()->CheckUnitBuildSanity(eUnit, false, 10, true, true);
	}
}

DecisionScope::DecisionScope(const CvPlayer* pPlayer)
	: m_ePlayer(pPlayer ? (int)pPlayer->GetID() : (int)NO_PLAYER)
	, m_pOuter(t_pDecision)
{
	t_pDecision = this;
}

DecisionScope::~DecisionScope()
{
	t_pDecision = m_pOuter;
}

int UnitSanity(CvPlayer* pPlayer, UnitTypes eUnit)
{
	DecisionScope* pDecision = t_pDecision;
	const int iNumUnits = GC.getNumUnitInfos();
	if (pDecision == NULL || pDecision->m_ePlayer != (int)pPlayer->GetID() || eUnit < 0 || (int)eUnit >= iNumUnits)
		return OriginalSanity(pPlayer, eUnit);

	if (pDecision->m_aiSanity.empty())
		pDecision->m_aiSanity.assign(iNumUnits, kUnknown);

	int& iKept = pDecision->m_aiSanity[eUnit];
	if (iKept == kUnknown)
	{
		// the first ask of this unit in the decision: the original call, at the original moment
		const int iValue = OriginalSanity(pPlayer, eUnit);
		iKept = iValue;
#if defined(VP64_SPEED_POLICY_SPOIL)
		if (VP64_SPEED_SPOIL_NOW("POLICY", VP64_SPEED_POLICY_SPOIL))
			iKept += 1000;   // wrong enough to reach a choice (the readers cap at 150 and 225)
#elif defined(VP64_SPEED_POLICY_SPOIL_EVERY)
		if (VP64_SPEED_SPOIL_EVERY("POLICY", VP64_SPEED_POLICY_SPOIL_EVERY))
			iKept += 1000;   // wrong enough to reach a choice (the readers cap at 150 and 225)
#elif defined(VP64_SPEED_POLICY_VERIFY)
		VP64_SPEED_SPOIL_NOW("POLICY", 0);   // counts the store (stores = original calls made)
#endif
		return iValue;
	}

#if defined(VP64_SPEED_POLICY_VERIFY)
	// every later ask: the original call again, compared with the kept answer; the fresh answer is played
	const int iOrig = OriginalSanity(pPlayer, eUnit);
	VP64_SPEED_CHECK_K("POLICY", "CvPolicyAI::WeightPolicyAttributes", iKept, iOrig, pPlayer->GetID(), eUnit, 0, 0);
	return iOrig;
#else
	return iKept;
#endif
}
}
