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
}
