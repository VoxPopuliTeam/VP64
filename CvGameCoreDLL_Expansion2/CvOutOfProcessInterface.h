#pragma once

#ifndef CV_OUT_OF_PROCESS_INTERFACE_H
#define CV_OUT_OF_PROCESS_INTERFACE_H

// The version of the contract between this DLL and the 64-bit host that loads it in its own process (the build with
// VP_OUT_OF_PROCESS). The host is built against this header and refuses to compile when the number differs from the
// one it expects; at run time it reads the number through the export DllGetOutOfProcessInterfaceVersion and refuses
// to load a DLL with another number.
//
// Raise it by one whenever a change on the DLL side would make a host built for the old number misbehave:
// - the export DllGetGameContext or any interface the host calls through (the ICv* classes and their virtual tables);
// - the functions this DLL imports from the game database and Lua libraries, whose import slots the host rewrites;
// - the shape of a failed check (the call before the ud2) that the host decodes into its error report;
// - what the DLL does under VP_OUT_OF_PROCESS, and the widths of what it writes into saves.
// A change on the host's side alone does not raise it. The 32-bit build does not use this header.
//
// Version 2 adds the export DllSyncUnitSight below. A host may accept a version 1 DLL and do without it.
#define VP_OUT_OF_PROCESS_INTERFACE_VERSION 2

// DllSyncUnitSight (version 2, CvDllUnit.cpp): moves a unit's sight when a received multiplayer sync check has
// written the unit's own variables (its position, embarked state or promotions) without CvUnit::setXY, which is
// what keeps the team's visibility counts in step with the unit everywhere else.
//   int DllSyncUnitSight(ICvUnit1* pUnit, int iStep, int* piState, int iStateInts)
// The host calls it twice around the write, with the same state array of VP_SYNC_UNIT_SIGHT_STATE_INTS ints:
// - VP_SYNC_UNIT_SIGHT_RECORD before: records where and how the unit sees now (plot, team, range, see invisible,
//   facing). Returns 0.
// - VP_SYNC_UNIT_SIGHT_MOVE after: when that has changed, removes the recorded sight and adds the current one, as
//   setXY does around a move; returns 1. Returns 0 when nothing changed (no visibility count is touched). After a
//   move, this turn's maximum of each plot the two sights reach (m_aiVisibilityCountThisTurnMax, which VP reads for
//   isVisible) loses what the count lost, never below the count, so the wrong place's plots do not stay seen on
//   this machine alone until the team's next flip; the move's own +1 -1 on rings 0 and 1 leaves no trace there.
// Returns -1 for a NULL unit, an unknown step or a short state array.
#define VP_SYNC_UNIT_SIGHT_EXPORT "DllSyncUnitSight"
#define VP_SYNC_UNIT_SIGHT_STATE_INTS 8
#define VP_SYNC_UNIT_SIGHT_RECORD 0
#define VP_SYNC_UNIT_SIGHT_MOVE 1

#endif // CV_OUT_OF_PROCESS_INTERFACE_H
