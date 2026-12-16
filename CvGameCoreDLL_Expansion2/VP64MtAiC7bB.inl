// VP64MtAiC7bB.inl: items G14 and G15 of child C7b of the "VP64 Multithreaded AI" port (c5-64bit-patch ticket 5639),
// included at the end of CvBuildingClasses.cpp inside `#if defined(VP64_MT_AI_C7B)`. What the items do, where they came
// from and why they cannot change a game: VP64MtAiC7bB.h.

namespace VP64MtAiC7bB
{
	void PrereqClasses::Reset()
	{
		m_vClasses.clear();
		m_iExtent = -1;
	}

	const std::vector<int>& PrereqClasses::Get(const CvBuildingEntry& kEntry, int iClasses)
	{
		if (m_iExtent != iClasses)
		{
			m_vClasses.clear();
			for (int i = 0; i < iClasses; i++)
			{
				if (kEntry.GetPrereqNumOfBuildingClass(i) != 0)
					m_vClasses.push_back(i);
			}
			m_iExtent = iClasses;
		}
		return m_vClasses;
	}

	static bool AllCountsUsable(const std::vector<int>& vCounts, int iRequired)
	{
		if (iRequired < 0 || vCounts.size() < (size_t)iRequired)
			return false;
		int iSigns = 0;
		for (std::vector<int>::const_iterator it = vCounts.begin(); it != vCounts.end(); ++it)
			iSigns |= *it;
		return iSigns >= 0;
	}

	ClassWalk::ClassWalk(bool bOn, const CvBuildingEntry& kEntry, int iClasses, const std::vector<int>& vCounts, int iRequired)
		: m_pList(NULL)
		, m_pVerify(NULL)
		, m_iClasses(iClasses)
		, m_uCursor(0)
		, m_bUnlisted(false)
		, m_bMismatch(false)
	{
		if (!bOn || iClasses <= 0 || !AllCountsUsable(vCounts, iRequired))
			return;
		const std::vector<int>& vList = kEntry.VP64PrereqClasses().Get(kEntry, iClasses);
		if (VP64MtAiC7b::Verify())
		{
			m_pVerify = &vList;
			VP64MtAiC7b::Count(VP64MtAiC7b::SITE_BUILDING_PREREQ, VP64MtAiC7b::STAT_COMPARED);
		}
		else
		{
			m_pList = &vList;
			VP64MtAiC7b::Count(VP64MtAiC7b::SITE_BUILDING_PREREQ, VP64MtAiC7b::STAT_TAKEN);
		}
	}

	ClassWalk::~ClassWalk()
	{
		if (m_bMismatch)
			VP64MtAiC7b::Count(VP64MtAiC7b::SITE_BUILDING_PREREQ, VP64MtAiC7b::STAT_MISMATCHES);
	}

	bool ClassWalk::Next(int iPos, int& iClass)
	{
		if (m_pList)
		{
			if (iPos < 0 || (size_t)iPos >= m_pList->size())
				return false;
			iClass = (*m_pList)[iPos];
			return true;
		}
		if (iPos >= m_iClasses)
			return false;
		iClass = iPos;
		if (m_pVerify)
		{
			while (m_uCursor < m_pVerify->size() && (*m_pVerify)[m_uCursor] < iPos)
				m_uCursor++;
			m_bUnlisted = !(m_uCursor < m_pVerify->size() && (*m_pVerify)[m_uCursor] == iPos);
		}
		return true;
	}

	void ClassWalk::Check(bool bHaveBelowNeed)
	{
		if (m_bUnlisted && bHaveBelowNeed)
			m_bMismatch = true;
	}

	bool CanPurchaseUnit(CvCity* pCity, UnitTypes eUnit, YieldTypes eYield)
	{
		if (eUnit == NO_UNIT || !VP64MtAiC7b::On(VP64MtAiC7b::SITE_BUILDING_PURCHASE))
			return pCity->IsCanPurchase(true, true, eUnit, NO_BUILDING, NO_PROJECT, eYield);

		// no building is asked about, so IsCanPurchase never reads the counts: an empty list stands in for them
		static const std::vector<int> s_vNoCounts;
		if (VP64MtAiC7b::Verify())
		{
			const bool bStock = pCity->IsCanPurchase(true, true, eUnit, NO_BUILDING, NO_PROJECT, eYield);
			const bool bShort = pCity->IsCanPurchase(s_vNoCounts, true, true, eUnit, NO_BUILDING, NO_PROJECT, eYield);
			VP64MtAiC7b::Count(VP64MtAiC7b::SITE_BUILDING_PURCHASE, VP64MtAiC7b::STAT_COMPARED);
			if (bStock != bShort)
				VP64MtAiC7b::Count(VP64MtAiC7b::SITE_BUILDING_PURCHASE, VP64MtAiC7b::STAT_MISMATCHES);
			return bStock;
		}
		VP64MtAiC7b::Count(VP64MtAiC7b::SITE_BUILDING_PURCHASE, VP64MtAiC7b::STAT_TAKEN);
		return pCity->IsCanPurchase(s_vNoCounts, true, true, eUnit, NO_BUILDING, NO_PROJECT, eYield);
	}
}

// G15 GetGreatWorkController: does any stored great-work slot of this city hold iGreatWorkIndex? (the build's
// LabWorks::Possible; a negative index answers true, so the caller keeps stock's walk)
bool CvCityBuildings::VP64MayHoldGreatWork(int iGreatWorkIndex) const
{
	if (iGreatWorkIndex < 0)
		return true;
	for (std::vector<BuildingGreatWork>::const_iterator it = m_aBuildingGreatWork.begin(); it != m_aBuildingGreatWork.end(); ++it)
	{
		if (it->iGreatWorkIndex == iGreatWorkIndex)
			return true;
	}
	return false;
}
