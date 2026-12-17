// VP64MtAiC7a.inl: child C7a of the "VP64 Multithreaded AI" port (c5-64bit-patch ticket 5638), included at the end of
// CvGame.cpp inside `#if defined(VP64_MT_AI_C7A)`: the sites' item table, the verify switch, the test counters and the
// per-update scope. What the items do, where they came from and why they cannot change a game: VP64MtAiC7a.h.

namespace VP64MtAiC7a
{
	struct SiteInfo
	{
		const char* szName;
		VP64MtAi::Item eItem;
	};

	static const SiteInfo s_akSites[NUM_SITES] =
	{
		{ "threat_roster",		VP64MtAi::ITEM_THREAT_ROSTERS },
		{ "threat_ring",		VP64MtAi::ITEM_THREAT_ROSTERS },
		{ "threat_extra",		VP64MtAi::ITEM_THREAT_ROSTERS },
		{ "danger_first",		VP64MtAi::ITEM_DANGER_FIRST_REACH },
		{ "danger_fog",			VP64MtAi::ITEM_DANGER_FIRST_REACH },
		{ "danger_extra",		VP64MtAi::ITEM_DANGER_FIRST_REACH },
		{ "sight_pass",			VP64MtAi::ITEM_SIGHT_FAST_PASS },
		{ "sight_apply",		VP64MtAi::ITEM_SIGHT_FAST_PASS },
		{ "sight_fallback",		VP64MtAi::ITEM_SIGHT_FAST_PASS },
	};

	// written on the game core's thread only (the sight pass's jobs count nothing)
	static long long s_aiStats[NUM_SITES][NUM_STATS] = {};

	VP64MtAi::Item SiteItem(Site eSite)
	{
		return s_akSites[eSite].eItem;
	}

	bool On(Site eSite)
	{
		if (!VP64MtAi::ItemOn(s_akSites[eSite].eItem))
			return false;
		s_aiStats[eSite][STAT_CALLS]++;
		return true;
	}

	static bool ReadSwitch(const char* szName)
	{
		char szValue[16] = {};
		const DWORD n = GetEnvironmentVariableA(szName, szValue, sizeof(szValue));
		if (n == 0 || n >= sizeof(szValue))
			return false;
		return strcmp(szValue, "1") == 0 || _stricmp(szValue, "on") == 0;
	}

	bool Verify()
	{
		static const bool s_bVerify = ReadSwitch("VP64_MT_AI_C7A_VERIFY");
		return s_bVerify;
	}

	void Count(Site eSite, Stat eStat, long long iAmount)
	{
		s_aiStats[eSite][eStat] += iAmount;
	}

	struct ReportDir
	{
		char szPath[MAX_PATH + 64];
		ReportDir()
		{
			szPath[0] = 0;
			char szDir[MAX_PATH] = {};
			const DWORD n = GetEnvironmentVariableA("VP64_MT_AI_C7A_DIR", szDir, sizeof(szDir));
			if (n == 0 || n >= sizeof(szDir))
				return;
			_snprintf_s(szPath, sizeof(szPath), _TRUNCATE, "%s\\VP64MtAiC7a-%lu.txt", szDir, (unsigned long)GetCurrentProcessId());
		}
	};

	static const char* ReportPath()
	{
		static const ReportDir s_kDir;
		return s_kDir.szPath[0] ? s_kDir.szPath : NULL;
	}

	void Flush()
	{
		const char* szPath = ReportPath();
		if (!szPath)
			return;
		FILE* pFile = NULL;
		if (fopen_s(&pFile, szPath, "w") != 0 || pFile == NULL)
			return;
		fprintf(pFile, "keys");
		for (int i = 0; i < VP64MtAi::NUM_ITEMS; i++)
		{
			const VP64MtAi::Item eItem = (VP64MtAi::Item)i;
			if (strcmp(VP64MtAi::Info(eItem).szChild, "C7a") == 0)
				fprintf(pFile, " %s %d", VP64MtAi::Info(eItem).szKey, VP64MtAi::KeyOn(eItem) ? 1 : 0);
		}
		fprintf(pFile, "\nlanes %d\nverify %d\n", VP64MtAi::Lanes(), Verify() ? 1 : 0);
		for (int i = 0; i < NUM_SITES; i++)
			fprintf(pFile, "site %s calls %lld taken %lld compared %lld mismatches %lld\n", s_akSites[i].szName,
				s_aiStats[i][STAT_CALLS], s_aiStats[i][STAT_TAKEN], s_aiStats[i][STAT_COMPARED], s_aiStats[i][STAT_MISMATCHES]);
		fclose(pFile);
	}

	void MaybeFlush()
	{
		if (!ReportPath())
			return;
		static ULONGLONG s_uLast = 0;
		const ULONGLONG uNow = GetTickCount64();
		if (s_uLast != 0 && uNow - s_uLast < 1000)
			return;
		s_uLast = uNow;
		Flush();
	}

	// the items' per-update calls go here
	UpdateScope::UpdateScope()
	{
		MaybeFlush();
		void DangerFirstBegin(); // G12 (VP64MtAiC7aDanger.h, defined with CvDangerPlots.cpp): the first reach's frame
		DangerFirstBegin();
	}

	UpdateScope::~UpdateScope()
	{
		void DangerFirstEnd(); // G12: the first reach's kept reaches go
		DangerFirstEnd();
	}
}
