// VP64MtAiC7b.inl: child C7b of the "VP64 Multithreaded AI" port (c5-64bit-patch ticket 5639), included at the end of
// CvGame.cpp inside `#if defined(VP64_MT_AI_C7B)`: the sites' item table, the verify switch and the test counters.
// What the items do, where they came from and why they cannot change a game: VP64MtAiC7b.h.

namespace VP64MtAiC7b
{
	struct SiteInfo
	{
		const char* szName;
		VP64MtAi::Item eItem;
	};

	static const SiteInfo s_akSites[NUM_SITES] =
	{
		{ "diplo_war_allies",		VP64MtAi::ITEM_DIPLO_SHORTCUTS },
		{ "diplo_rank",				VP64MtAi::ITEM_DIPLO_SHORTCUTS },
		{ "diplo_extra",			VP64MtAi::ITEM_DIPLO_SHORTCUTS },
		{ "settle_skip",			VP64MtAi::ITEM_SETTLE_SHORTCUT },
		{ "settle_landmass",		VP64MtAi::ITEM_SETTLE_SHORTCUT },
		{ "settle_extra",			VP64MtAi::ITEM_SETTLE_SHORTCUT },
		{ "building_prereq",		VP64MtAi::ITEM_BUILDING_SHORTCUTS },
		{ "building_great_work",	VP64MtAi::ITEM_BUILDING_SHORTCUTS },
		{ "building_purchase",		VP64MtAi::ITEM_BUILDING_SHORTCUTS },
		{ "building_extra",			VP64MtAi::ITEM_BUILDING_SHORTCUTS },
		{ "religion_passive",		VP64MtAi::ITEM_RELIGION_PASSIVE_SKIP },
		{ "religion_extra",			VP64MtAi::ITEM_RELIGION_PASSIVE_SKIP },
		{ "mission_shortlist",		VP64MtAi::ITEM_MISSION_SHORTLIST },
		{ "mission_extra",			VP64MtAi::ITEM_MISSION_SHORTLIST },
		{ "direct_connections",		VP64MtAi::ITEM_DIRECT_CONNECTIONS },
		{ "direct_extra",			VP64MtAi::ITEM_DIRECT_CONNECTIONS },
	};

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
		static const bool s_bVerify = ReadSwitch("VP64_MT_AI_C7B_VERIFY");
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
			const DWORD n = GetEnvironmentVariableA("VP64_MT_AI_C7B_DIR", szDir, sizeof(szDir));
			if (n == 0 || n >= sizeof(szDir))
				return;
			_snprintf_s(szPath, sizeof(szPath), _TRUNCATE, "%s\\VP64MtAiC7b-%lu.txt", szDir, (unsigned long)GetCurrentProcessId());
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
			if (strcmp(VP64MtAi::Info(eItem).szChild, "C7b") == 0)
				fprintf(pFile, " %s %d", VP64MtAi::Info(eItem).szKey, VP64MtAi::KeyOn(eItem) ? 1 : 0);
		}
		fprintf(pFile, "\nverify %d\n", Verify() ? 1 : 0);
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
}
