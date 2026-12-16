// VP64MtAiC7bB.h: part of child C7b of the port of the "VP64 Multithreaded AI" build (c5-64bit-patch epic 5628, ticket
// 5639), items G14 and G15, each behind its own key, off by default:
//   AiSettleShortcut    (G14) CvPlayer::GetBestSettlePlot without a unit and without logging: a plot whose cached found
//                             value already fails the loop's final test is not scored again
//   AiBuildingShortcuts (G15) CvPlayer::canConstruct walks only the building classes the building's prerequisite counts
//                             name; CvGameCulture::GetGreatWorkController leaves a city once no great-work slot of the
//                             city holds the work; CvCityStrategyAI::ChooseHurry asks CvCity::IsCanPurchase about a unit
//                             without first counting the player's buildings (a unit's purchase never reads the counts)
// x64 fork only. Seen only inside `#if defined(VP64_MT_AI_C7B)` (included from CvBuildingClasses.h, so every unit of the
// precompiled header sees it); the definitions are in VP64MtAiC7bB.inl, included at the end of CvBuildingClasses.cpp.
//
// Origin: adapted from OberjarlMagnus's build "VP64 Multithreaded AI" v0.1.0-beta
// (github.com/OberjarlMagnus/Experimental-Build-VP64-5.5.1-, source zip of gameplay revision 676ffbfeb), itself a
// derivative of the Vox Populi DLL and under its licence (License.rtf). Files: G14 LabRankGuard.h (Reject), the skip in
// CvPlayer.cpp GetBestSettlePlot, IsClosestCityPlotsMapDirty in CvGame.h; G15 LabClassRequirements.h (Classes),
// LabWorkPresence.h (Possible), LabWorkProbe.h (Probe), the loops in CvPlayer.cpp canConstruct, CvBuildingClasses.cpp/.h,
// CvCultureClasses.cpp GetGreatWorkController, CvCityStrategyAI.cpp ChooseHurry.
// Reworked for this fork: the keys come from C1's accessor (VP64MtAiC7b::On), not the build's environment switches
// (VP64_MT_SETTLE_RANK, VP64_MT_REQUIREMENTS, VP64_MT_WORK_OWNER, compiled default on); no trace files (LabRankTrace.h,
// LabRequirementTrace.h, the probe's timing file, the canConstruct result trace); the build's verify modes are the frame's
// one test switch. Left out: the build's per-call landmass city count cache (LabSettlementLand.h): exact (no city is
// founded or lost inside the loop), but it saves only a short sum over a landmass's areas per plot that reaches it and
// needs the lock, closest-city map and tactical map checks of its own (c5-64bit-patch research/08-performance/
// mt-ai-c7b.md).
// G15: the class list is derived on first use from GetPrereqNumOfBuildingClass (the very value the loops' bodies read),
// not in CacheResults, so the stock XML load is unchanged; the purchase shortcut is used for every unit of ChooseHurry's
// unit loop (the build: only when neither bUnitOnly nor bFaithPurchase), since the proof does not depend on them.
//
// Why the game stays the same (each proof in full in the research file above):
//   G14: the skip needs the player's found-value cache filled this turn (so CvPlot::getFoundValue would only read it)
//     and the closest-city map clean (so GetCityDistanceInPlots would not rebuild it); every other call the skip leaves
//     out (IsPlotTargetedForCity, MapToPercent, the landmass and capital look-ups, isCoastalLand with its cached flag)
//     only reads. The cached value is the value stock would read, and it fails the test that stock applies before a
//     plot enters vSettlePlots, so the list, its stable sort and the answer are stock's.
//   G15 canConstruct: for a class whose prerequisite count is 0, getBuildingClassPrereqBuilding returns 0 at once, and
//     the body acts only when the count of buildings it compares with is below that, i.e. negative: the walk is taken
//     only when every count it could compare with is >= 0. The listed classes are visited in ascending order, as stock.
//   G15 great works: GetBuildingGreatWork returns the index of a stored slot or -1; when no stored slot of a city holds
//     the work (an index >= 0), no later class of that city can return. Class 0 always runs, so the city's lazy
//     class-to-building map is refreshed when stock refreshes it.
//   G15 purchase: CvCity::IsCanPurchase reads its building counts only for a building (CvCity.cpp, the gold branch's
//     canConstruct); for a unit the count vector the two-argument overload builds is never read.
// Verify (VP64_MT_AI_C7B_VERIFY = 1, tests only): every site computes stock's answer, uses it, and counts compared and
// mismatches (G14: a skipped plot that stock scores into the list or reads with another value; G15: an unlisted class
// whose count is below its need, a city the probe would leave that holds the work). The purchase site runs stock only
// in verify mode: a second IsCanPurchase would raise the CityCanTrain Lua hook twice and so change the game.
#pragma once
#if defined(VP64_MT_AI_C7B)

#include "VP64MtAiC7b.h"
#include <vector>

class CvBuildingEntry;
class CvCity;

namespace VP64MtAiC7bB
{
	// G14: may GetBestSettlePlot skip scoring a plot? (the build's LabRank::Reject) bCurrent: the found-value cache was
	// filled this turn for every plot; bDirty: the closest-city map by plots waits for its lazy rebuild; iScore: the cached
	// found value. True only when stock's final test (`(cities == 0 && value < 0) || (cities > 0 && value <= 0)`) would
	// drop the plot with that value.
	inline bool SettleReject(bool bCurrent, bool bDirty, int iCities, int iScore)
	{
		return bCurrent && !bDirty && iCities >= 0 && (iScore < 0 || (iScore == 0 && iCities > 0));
	}

	// G15: the building classes a building's prerequisite counts name (GetPrereqNumOfBuildingClass != 0, including -1 =
	// "in every city"), ascending. A member of CvBuildingEntry (mutable): derived on first use on the game thread from the
	// loaded XML data, which nothing changes after the load; CacheResults resets it.
	class PrereqClasses
	{
	public:
		PrereqClasses() : m_iExtent(-1) {}
		void Reset();
		// the list for iClasses building classes (derived again if it was derived for another count)
		const std::vector<int>& Get(const CvBuildingEntry& kEntry, int iClasses);
	private:
		std::vector<int> m_vClasses;
		int m_iExtent;
	};

	// G15: the walk of one of canConstruct's two loops over the building classes.
	//   for (int iPos = 0; kWalk.Next(iPos, iI); iPos++) { if (kWalk.Unlisted()) kWalk.Check(have < need); <stock body> }
	// The short walk (the listed classes) is taken when bOn and every entry of vCounts (the counts the body compares with)
	// is >= 0 and there are at least iRequired of them; else it is stock's walk over every class. In verify mode it is
	// always stock's walk, and Unlisted() tells which classes the short walk would leave out.
	class ClassWalk
	{
	public:
		ClassWalk(bool bOn, const CvBuildingEntry& kEntry, int iClasses, const std::vector<int>& vCounts, int iRequired);
		~ClassWalk();
		// the class at position iPos of the walk, false past its end
		bool Next(int iPos, int& iClass);
		// verify mode: the class Next gave is one the short walk leaves out
		bool Unlisted() const { return m_bUnlisted; }
		// verify mode: bHaveBelowNeed for an unlisted class is a mismatch (the short walk would miss a tooltip or a false)
		void Check(bool bHaveBelowNeed);
	private:
		const std::vector<int>* m_pList;	// the short walk, else NULL
		const std::vector<int>* m_pVerify;	// verify mode: the list stock's walk is compared with, else NULL
		int m_iClasses;
		size_t m_uCursor;
		bool m_bUnlisted;
		bool m_bMismatch;
	};

	// G15: CvCityStrategyAI::ChooseHurry's question whether pCity can buy unit eUnit now (stock:
	// pCity->IsCanPurchase(true, true, eUnit, NO_BUILDING, NO_PROJECT, eYield)); with the item on, without building the
	// player's building counts first.
	bool CanPurchaseUnit(CvCity* pCity, UnitTypes eUnit, YieldTypes eYield);
}

#endif
