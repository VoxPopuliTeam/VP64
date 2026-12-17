// VP64MtAiC7aThreat.h: G11 of child C7a (c5-64bit-patch ticket 5638), key AiThreatRosters: the threat rosters.
// CvDiplomacyAI::GetNumberOfThreatenedCities asks CvCity::IsInDangerFromPlayers for every city of the player with one
// list of enemies. Stock builds, per city, a std::map from player to list index, three CvWeightedVector (land, sea,
// other power) and two vectors of players with a great general or admiral nearby. With the key on, the enemies are
// indexed once per call in a fixed roster (Roster) and each city's assessment (InDanger) adds into fixed totals; its
// ring plots are found with the city's hex coordinates taken once (the same expression as iterateRingPlots for an index
// below MAX_CITY_PLOTS). The answer is stock's: same head (the same lazy danger update), the same units in the same
// order, the same integer sums in the same order (land, then sea, then other, each in list order).
// Other callers of IsInDangerFromPlayers stay stock.
//
// Origin: adapted from OberjarlMagnus's build "VP64 Multithreaded AI" v0.1.0-beta (source zip of gameplay revision
// 676ffbfeb): LabCityRoster.h (the ledger), LabThreatGroup.h (the group per call), CvCity.cpp IsInDangerFromPlayers (the
// assessment over a powers object, the ring by offsets), CvDiplomacyAI.cpp GetNumberOfThreatenedCities. Reworked: the
// key and guard of C1's accessor in place of the build's switches VP64_MT_CITY_ROSTER / VP64_MT_CITY_RING (both
// compiled default on); stock's IsInDangerFromPlayers is left as it is (the build rewrote it as a generic lambda over
// its oracle copy of stock's containers); no trace frame or ordering hash; verify through VP64MtAiC7a::Verify().
// Analysis: c5-64bit-patch research/08-performance/mt-ai-c7a.md.
#pragma once
#if defined(VP64_MT_AI_C7A)

#include "VP64MtAiC7a.h"

class CvCity;

namespace VP64MtAiC7aThreat
{
	// One synchronous count: the enemy list's first index per player, and per index the enemy power by domain and
	// whether a great general or admiral of that player is near. Nothing of the game is kept beyond one call.
	class Roster
	{
	public:
		Roster();
		// indexes the list once; false (the caller keeps stock's path) when the list is empty, too long or names a
		// player outside 0 .. MAX_PLAYERS-1
		bool Admit(const std::vector<PlayerTypes>& vEnemies);
		// before each city
		void Clear();
		// the stock map's answer: the first list index of the player, -1 when absent
		int Index(PlayerTypes ePlayer) const;
		void AddLand(int iIndex, int iPower) { m_aTotals[iIndex].iLand += iPower; }
		void AddSea(int iIndex, int iPower) { m_aTotals[iIndex].iSea += iPower; }
		void AddOther(int iIndex, int iPower) { m_aTotals[iIndex].iOther += iPower; }
		void NoteGeneral(PlayerTypes ePlayer);
		void NoteAdmiral(PlayerTypes ePlayer);
		// stock's three passes with its integer rounding: a later copy of a player in the list has no power (the first
		// index takes every unit), so a bonus on it changes nothing
		int EnemyPower() const;

	private:
		struct Totals
		{
			int iLand, iSea, iOther;
			bool bGeneral, bAdmiral;
		};
		short m_aiFirst[MAX_PLAYERS];
		Totals m_aTotals[MAX_PLAYERS + 1];
		int m_iCount;
	};

	// CvCity::IsInDangerFromPlayers(vEnemies) with the roster (Admit done for vEnemies)
	bool InDanger(const CvCity& kCity, const std::vector<PlayerTypes>& vEnemies, Roster& kRoster);
}

#endif
