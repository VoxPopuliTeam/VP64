// VP64MtAi.inl: child C1 of the "VP64 Multithreaded AI" port (ticket 5632), included at the end of
// CvGame.cpp inside `#if defined(VP64_MT_AI_C1)`, and by the host test (kept outside the fork) with
// VP64_MT_AI_HOST_TEST. What it does, where it came from and what changed against the build: VP64MtAi.h.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>

#if !defined(VP64_MT_AI_HOST_TEST)
#include "VP64MtAiHooks.h"
#endif

namespace VP64MtAi
{
// ---------------------------------------------------------------------------------------------------------------------
// keys
namespace
{
	const ItemInfo s_akItems[NUM_ITEMS] =
	{
		{ "AiParallelTrade",           "VP64_AI_PARALLEL_TRADE",            "C2",  true  },
		{ "AiTradeBounds",             "VP64_AI_TRADE_BOUNDS",              "C2",  false },
		{ "AiParallelDistance",        "VP64_AI_PARALLEL_DISTANCE",         "C3",  true  },
		{ "AiParallelGeometry",        "VP64_AI_PARALLEL_GEOMETRY",         "C3",  true  },
		{ "AiParallelTacticalTargets", "VP64_AI_PARALLEL_TACTICAL_TARGETS", "C4",  true  },
		{ "AiParallelZones",           "VP64_AI_PARALLEL_ZONES",            "C4",  true  },
		{ "AiReachNoIndex",            "VP64_AI_REACH_NO_INDEX",            "C5",  false },
		{ "AiMixedFlood",              "VP64_AI_MIXED_FLOOD",               "C5",  false },
		{ "AiParallelArmyPaths",       "VP64_AI_PARALLEL_ARMY_PATHS",       "C6",  true  },
		{ "AiThreatRosters",           "VP64_AI_THREAT_ROSTERS",            "C7a", false },
		{ "AiDangerFirstReach",        "VP64_AI_DANGER_FIRST_REACH",        "C7a", false },
		{ "AiSightFastPass",           "VP64_AI_SIGHT_FAST_PASS",           "C7a", true  },
		{ "AiDiploShortcuts",          "VP64_AI_DIPLO_SHORTCUTS",           "C7b", false },
		{ "AiSettleShortcut",          "VP64_AI_SETTLE_SHORTCUT",           "C7b", false },
		{ "AiBuildingShortcuts",       "VP64_AI_BUILDING_SHORTCUTS",        "C7b", false },
		{ "AiReligionPassiveSkip",     "VP64_AI_RELIGION_PASSIVE_SKIP",     "C7b", false },
		{ "AiMissionShortlist",        "VP64_AI_MISSION_SHORTLIST",         "C7b", false },
		{ "AiDirectConnections",       "VP64_AI_DIRECT_CONNECTIONS",        "C7b", false },
		{ "SaveWriteBlocks",           "VP64_SAVE_WRITE_BLOCKS",            "C8",  false },
		{ "TacticalYieldZero",         "VP64_TACTICAL_YIELD_ZERO",          "C10", false },
	};
	const char* const s_szLanesEnv = "VP64_AI_WORKER_THREADS";	// [Performance] AiWorkerThreads after 5645

	// ticket 5645 points these two readers at VP64Options.ini [Performance] (the environment stays as the tests' way)
	bool ReadSwitch(const char* szName)
	{
		char szValue[16] = {};
		const DWORD n = GetEnvironmentVariableA(szName, szValue, sizeof(szValue));
		if (n == 0 || n >= sizeof(szValue))
			return false;
		return strcmp(szValue, "1") == 0 || _stricmp(szValue, "on") == 0;
	}

	int ReadLanes()
	{
		char szValue[16] = {};
		const DWORD n = GetEnvironmentVariableA(s_szLanesEnv, szValue, sizeof(szValue));
		if (n == 0 || n >= sizeof(szValue))
			return 0;
		char* pEnd = NULL;
		const long lValue = strtol(szValue, &pEnd, 10);
		if (pEnd == szValue || *pEnd != '\0' || lValue < 0 || lValue > MaxLanes)
			return 0;	// invalid means off (the build: 8 lanes)
		return static_cast<int>(lValue);
	}

	struct Keys
	{
		bool abOn[NUM_ITEMS];
		int iLanes;
		Keys() : iLanes(ReadLanes())
		{
			for (int i = 0; i < NUM_ITEMS; ++i)
				abOn[i] = ReadSwitch(s_akItems[i].szEnv);
		}
	};

	const Keys& TheKeys()
	{
		static const Keys s_kKeys;
		return s_kKeys;
	}
}

const ItemInfo& Info(Item eItem)
{
	return s_akItems[eItem];
}

bool KeyOn(Item eItem)
{
	return eItem >= 0 && eItem < NUM_ITEMS && TheKeys().abOn[eItem];
}

int Lanes()
{
	return TheKeys().iLanes;
}

// ---------------------------------------------------------------------------------------------------------------------
// executor (the build's LabCpu, reworked)
Report::Report() : lanes(0), completed(0), helperJobs(0), helperLanes(0), caller(0), ok(false), microseconds(0)
{
	for (int i = 0; i < MaxLanes - 1; ++i)
		helperIds[i] = 0;
}

namespace
{
	// test counters (VP64_MT_AI_DIR); changed only by the thread that holds the dispatch gate
	struct Counters
	{
		long long batches, jobs, helperJobs, background, failed, refused, pools, stops, stopsRefused;
		Counters() : batches(0), jobs(0), helperJobs(0), background(0), failed(0), refused(0), pools(0), stops(0), stopsRefused(0) {}
	};
	Counters s_kCounters;

	volatile LONG cpuGateOwner = 0;		// the thread that dispatches now (one at a time)
	volatile LONG cpuAsyncOwner = 0;	// the thread that owns the background ticket
	volatile LONG cpuShut = 0;			// set by a refused stop: no more work
	thread_local int t_iInJob = 0;		// > 0 while this thread runs a job of the executor (any lane)

	bool isCurrentCpuAsyncOwner()
	{
		return static_cast<DWORD>(InterlockedCompareExchange(&cpuAsyncOwner, 0, 0)) == GetCurrentThreadId();
	}

	struct CpuDispatchGate
	{
		bool owns;
		explicit CpuDispatchGate(bool bWait = false) : owns(false)
		{
			const LONG self = static_cast<LONG>(GetCurrentThreadId());
			for (;;)
			{
				const LONG previous = InterlockedCompareExchange(&cpuGateOwner, self, 0);
				owns = previous == 0;
				if (owns || !bWait || previous == self)
					break;
				SwitchToThread();
			}
		}
		~CpuDispatchGate()
		{
			if (owns)
				InterlockedExchange(&cpuGateOwner, 0);
		}
	};

	enum CpuRole { CpuForeground, CpuBackground };

	struct CpuWork
	{
		void* context;
		Task fn;
		int count;
		CpuRole role;
		volatile LONG cursor, error, cancelled;
		CpuWork(void* context_, Task fn_, int count_, CpuRole role_) :
			context(context_), fn(fn_), count(count_), role(role_), cursor(-1), error(0), cancelled(0) {}
	};

	struct CpuLane
	{
		PTP_WORK ticket;
		CpuWork* work;
		int index, completed;
		DWORD thread;
		CpuLane() : ticket(NULL), work(NULL), index(0), completed(0), thread(0) {}
		void reset(CpuWork& batch, int lane)
		{
			work = &batch;
			index = lane;
			completed = 0;
			thread = 0;
		}
		// jobs are claimed in index order from one shared cursor; job j writes only its own slot
		void process()
		{
			thread = GetCurrentThreadId();
			++t_iInJob;
			try
			{
				for (;;)
				{
					if (work->role == CpuBackground && InterlockedCompareExchange(&work->cancelled, 0, 0))
						break;
					const unsigned long j = static_cast<unsigned long>(InterlockedIncrement(&work->cursor));
					if (j >= static_cast<unsigned long>(work->count))
						break;
					work->fn(work->context, static_cast<int>(j), index);
					++completed;
				}
			}
			catch (...)
			{
				InterlockedExchange(&work->error, 1);
			}
			--t_iInJob;
		}
		static VOID CALLBACK entry(PTP_CALLBACK_INSTANCE, void* arg, PTP_WORK)
		{
			static_cast<CpuLane*>(arg)->process();
		}
	};

	void collectCpuLane(CpuLane& lane, bool bHelper, Report& report)
	{
		report.completed += lane.completed;
		if (bHelper && lane.completed && report.helperLanes < MaxLanes - 1)
		{
			report.helperJobs += lane.completed;
			report.helperIds[report.helperLanes++] = lane.thread;
		}
		lane.work = NULL;
	}

	struct CpuPool
	{
		PTP_POOL pool;
		TP_CALLBACK_ENVIRON env;
		CpuLane lanes[MaxLanes];
		int reserved;
		CpuPool() : pool(CreateThreadpool(NULL)), reserved(0)
		{
			InitializeThreadpoolEnvironment(&env);
			if (pool)
			{
				SetThreadpoolThreadMaximum(pool, MaxLanes - 1);
				SetThreadpoolCallbackPool(&env, pool);
			}
		}
		~CpuPool()
		{
			for (int i = 1; i < MaxLanes; ++i)
			{
				if (lanes[i].ticket)
				{
					WaitForThreadpoolWorkCallbacks(lanes[i].ticket, FALSE);
					CloseThreadpoolWork(lanes[i].ticket);
				}
			}
			DestroyThreadpoolEnvironment(&env);
			if (pool)
				CloseThreadpool(pool);
		}
		bool reserve(int helpers)
		{
			if (!pool)
				return false;
			if (helpers > reserved)
			{
				if (!SetThreadpoolThreadMinimum(pool, static_cast<DWORD>(helpers)))
					return false;
				reserved = helpers;
			}
			return true;
		}
		bool prepareForeground(int n)
		{
			if (!reserve(n - 1))
				return false;
			for (int i = 1; i < n; ++i)
			{
				if (!lanes[i].ticket)
				{
					lanes[i].ticket = CreateThreadpoolWork(CpuLane::entry, &lanes[i], &env);
					if (!lanes[i].ticket)
						return false;
				}
			}
			return true;
		}
		bool run(CpuWork& work, int n, Report& report, void* ownerContext, OwnerTask ownerFn)
		{
			if (!prepareForeground(n))
				return false;
			for (int i = 0; i < n; ++i)
				lanes[i].reset(work, i);
			// nothing is allocated after the first job is published
			for (int i = 1; i < n; ++i)
				SubmitThreadpoolWork(lanes[i].ticket);
			// the owner callback and its context stay on this stack; always drain, even when it fails
			if (ownerFn)
			{
				try
				{
					ownerFn(ownerContext);
				}
				catch (...)
				{
					InterlockedExchange(&work.error, 1);
				}
			}
			lanes[0].process();
			// Every job is claimed by now (or a job failed here and the batch is void), so a helper that has not started has
			// nothing to do: TRUE drops it and waits for the running ones only. With FALSE a batch on a busy machine waited for
			// helpers that got no core. Not so in AsyncTicket::State::drain: there the caller runs no jobs. Keep the two apart.
			for (int i = 1; i < n; ++i)
				WaitForThreadpoolWorkCallbacks(lanes[i].ticket, TRUE);
			for (int i = 0; i < n; ++i)
				collectCpuLane(lanes[i], i != 0, report);
			return !work.error && report.completed == work.count;
		}
	};

	CpuPool* cpuPool = NULL;

	CpuPool* thePool()
	{
		if (!cpuPool)
		{
			cpuPool = new CpuPool;
			++s_kCounters.pools;
		}
		return cpuPool;
	}

	// one lane: every job on the calling thread in index order, no thread pool
	bool runSerial(CpuWork& work, Report& report)
	{
		CpuLane lane;
		lane.reset(work, 0);
		lane.process();
		collectCpuLane(lane, false, report);
		return !work.error && report.completed == work.count;
	}

	int clampCpuLanes(int requested)
	{
		return (std::max)(1, (std::min)(static_cast<int>(MaxLanes), requested));
	}

	long long elapsedMicroseconds(const LARGE_INTEGER& begin)
	{
		LARGE_INTEGER end, frequency;
		QueryPerformanceCounter(&end);
		QueryPerformanceFrequency(&frequency);
		return frequency.QuadPart ? (end.QuadPart - begin.QuadPart) * 1000000 / frequency.QuadPart : 0;
	}

	void countBatch(int jobs, const Report& report)
	{
		++s_kCounters.batches;
		s_kCounters.jobs += jobs;
		s_kCounters.helperJobs += report.helperJobs;
		if (!report.ok)
			++s_kCounters.failed;
	}

	void writeCounters(const char* szEvent)
	{
		char szDir[MAX_PATH] = {};
		const DWORD n = GetEnvironmentVariableA("VP64_MT_AI_DIR", szDir, sizeof(szDir));
		if (n == 0 || n >= sizeof(szDir))
			return;
		char szPath[MAX_PATH + 64] = {};
		_snprintf_s(szPath, sizeof(szPath), _TRUNCATE, "%s\\VP64MtAi-%lu.txt", szDir, static_cast<unsigned long>(GetCurrentProcessId()));
		FILE* pFile = NULL;
		if (fopen_s(&pFile, szPath, "a") != 0 || pFile == NULL)
			return;
		fprintf(pFile, "%s lanes %d keys", szEvent, Lanes());
		for (int i = 0; i < NUM_ITEMS; ++i)
		{
			if (KeyOn(static_cast<Item>(i)))
				fprintf(pFile, " %s", s_akItems[i].szKey);
		}
		const Counters& c = s_kCounters;
		fprintf(pFile, " | batches %lld jobs %lld helper_jobs %lld background %lld failed %lld refused %lld pools %lld stops %lld stops_refused %lld shut %d\n",
			c.batches, c.jobs, c.helperJobs, c.background, c.failed, c.refused, c.pools, c.stops, c.stopsRefused,
			InterlockedCompareExchange(&cpuShut, 0, 0) ? 1 : 0);
		fclose(pFile);
	}

	bool isShut()
	{
		return InterlockedCompareExchange(&cpuShut, 0, 0) != 0;
	}
}

struct AsyncTicket::State
{
	AsyncTicket& ticket;
	const DWORD owner;
	const int totalLanes, helpers;
	CpuWork work;
	CpuLane lanes[MaxLanes - 1];

	State(AsyncTicket& ticket_, int jobs, void* context, Task fn, int totalLanes_, int helpers_) :
		ticket(ticket_), owner(GetCurrentThreadId()), totalLanes(totalLanes_), helpers(helpers_),
		work(context, fn, jobs, CpuBackground) {}
	~State()
	{
		// a failed setup closes unsubmitted work; every other path drains first
		for (int i = 0; i < helpers; ++i)
		{
			if (lanes[i].ticket)
				CloseThreadpoolWork(lanes[i].ticket);
		}
	}
	bool prepare()
	{
		if (!cpuPool->reserve(totalLanes - 1) || !cpuPool->prepareForeground(totalLanes - helpers))
			return false;
		for (int i = 0; i < helpers; ++i)
		{
			lanes[i].reset(work, i);
			lanes[i].ticket = CreateThreadpoolWork(CpuLane::entry, &lanes[i], &cpuPool->env);
			if (!lanes[i].ticket)
				return false;
		}
		return true;
	}
	void submit()
	{
		for (int i = 0; i < helpers; ++i)
			SubmitThreadpoolWork(lanes[i].ticket);
	}
	// waits for every callback (a cancel also drops the callbacks that have not started); safe from any thread
	void drain(bool bCancel, Report& report)
	{
		if (bCancel)
			InterlockedExchange(&work.cancelled, 1);
		// a join keeps FALSE, other than CpuPool::run: the owner runs no jobs of this batch, so dropping a helper that has
		// not started would lose the jobs it was to do
		for (int i = 0; i < helpers; ++i)
			WaitForThreadpoolWorkCallbacks(lanes[i].ticket, bCancel ? TRUE : FALSE);
		report.caller = owner;
		report.lanes = helpers;
		for (int i = 0; i < helpers; ++i)
			collectCpuLane(lanes[i], true, report);
		report.ok = !bCancel && !work.error && report.completed == work.count;
	}
};

AsyncTicket::State* AsyncTicket::active_ = NULL;

AsyncTicket::AsyncTicket() : state_(NULL) {}

AsyncTicket::~AsyncTicket()
{
	if (!state_)
		return;
	// An active ticket is drained before its caller's context goes. The build aborted the process when this ran on
	// another thread than Begin's or without the gate; draining is safe from any thread, so it drains in every case.
	CpuDispatchGate guard(true);
	State* state = state_;
	if (!state)
		return;	// Stop closed it meanwhile
	Report report;
	state->drain(false, report);
	if (active_ == state)
		active_ = NULL;
	InterlockedExchange(&cpuAsyncOwner, 0);
	state_ = NULL;
	delete state;
}

int ForegroundLanes(int iRequested)
{
	CpuDispatchGate guard;
	if (!guard.owns)
		return 1;
	const AsyncTicket::State* background = AsyncTicket::active_;
	if (!background)
		return clampCpuLanes(iRequested);
	if (background->owner != GetCurrentThreadId())
		return 1;
	return (std::min)(clampCpuLanes(iRequested), background->totalLanes - background->helpers);
}

bool Run(const char* szKind, int iTurn, int iPlayer, int iJobs, void* pContext, Task fn, int iRequested, Report& kReport)
{
	(void)iTurn;
	(void)iPlayer;
	kReport = Report();
	CpuDispatchGate guard;
	if (!guard.owns || iJobs <= 0 || !fn || !szKind)
		return false;
	if (isShut())
	{
		++s_kCounters.refused;
		return false;
	}
	AsyncTicket::State* background = AsyncTicket::active_;
	kReport.caller = GetCurrentThreadId();
	if (background && background->owner != kReport.caller)
	{
		++s_kCounters.refused;
		return false;
	}
	int lanes = clampCpuLanes(iRequested);
	if (background)
		lanes = (std::min)(lanes, background->totalLanes - background->helpers);
	kReport.lanes = (std::min)(iJobs, lanes);
	LARGE_INTEGER begin;
	QueryPerformanceCounter(&begin);
	try
	{
		CpuWork work(pContext, fn, iJobs, CpuForeground);
		if (kReport.lanes <= 1)
			kReport.ok = runSerial(work, kReport);
		else
			kReport.ok = thePool()->run(work, kReport.lanes, kReport, NULL, NULL);
	}
	catch (...)
	{
		kReport.ok = false;
	}
	kReport.microseconds = elapsedMicroseconds(begin);
	countBatch(iJobs, kReport);
	return kReport.ok;
}

OwnerResult RunWithOwner(const char* szKind, int iTurn, int iPlayer, int iJobs, void* pContext, Task fn,
	int iRequested, Report& kReport, void* pOwnerContext, OwnerTask ownerFn)
{
	(void)iTurn;
	(void)iPlayer;
	kReport = Report();
	CpuDispatchGate guard;
	// refused before dispatch; an ordinary Run handles the background owner's budget
	if (!guard.owns || InterlockedCompareExchange(&cpuAsyncOwner, 0, 0) != 0 || !szKind || !fn ||
		!ownerFn || iJobs < 2 || iRequested < 2 || iRequested > MaxLanes)
		return OWNER_UNAVAILABLE;
	if (isShut())
	{
		++s_kCounters.refused;
		return OWNER_UNAVAILABLE;
	}
	kReport.caller = GetCurrentThreadId();
	kReport.lanes = (std::min)(iJobs, iRequested);
	LARGE_INTEGER begin;
	QueryPerformanceCounter(&begin);
	try
	{
		CpuWork work(pContext, fn, iJobs, CpuForeground);
		kReport.ok = thePool()->run(work, kReport.lanes, kReport, pOwnerContext, ownerFn);
	}
	catch (...)
	{
		kReport.ok = false;
	}
	kReport.microseconds = elapsedMicroseconds(begin);
	countBatch(iJobs, kReport);
	return kReport.ok ? OWNER_COMPLETE : OWNER_FAILED;
}

bool Begin(AsyncTicket& kTicket, const char* szKind, int iTurn, int iPlayer, int iJobs, void* pContext, Task fn,
	int iTotalLanes, int iBackgroundHelpers)
{
	(void)iTurn;
	(void)iPlayer;
	CpuDispatchGate guard;
	if (!guard.owns || AsyncTicket::active_ || kTicket.state_ || !szKind || !fn || iJobs <= 0 ||
		iTotalLanes < 2 || iTotalLanes > MaxLanes || iBackgroundHelpers <= 0)
		return false;
	if (isShut())
	{
		++s_kCounters.refused;
		return false;
	}
	const int helpers = (std::min)(iJobs, (std::min)(iBackgroundHelpers, iTotalLanes - 1));
	AsyncTicket::State* state = NULL;
	try
	{
		thePool();
		state = new AsyncTicket::State(kTicket, iJobs, pContext, fn, iTotalLanes, helpers);
		if (!state->prepare())
		{
			delete state;
			return false;
		}
	}
	catch (...)
	{
		delete state;
		return false;
	}
	AsyncTicket::active_ = kTicket.state_ = state;
	InterlockedExchange(&cpuAsyncOwner, static_cast<LONG>(state->owner));
	++s_kCounters.background;
	state->submit();
	return true;
}

bool Join(AsyncTicket& kTicket, Report& kReport)
{
	kReport = Report();
	if (!isCurrentCpuAsyncOwner())
		return false;
	CpuDispatchGate guard(true);
	if (!guard.owns)
		return false;
	AsyncTicket::State* state = AsyncTicket::active_;
	if (!state || &state->ticket != &kTicket || state->owner != GetCurrentThreadId())
		return false;
	state->drain(false, kReport);
	AsyncTicket::active_ = kTicket.state_ = NULL;
	InterlockedExchange(&cpuAsyncOwner, 0);
	countBatch(state->work.count, kReport);
	delete state;
	return kReport.ok;
}

bool OnWorkerThread()
{
	return t_iInJob > 0;
}

bool Stop()
{
	// From inside a job the gate is held by the batch that runs it (waiting would never end) and that batch's inputs
	// are alive: refuse, shut the executor (callers fall back to stock) and go on. The build aborted the process here.
	if (OnWorkerThread())
	{
		InterlockedExchange(&cpuShut, 1);
		++s_kCounters.stopsRefused;
		writeCounters("stop-refused");
		return false;
	}
	CpuDispatchGate guard(true);
	if (!guard.owns)
	{
		InterlockedExchange(&cpuShut, 1);
		++s_kCounters.stopsRefused;
		writeCounters("stop-refused");
		return false;
	}
	AsyncTicket::State* state = AsyncTicket::active_;
	if (state)
	{
		Report report;
		state->drain(true, report);
		AsyncTicket::active_ = NULL;
		state->ticket.state_ = NULL;
		InterlockedExchange(&cpuAsyncOwner, 0);
		delete state;
	}
	delete cpuPool;
	cpuPool = NULL;
	++s_kCounters.stops;
	writeCounters("stop");
	return true;
}

#if !defined(VP64_MT_AI_HOST_TEST)
bool Guard()
{
	return !MOD_CORE_DEBUGGING && CvGame::IsGameCoreUpdate() && !GC.getGame().isGameMultiPlayer();
}

bool ItemOn(Item eItem)
{
	if (!KeyOn(eItem))
		return false;
	if (s_akItems[eItem].bThreaded && Lanes() == 0)
		return false;
	return Guard();
}
#endif
#if !defined(VP64_MT_AI_HOST_TEST)
// ---------------------------------------------------------------------------------------------------------------------
// the hooks (VP64MtAiHooks.h, ticket 5892): CvGame::uninit reaches Stop only through this pointer, published at load
// only when the lanes, an item's key or the test counters folder is set
// (A2: a constructor function, not an object with a dynamic initializer, so CvGame.cpp's static initializer stays as it was)
namespace
{
	__attribute__((constructor)) void InstallStopHook()
	{
		bool bOn = Lanes() > 0;
		for (int i = 0; i < NUM_ITEMS && !bOn; ++i)
			bOn = KeyOn((Item)i);
		if (!bOn)
		{
			char szDir[MAX_PATH] = {};
			const DWORD n = GetEnvironmentVariableA("VP64_MT_AI_DIR", szDir, sizeof(szDir));
			bOn = n != 0 && n < sizeof(szDir);
		}
		if (bOn)
			VP64MtAiHooks::g_pfnStop = &Stop;
	}
}
#endif
}

#if !defined(VP64_MT_AI_HOST_TEST)
namespace VP64MtAiHooks
{
	volatile StopFn g_pfnStop = NULL;

	// CvGame::uninit's hook (noinline: uninit keeps one call here, as it had to VP64MtAi::Stop)
	VP64_MT_AI_HOOK bool Stop()
	{
		const StopFn pfnStop = g_pfnStop;
		return pfnStop ? pfnStop() : true;
	}
}
#endif
