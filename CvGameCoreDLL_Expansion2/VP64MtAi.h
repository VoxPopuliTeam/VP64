// VP64MtAi.h: child C1 of the port of the "VP64 Multithreaded AI" build (c5-64bit-patch epic 5628, ticket 5632): the
// fork-join executor every threaded item of that build runs on, and the one accessor of every item's run-time key.
// x64 fork only. Seen only inside `#if defined(VP64_MT_AI_C1)`: with the define off this file is not included and the
// DLL is the base's. The define comes from this file's marker row in c5-64bit-patch tools/x64-dll/build.py.
//
// Origin: the executor is adapted from OberjarlMagnus's build "VP64 Multithreaded AI" v0.1.0-beta
// (github.com/OberjarlMagnus/Experimental-Build-VP64-5.5.1-, source zip of gameplay revision 676ffbfeb; files
// LabCpu.h, LabCpu.inl, the stop in CvGame.cpp), itself a derivative of the Vox Populi DLL and under its licence
// (License.rtf). Reworked for this fork:
//   - keys: one accessor (KeyOn, Lanes) reads every item's key; until c5-64bit-patch ticket 5645 points it at
//     VP64Options.ini [Performance], each key is an environment variable, read once per process; unset means off.
//     The build's own switches (VP64_MT_*, VP64_LAB_*, compiled default on) are not read.
//   - lanes: AiWorkerThreads, 0 or unset = off (every threaded item runs stock), 1 to 16 = lanes (the build: 16 when
//     unset, 8 when invalid).
//   - stop: a stop that cannot run (called from a worker) is refused with a counter and the executor stays shut;
//     nothing aborts the process (the build called std::abort when its stop failed, and in an active ticket's
//     destructor on a foreign thread).
//   - no trace files (VP64_MT_TRACE, VP64_MT_OVERLAP_TRACE) and no PGO capture; test counters only (VP64_MT_AI_DIR).
// The analysis is in c5-64bit-patch research/08-performance/mt-ai-c1.md.
//
// How the executor keeps a game deterministic (the build's design, kept): the game thread captures plain snapshots
// before a batch; job j writes only its own result slot; the game thread applies the slots in the original loop order
// after the batch; every batch (Run) and every background ticket (Begin/Join) is joined inside the call that started
// it, so no worker runs while game state changes. A false return invalidates every output: callers keep the stock path.
// Results must not depend on the lane count (identity runs: lanes 1, 8 and 16).
//
// The keys (environment variable now; [Performance] key after 5645; child ticket; inventory row):
//   AiWorkerThreads           VP64_AI_WORKER_THREADS            C1  G1   lanes, the master switch of threaded items
//   AiParallelTrade           VP64_AI_PARALLEL_TRADE            C2  G2   threaded
//   AiTradeBounds             VP64_AI_TRADE_BOUNDS              C2  G3
//   AiParallelDistance        VP64_AI_PARALLEL_DISTANCE         C3  G4   threaded
//   AiParallelGeometry        VP64_AI_PARALLEL_GEOMETRY         C3  G5   threaded
//   AiParallelTacticalTargets VP64_AI_PARALLEL_TACTICAL_TARGETS C4  G6   threaded
//   AiParallelZones           VP64_AI_PARALLEL_ZONES            C4  G10  threaded
//   AiReachNoIndex            VP64_AI_REACH_NO_INDEX            C5  G7   (5636 reads it in VP64MtAiC5.h until merged)
//   AiMixedFlood              VP64_AI_MIXED_FLOOD               C5  G8   (as above)
//   AiParallelArmyPaths       VP64_AI_PARALLEL_ARMY_PATHS       C6  G9   threaded
//   AiThreatRosters           VP64_AI_THREAT_ROSTERS            C7a G11
//   AiDangerFirstReach        VP64_AI_DANGER_FIRST_REACH        C7a G12
//   AiSightFastPass           VP64_AI_SIGHT_FAST_PASS           C7a G18  threaded (the build runs it on the executor)
//   AiDiploShortcuts          VP64_AI_DIPLO_SHORTCUTS           C7b G13
//   AiSettleShortcut          VP64_AI_SETTLE_SHORTCUT           C7b G14
//   AiBuildingShortcuts       VP64_AI_BUILDING_SHORTCUTS        C7b G15
//   AiReligionPassiveSkip     VP64_AI_RELIGION_PASSIVE_SKIP     C7b G16
//   AiMissionShortlist        VP64_AI_MISSION_SHORTLIST         C7b G17
//   AiDirectConnections       VP64_AI_DIRECT_CONNECTIONS        C7b G20
//   SaveWriteBlocks           VP64_SAVE_WRITE_BLOCKS            C8  G22
//   TacticalYieldZero         VP64_TACTICAL_YIELD_ZERO          C10 G21
// A switch is on for "1" or "on" (any case); unset or anything else is off.
// Tests: VP64_MT_AI_DIR = a folder; every Stop() appends a line to VP64MtAi-<pid>.txt there (the keys, the lanes and
// the executor's counters).
#pragma once
#if defined(VP64_MT_AI_C1)

namespace VP64MtAi
{
	// ---------------------------------------------------------------------------------------------------------------
	// keys
	enum Item
	{
		ITEM_PARALLEL_TRADE = 0,
		ITEM_TRADE_BOUNDS,
		ITEM_PARALLEL_DISTANCE,
		ITEM_PARALLEL_GEOMETRY,
		ITEM_PARALLEL_TACTICAL_TARGETS,
		ITEM_PARALLEL_ZONES,
		ITEM_REACH_NO_INDEX,
		ITEM_MIXED_FLOOD,
		ITEM_PARALLEL_ARMY_PATHS,
		ITEM_THREAT_ROSTERS,
		ITEM_DANGER_FIRST_REACH,
		ITEM_SIGHT_FAST_PASS,
		ITEM_DIPLO_SHORTCUTS,
		ITEM_SETTLE_SHORTCUT,
		ITEM_BUILDING_SHORTCUTS,
		ITEM_RELIGION_PASSIVE_SKIP,
		ITEM_MISSION_SHORTLIST,
		ITEM_DIRECT_CONNECTIONS,
		ITEM_SAVE_WRITE_BLOCKS,
		ITEM_TACTICAL_YIELD_ZERO,
		NUM_ITEMS
	};

	struct ItemInfo
	{
		const char* szKey;		// the [Performance] key (ticket 5645)
		const char* szEnv;		// the environment variable read until then (and for tests after)
		const char* szChild;	// the child ticket's name in epic 5628 (C2 ... C10)
		bool bThreaded;			// runs on the executor: off while Lanes() is 0
	};

	const ItemInfo& Info(Item eItem);
	// the item's key, read once per process (all keys are read together on the first call)
	bool KeyOn(Item eItem);
	// AiWorkerThreads: 0 = off, else the lane count 1 .. MaxLanes (read once per process)
	int Lanes();

	// ---------------------------------------------------------------------------------------------------------------
	// executor (no game objects; a false return invalidates every output; callers keep their stock path)
	enum { MaxLanes = 16 };
	typedef void (*Task)(void* pContext, int iJob, int iLane);
	struct Report
	{
		int lanes, completed, helperJobs, helperLanes;
		unsigned long helperIds[MaxLanes - 1], caller;
		bool ok;
		long long microseconds;
		Report();
	};

	// At most one background batch. Begin, Join, Stop and the destruction of an active ticket belong to the thread that
	// called Begin. Its callback uses only immutable inputs and disjoint output slots. Declare the ticket after its
	// context, so that unwinding drains the ticket before the context goes.
	class AsyncTicket
	{
	public:
		AsyncTicket();
		~AsyncTicket();
	private:
		AsyncTicket(const AsyncTicket&);
		AsyncTicket& operator=(const AsyncTicket&);
		struct State;
		State* state_;
		static State* active_;
		friend bool Begin(AsyncTicket&, const char*, int, int, int, void*, Task, int, int);
		friend bool Join(AsyncTicket&, Report&);
		friend bool Stop();
		friend int ForegroundLanes(int);
		friend bool Run(const char*, int, int, int, void*, Task, int, Report&);
	};

	// Only Unavailable permits a retry; Failed invalidates every output. The owner callback runs on the calling thread
	// while the helpers work, without claiming a job; it must not wait for this executor, call it or change worker inputs.
	enum OwnerResult { OWNER_UNAVAILABLE, OWNER_FAILED, OWNER_COMPLETE };
	typedef void (*OwnerTask)(void* pOwnerContext);

	// the lanes a foreground batch may use now (fewer while a background ticket holds helpers)
	int ForegroundLanes(int iRequested);
	// one fork-join batch of iJobs jobs on up to iRequested lanes (the caller is lane 0); inputs and disjoint outputs
	// stay alive until it returns. szKind, iTurn and iPlayer only label the test counters.
	bool Run(const char* szKind, int iTurn, int iPlayer, int iJobs, void* pContext, Task fn, int iRequested, Report& kReport);
	OwnerResult RunWithOwner(const char* szKind, int iTurn, int iPlayer, int iJobs, void* pContext, Task fn,
		int iRequested, Report& kReport, void* pOwnerContext, OwnerTask ownerFn);
	// a background batch on iBackgroundHelpers helper lanes out of iTotalLanes; Join waits for it
	bool Begin(AsyncTicket& kTicket, const char* szKind, int iTurn, int iPlayer, int iJobs, void* pContext, Task fn,
		int iTotalLanes, int iBackgroundHelpers);
	bool Join(AsyncTicket& kTicket, Report& kReport);
	// cancels a background batch, drains every callback and closes the thread pool (CvGame::uninit). Returns false only
	// when called from a worker of this executor: the stop is refused, counted, and the executor takes no more work.
	bool Stop();
	// true on a worker thread of this executor while it runs a job
	bool OnWorkerThread();

#if !defined(VP64_MT_AI_HOST_TEST)
	// the guard every item shares: not a multiplayer game (network, hot seat, PBEM), the game core's update thread,
	// MOD_CORE_DEBUGGING off. Multiplayer always runs stock.
	bool Guard();
	// KeyOn(eItem), Lanes() > 0 for a threaded item, and Guard()
	bool ItemOn(Item eItem);
#endif
}

#endif
