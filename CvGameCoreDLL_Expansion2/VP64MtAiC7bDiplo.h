// VP64MtAiC7bDiplo.h: item G13 of child C7b of the port of the "VP64 Multithreaded AI" build (c5-64bit-patch epic 5628,
// ticket 5639): two shortcuts in the diplomacy AI, behind the key AiDiploShortcuts (VP64MtAi::ITEM_DIPLO_SHORTCUTS), off
// by default. x64 fork only. Seen only inside `#if defined(VP64_MT_AI_C7B)`; the definitions are in
// VP64MtAiC7bDiplo.inl, included at the end of CvDiplomacyAI.cpp.
//
// Origin: adapted from OberjarlMagnus's build "VP64 Multithreaded AI" v0.1.0-beta
// (github.com/OberjarlMagnus/Experimental-Build-VP64-5.5.1-, source zip of gameplay revision 676ffbfeb; files
// CvDiplomacyAI.cpp/.h, LabDiplomaticRank.h, LabDiplomaticTrace.h), itself a derivative of the Vox Populi DLL and under
// its licence (License.rtf). Reworked for this fork: the key and guard come from C7b's frame (VP64MtAiC7b::On), not the
// build's environment switches (VP64_LAB_WAR_ALLY_TARGETS, VP64_MT_DIPLO_RANK); the build's lambda and its "Lab"
// namespace became the class and the functions below; no trace files (the *_TRACE switches); the build's "checked" and
// "verify" modes are C7b's one test switch (VP64_MT_AI_C7B_VERIFY: compute both, use stock's answer, count mismatches).
// Not taken: the build's fixed arrays in place of GetWarAllies' vectors vMinorsToCheck and vValidPlayers (an
// allocation-only change the key cannot switch without a second copy of the function).
//
// 1. War allies (CvDiplomacyAI::GetWarAllies; site SITE_DIPLO_WAR_ALLIES). For every candidate ally and every member of
//    its team, stock scans all major players for "coop wars against a DP of theirs, master of theirs, or DP of their
//    master" (reverse mode: "against a DP of ours, master of ours, or DP of our master"). Which players qualify and which
//    coop-war state each needs depend only on the call (the target team, its master, bDefensive, bReverseMode), not on
//    the ally: CoopWarTargets lists them once per call, in stock's player order, the first time an ally needs them, and
//    each ally's scan reads only that list. Every getter of the scan (isAlive, isMajorCiv, getNumCities, getTeam,
//    IsHasMet, CvTeam::IsHasDefensivePact, CvTeam::GetMaster, GetCoopWarState) is a plain read; only the yes/no of the
//    scan reaches the result (stock breaks at the first match and pushes the ally, not the matched player), so the
//    result and vCheckVassals are stock's in content and order.
// 2. Approach ranking (CvDiplomacyAI::SelectBestApproachTowardsMajorCiv, second pass; site SITE_DIPLO_RANK). Per approach
//    stock fills a CvWeightedVector with the players' strategic approach values, stable-sorts it from highest to lowest
//    and takes the index of the player's first entry. ApproachRanking counts that index instead: the players before
//    the player's first entry with a weight >= its weight, plus those after it with a weight > its weight (a stable sort
//    keeps equal weights in input order). A player not in the list: -1, as stock's "not found" (no reduction).
//    GetPlayerStrategicApproachValue is a plain table read.
#pragma once
#if defined(VP64_MT_AI_C7B)

#include "VP64MtAiC7b.h"

namespace VP64MtAiC7bDiplo
{
	// The players a GetWarAllies call's coop-war scan accepts besides the enemy's team, each with the coop-war state it
	// needs, in player order; collected once per call on first use.
	class CoopWarTargets
	{
	public:
		// eTargetTeam: GetWarAllies' eOtherPlayer's team, in reverse mode our team (kDiplo's)
		CoopWarTargets(const CvDiplomacyAI& kDiplo, TeamTypes eTargetTeam, bool bDefensive, bool bReverseMode);
		// the outcome of stock's loop "Coop wars against a DP of theirs, master of theirs, or DP of their master" (or its
		// reverse-mode mirror) for the team member eAlly, read through kTeamDiplo: true where stock sets bBreak
		bool AnyMatch(const CvDiplomacyAI& kTeamDiplo, PlayerTypes eAlly);

	private:
		enum Match
		{
			MATCH_ONGOING = 0,			// COOP_WAR_STATE_ONGOING
			MATCH_ONGOING_OR_PREPARING,	// COOP_WAR_STATE_ONGOING or COOP_WAR_STATE_PREPARING
			MATCH_AT_LEAST_PREPARING,	// >= COOP_WAR_STATE_PREPARING
		};
		void Collect();

		const CvDiplomacyAI& m_kDiplo;
		TeamTypes m_eTargetTeam;
		bool m_bDefensive;
		bool m_bReverseMode;
		bool m_bCollected;
		int m_iCount;
		PlayerTypes m_aePlayer[MAX_MAJOR_CIVS];
		Match m_aeMatch[MAX_MAJOR_CIVS];
	};

	// the index of ePlayer's first entry in stock's stable-sorted vector of vValidPlayers' strategic values for eApproach,
	// -1 if absent. bOn: the key (counted once per call of SelectBestApproachTowardsMajorCiv); off = stock's vector.
	int ApproachRanking(const CvDiplomacyAI& kDiplo, const vector<PlayerTypes>& vValidPlayers, PlayerTypes ePlayer,
		CivApproachTypes eApproach, bool bOn);
}

#endif
