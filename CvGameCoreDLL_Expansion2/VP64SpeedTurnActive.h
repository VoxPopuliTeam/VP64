// VP64SpeedTurnActive.h: the marker of the turn-end resource check speed item, for the 64-bit out-of-process build.
// No file includes this header. The 64-bit build gives the DLL compile VP64_SPEED_TURNACTIVE_WALK when this file is in
// the source; the 32-bit build never defines it, so its DLL is the DLL without the item.
//
// The item (CvPlayer.cpp, CvPlayer::setTurnActive, inside #if defined(VP64_SPEED_TURNACTIVE_WALK)): the resource check at
// the end of a major civ's turn counts every resource in one pass over the map's plots instead of one pass per resource,
// then runs the same two ASSERTs per resource in the same order, with the same messages and line numbers. The stock loop
// is in #else. VP64_SPEED_TURNACTIVE_WALK_SPOIL=<n> is the negative control (resource n's stored count wrong for the check).
#pragma once
