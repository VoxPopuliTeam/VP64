// VP64SpeedZoneIdx.h: the marker of the trade path zone look-up speed item, for the 64-bit out-of-process build.
// No file includes this header. The 64-bit build gives the DLL compile VP64_SPEED_ZONEIDX when this file is in the
// source; the 32-bit build never defines it, so its DLL is the DLL without the item.
//
// The item (CvTacticalAnalysisMap.h and CvTacticalAnalysisMap.cpp, CvTacticalAnalysisMap::IsInEnemyDominatedZone, inside
// #if defined(VP64_SPEED_ZONEIDX)): the map keeps per plot its zone's index in m_vDominanceZones, taken from m_IdLookup at
// the plot's first look-up and used only while the zone at that index still carries the plot's zone id, so the zone is
// the one GetZoneByID gives; the city test and the dominance flag are read at every call. The stock look-up is in #else.
// VP64_SPEED_ZONEIDX_VERIFY runs the stock look-up beside it and returns the stock answer; VP64_SPEED_ZONEIDX_SPOIL=<n>
// and _SPOIL_EVERY=<n> are the negative controls.
#pragma once
