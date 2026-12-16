// VP64MtAiC7bReligion.h: item G16 of child C7b of the port of the "VP64 Multithreaded AI" build (c5-64bit-patch epic
// 5628, ticket 5639): passive religion spread skips the pressure of a religion the source city does not follow by
// majority, behind the key AiReligionPassiveSkip (VP64MtAi::ITEM_RELIGION_PASSIVE_SKIP), off by default. x64 fork only.
// Seen only inside `#if defined(VP64_MT_AI_C7B)`; the definitions are in VP64MtAiC7bReligion.inl, included at the end
// of CvReligionClasses.cpp (with CvGameTrade's two members of this item).
//
// Origin: adapted from OberjarlMagnus's build "VP64 Multithreaded AI" v0.1.0-beta
// (github.com/OberjarlMagnus/Experimental-Build-VP64-5.5.1-, source zip of gameplay revision 676ffbfeb; files
// CvReligionClasses.cpp (SpreadReligionToOneCity), CvTradeClasses.cpp/.h (LabPassivePending), LabPassive.h,
// LabPassiveFrame.h), itself a derivative of the Vox Populi DLL and under its licence (License.rtf). Reworked for this
// fork: the key and guard come from C7b's frame (VP64MtAiC7b::On, once per SpreadReligionToOneCity call) instead of the
// build's per-update frame and its environment switch (VP64_MT_PASSIVE); no trace (VP64_MT_PASSIVE_TRACE); the build's
// "verify" mode is C7b's test switch (VP64_MT_AI_C7B_VERIFY). The pending test also counts a trade path clear request
// that this thread has not carried out yet (ClearTradePathsCacheIfRequested, which this fork added after the build's
// base): stock's UpdateTradePathCache carries it out, for any owner, before it looks at the player.
//
// What it skips. CvGameReligions::SpreadReligionToOneCity calls, per source city and religion with followers there,
// IsCityConnectedToCity and then GetAdjacentCityReligiousPressure. For a religion that is not the source city's
// majority, GetAdjacentCityReligiousPressure returns 0 with no trade route counted, so stock adds no pressure, recomputes
// no followers and counts no trade route; only the two calls' side effects remain, and the skip is taken only where
// they have none left to do:
//   - IsCityConnectedToCity: GetReligion(eReligion, source owner) may fill GetReligion's index cache: kept (called
//     here). GetSpreadDistanceModifier's IsBeliefValid looks up the beliefs' own religion: the skip needs it to be
//     eReligion, the slot just filled. The four HavePotentialTradePath calls run UpdateTradePathCache for the source
//     and the target owner, which carries out a pending clear request and refreshes a major player's trade paths once a
//     turn: the skip needs neither to be pending (CvGameTrade::VP64MtAiC7bPassivePending). Everything else read there
//     (the majority, state and owned religion, GetReligionDistance, GetTradeRouteRange, the cached paths) is a plain read.
//   - GetAdjacentCityReligiousPressure: GetReligion (the same slot) and the majority, then return 0.
// Only in a game of Vox Populi (MOD_BALANCE_VP), as the build: the analysis above also holds for the Community Patch
// alone, but the build was only measured in VP.
#pragma once
#if defined(VP64_MT_AI_C7B)

#include "VP64MtAiC7b.h"

namespace VP64MtAiC7bReligion
{
	// SpreadReligionToOneCity: the key for this call (VP64MtAiC7b::On, counted once per call); only in Vox Populi
	bool On();
	// true: stock's IsCityConnectedToCity and GetAdjacentCityReligiousPressure for eReligion from pFromCity to pToCity
	// would add no pressure, count no trade route and leave nothing changed that the skip does not do itself; the caller
	// goes on to the next religion. Verify mode: runs stock's two calls, compares, and returns false (stock's text runs).
	bool PassiveSkip(CvGameReligions& kReligions, ReligionTypes eReligion, CvCity* pFromCity, CvCity* pToCity);
}

#endif
