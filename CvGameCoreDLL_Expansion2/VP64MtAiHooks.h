// VP64MtAiHooks.h: how stock code reaches the multithreaded AI port's items (ticket 5892).
// x64 fork only, seen only inside `#if defined(VP64_MT_AI_C1)`.
//
// Stock code (CvTradeClasses.cpp, CvDistanceMap.cpp, CvGame.cpp) calls no function of the port directly. Each child
// fills a table of function pointers at load, only when its key (or its test counters folder) is set, and publishes it
// through a volatile pointer here; with every key off each pointer stays NULL and the hooks below do nothing.
// Why: with PGO and full LTO, a direct call from stock trade code into C2 changed the order in which the link's
// inliner visits the call graph. The path finder's callbacks were visited first and drained the profile counts of small
// accessors (IsCanDefend, CanCrossOcean, isAtWar, ...), so about 30 hot call sites in AI code lost their inlining and
// the DLL with every key off was about 0.4 % slower than the base (ticket 5892).
// A table that only a load-time initializer stores, read through a volatile
// pointer, leaves no static edge from stock code into the port. With a key on, every hook runs as the direct calls did.
//
// A2 (ticket 5892, 2026-12-20): every method of the scopes below and every hook CvGame::uninit calls is
// defined out of line in the child's .inl (another translation unit than the stock caller, or noinline in the same one),
// so the stock callers' control flow before the profile is read is the same as with the direct calls they replace (a
// call each). Inline bodies here (fix A) changed it, and the merged PGO profile no longer matched UpdateTradePathCache,
// CvDistanceMapByPathLength::Update and CvGame::uninit. The tables are published by constructor functions, not by C++
// objects with a dynamic initializer, so the translation units' static initializers stay as before.
//
// Own code (GPL-3.0-or-later, as the fork), ticket 5892, 2026-12-20.
#pragma once
#if defined(VP64_MT_AI_C1)

#include "VP64MtAi.h"
#if defined(VP64_MT_AI_C2)
#include "VP64MtAiC2.h"
#endif
#if defined(VP64_MT_AI_C3)
#include "VP64MtAiC3.h"
#endif

// every hook that stock code calls: out of line, never inlined into its caller (see above)
#define VP64_MT_AI_HOOK __declspec(noinline)

namespace VP64MtAiHooks
{
#if defined(VP64_MT_AI_C2)
	// C2 (VP64MtAiC2.h): one CvGameTrade::UpdateTradePathCache call, a VP64MtAiC2::TradePaths behind a handle
	struct TradeTable
	{
		void* (*pfnOpen)(CvPlayer& kPlayer, const std::vector<CvPlot*>& vDestPlots);
		bool (*pfnTake)(void* pHandle, const CvPlot* pOrigin, const std::vector<CvPlot*>& vDestPlots,
			const SPathFinderUserData& kData, std::map<int, SPath>& kRow);
		void (*pfnCheck)(void* pHandle, const std::map<int, SPath>& kRow);
		void (*pfnClose)(void* pHandle);
		bool (*pfnRelease)();
	};
	// NULL unless AiParallelTrade or VP64_MT_AI_C2_DIR is set (VP64MtAiC2.inl, at load)
	extern const TradeTable* volatile g_pTrade;

	// stands where VP64MtAiC2::TradePaths stood: declared after VP64Trade::Begin, before the origin loop
	class TradeScope
	{
	public:
		VP64_MT_AI_HOOK TradeScope(CvPlayer& kPlayer, const std::vector<CvPlot*>& vDestPlots);
		VP64_MT_AI_HOOK ~TradeScope();
		VP64_MT_AI_HOOK bool Take(const CvPlot* pOrigin, const std::vector<CvPlot*>& vDestPlots, const SPathFinderUserData& kData,
			std::map<int, SPath>& kRow);
		VP64_MT_AI_HOOK void Check(const std::map<int, SPath>& kRow);
	private:
		TradeScope(const TradeScope&);
		TradeScope& operator=(const TradeScope&);
		const TradeTable* m_pTable;
		void* m_pHandle;
	};
	// CvGame::uninit: C2's lanes' private trade finders (VP64MtAiC2::Release through the table)
	VP64_MT_AI_HOOK bool ReleaseTrade();
#endif

#if defined(VP64_MT_AI_C3)
	// C3 (VP64MtAiC3.h): one CvDistanceMapByPathLength::Update, a VP64MtAiC3::PathBatch behind a handle
	struct DistanceTable
	{
		void* (*pfnOpen)();
		bool (*pfnBuild)(void* pHandle, PathType ePath, int iMaxTurns);
		bool (*pfnVerifying)(const void* pHandle);
		const std::vector<VP64MtAiC3::PathRow>* (*pfnTake)(void* pHandle, int iPlayer, const CvCity* pCity);
		bool (*pfnFinish)(void* pHandle);
		void (*pfnCheck)(void* pHandle, int iPlayer, const CvCity* pCity, const ReachablePlots& kStock);
		void (*pfnCheckEnd)(void* pHandle);
		void (*pfnClose)(void* pHandle);
		bool (*pfnRelease)();
	};
	// NULL unless AiParallelDistance or VP64_MT_AI_C3_DIR is set (VP64MtAiC3.inl, at load)
	extern const DistanceTable* volatile g_pDistance;

	// stands where VP64MtAiC3::PathBatch stood: declared in the update before anything else of it
	class DistanceScope
	{
	public:
		VP64_MT_AI_HOOK DistanceScope();
		VP64_MT_AI_HOOK ~DistanceScope();
		VP64_MT_AI_HOOK bool Build(PathType ePath, int iMaxTurns);
		VP64_MT_AI_HOOK bool Verifying() const;
		VP64_MT_AI_HOOK const std::vector<VP64MtAiC3::PathRow>* Take(int iPlayer, const CvCity* pCity);
		VP64_MT_AI_HOOK bool Finish();
		VP64_MT_AI_HOOK void Check(int iPlayer, const CvCity* pCity, const ReachablePlots& kStock);
		VP64_MT_AI_HOOK void CheckEnd();
	private:
		DistanceScope(const DistanceScope&);
		DistanceScope& operator=(const DistanceScope&);
		const DistanceTable* m_pTable;
		void* m_pHandle;
	};
	// CvGame::uninit: C3's lanes' private step finders (VP64MtAiC3::Release through the table)
	VP64_MT_AI_HOOK bool ReleaseDistance();
#endif

	// C1 (VP64MtAi.h): VP64MtAi::Stop, NULL unless AiWorkerThreads, an item's key or VP64_MT_AI_DIR is set
	// (VP64MtAi.inl, at load)
	typedef bool (*StopFn)();
	extern volatile StopFn g_pfnStop;

	// CvGame::uninit: the executor's stop (VP64MtAi::Stop through the pointer); then ReleaseTrade and ReleaseDistance above,
	// in that order (as the direct calls were)
	VP64_MT_AI_HOOK bool Stop();
}

#endif
