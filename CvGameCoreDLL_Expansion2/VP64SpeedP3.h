// VP64SpeedP3.h: the tactical-AI package of the x64 speedup work (c5-64bit-patch, tickets 4809 and 5321, epics 0504/0562).
// x64 fork only. Include it ONLY inside `#if defined(VP64_SPEED_P3)`: with the define off it must not be seen.
//
// Items (research/08-performance/speedup-p3-tactical.md): TA14 (the unread citadel scan skipped, its one side effect
// replayed), MB2 (the simulation pools keep their buffers across a player change, under a cap), A5 (the camp search
// skipped when no revealed, embark-free route joins the unit to the camp), and on VP 5.5 MB1, TA2, TA17 and VX4's
// plot-score copies (section 7 of the note).
//
// Defines:
//   VP64_SPEED_P3                the package (product form: no file, no lock)
//   VP64_SPEED_P3_STATS          the counters (VP64SpeedTotals.csv through VP64SpeedVerify.h's logger) and MB2's row
//                                file VP64P3Mb2.csv; any verify, spoil, diagnosis or exercise define below implies it
//   VP64_SPEED_P3_VERIFY         every kept or skipped answer is compared with the original, which is played
//   VP64_SPEED_P3_SPOIL=<n>      the negative control: the n-th fast answer made wrong (a verify run must catch it)
//   VP64_SPEED_P3_SPOIL_EVERY=<n> every n-th fast answer wrong, verify off (the identity job's negative test)
//   VP64_SPEED_P3_DIAG           (verify builds) the path behind a wrong A5 skip, plot by plot
//   VP64_SPEED_P3_TA14_FORCE_DIRTY=<n> exercise of TA14's guard: every n-th first scan finds the map dirty
//   VP64_SPEED_P3_MB2_CAP_MB=<n> MB2's cap on the tactical pool's kept buffers, MiB (source default below)
#pragma once
#ifndef VP64_SPEED_P3_H
#define VP64_SPEED_P3_H

#include "VP64SpeedVerify.h"

#if defined(VP64_SPEED_P3_STATS) || defined(VP64_SPEED_P3_VERIFY) || defined(VP64_SPEED_P3_SPOIL) || \
	defined(VP64_SPEED_P3_SPOIL_EVERY) || defined(VP64_SPEED_P3_DIAG) || defined(VP64_SPEED_P3_TA14_FORCE_DIRTY)
#  define VP64_SPEED_P3_STATS_ON 1
#  define VP64_P3_COUNT(pkg, site) VP64_SPEED_CHECK(pkg, site, 0, 0)
#else
#  define VP64_SPEED_P3_STATS_ON 0
#  define VP64_P3_COUNT(pkg, site) ((void)0)
#endif

// MB2's cap, MiB (32 until 2026-11-19: 16 cost no measurable time on H and kept 5.6 MB less, speedup-p3-tactical.md
// 6.5). The user's define is read here and never defined by this header, so VP64SpeedInfo.txt (VP64SpeedVerify.h) can
// tell a -D value from the source default in every translation unit.
#if defined(VP64_SPEED_P3_MB2_CAP_MB)
#  define VP64P3_MB2_CAP_MIB (VP64_SPEED_P3_MB2_CAP_MB)
#else
#  define VP64P3_MB2_CAP_MIB 16
#endif

#endif // VP64_SPEED_P3_H
