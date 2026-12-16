// VP64MtAiC10.inl: child C10 of the "VP64 Multithreaded AI" port (c5-64bit-patch ticket 5642), included at the end of
// CvTacticalAI.cpp inside `#if defined(VP64_MT_AI_C10)`. What it does, where it came from and why it cannot change a
// game: VP64MtAiC10.h.

namespace VP64MtAiC10
{
	static bool ReadSwitch(const char* szName)
	{
		char szValue[16] = {};
		const DWORD n = GetEnvironmentVariableA(szName, szValue, sizeof(szValue));
		if (n == 0 || n >= sizeof(szValue))
			return false;
		return strcmp(szValue, "1") == 0 || _stricmp(szValue, "on") == 0;
	}

	bool KeyOn()
	{
		static const bool s_bOn = ReadSwitch("VP64_TACTICAL_YIELD_ZERO");
		return s_bOn;
	}

	// [site][0] slept 1 ms (stock), [site][1] slept 0 ms
	static long long s_aiYields[NUM_SITES][2] = {};

	// VP64_MT_AI_C10_DIR (tests only): the counters go to <dir>/VP64MtAiC10-<pid>.txt, rewritten at most once a second
	// while they change and at unload. The server ends with TerminateProcess, which runs no static destructor of the
	// DLL, so the unload write alone never happens there.
	struct ReportDir
	{
		char szPath[MAX_PATH + 64];
		ReportDir()
		{
			szPath[0] = 0;
			char szDir[MAX_PATH] = {};
			const DWORD n = GetEnvironmentVariableA("VP64_MT_AI_C10_DIR", szDir, sizeof(szDir));
			if (n == 0 || n >= sizeof(szDir))
				return;
			_snprintf_s(szPath, sizeof(szPath), _TRUNCATE, "%s\\VP64MtAiC10-%lu.txt", szDir, (unsigned long)GetCurrentProcessId());
		}
	};

	static const char* ReportPath()
	{
		static const ReportDir s_kDir;
		return s_kDir.szPath[0] ? s_kDir.szPath : NULL;
	}

	static void WriteReport()
	{
		const char* szPath = ReportPath();
		if (!szPath)
			return;
		FILE* pFile = NULL;
		if (fopen_s(&pFile, szPath, "w") != 0 || pFile == NULL)
			return;
		static const char* const aszSite[NUM_SITES] = { "assignments", "support" };
		fprintf(pFile, "key TacticalYieldZero %d\n", KeyOn() ? 1 : 0);
		for (int i = 0; i < NUM_SITES; i++)
			fprintf(pFile, "site %s sleep1 %lld sleep0 %lld\n", aszSite[i], s_aiYields[i][0], s_aiYields[i][1]);
		fclose(pFile);
	}

	static void MaybeWriteReport()
	{
		if (!ReportPath())
			return;
		static ULONGLONG s_uLast = 0;
		const ULONGLONG uNow = GetTickCount64();
		if (s_uLast != 0 && uNow - s_uLast < 1000)
			return;
		s_uLast = uNow;
		WriteReport();
	}

	unsigned long YieldMs(Site eSite)
	{
		const bool bZero = KeyOn() && !MOD_CORE_DEBUGGING && CvGame::IsGameCoreUpdate() && !GC.getGame().isGameMultiPlayer();
		s_aiYields[eSite][bZero ? 1 : 0]++;
		MaybeWriteReport();
		return bZero ? 0 : 1;
	}

	struct Report
	{
		~Report()
		{
			WriteReport();
		}
	};
	static Report s_kReport;
}
