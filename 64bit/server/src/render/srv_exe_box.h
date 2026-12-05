// srv_exe_box.h - the server's side of the EXE's modal boxes (ticket 5109, K46). Header only (no builder lists a new
// source). The proxy publishes the box block (shell_shared.h VPShellExeBox) in the main section; Scene::attach points
// Block() at it (Scene::detach clears it), and every install clock leaves the box time out of its steps through Step():
// FowScene::tickClock (the fog's own time: the install's 10 s / 120 s slow-load / 30 min no-draw bounds and the hold),
// LoadWaitClock::step (decal, shadow, ice; the forest's cut-tap and feature-ids waits). No block (the offline player,
// tests without one, a proxy before 5109): nothing is left out, every bound as before.
// research/05-graphics-composition/terrain-bake-slow-first-use.md 7.8.8.
#pragma once
#include "srv_render_common.h"   // RNote, QpcToMs, shell_shared.h
#include "vp_exe_box.h"
#include <atomic>

namespace srvbox {

// The box block of the attached main section (null: none). One per process (the product has one Scene).
inline std::atomic<const VPShellExeBox*>& Block()
{
	static std::atomic<const VPShellExeBox*> s_block{nullptr};
	return s_block;
}
inline void Attach(const VPShellExeBox* b) { Block().store(b); }
// Clears the block only when it is still b (a later attach of another section keeps its own).
inline void Detach(const VPShellExeBox* b)
{
	const VPShellExeBox* e = b;
	Block().compare_exchange_strong(e, nullptr);
}

// The part of one step (stepMs ending at nowMs, QpcToMs scale) the EXE spent in a box: the caller leaves it out of its
// clock. With a wait name (`who`: the module, `wait`: the wait) one note when a box starts being left out and one when it
// is gone; wait null: the time is left out without a note (no wait running).
inline double Step(VpExeBoxPause& p, double nowMs, double stepMs, const char* who, const char* wait)
{
	int ev = 0;
	const double b = p.Take(Block().load(), nowMs, srvrender::QpcToMs(1), stepMs, &ev);
	if(wait && who)
	{
		if(ev & VpExeBoxPause::kEnded)
			srvrender::RNote("%s: the EXE showed a box for %.0f ms (\"%s\", box %u): not counted in the %s wait (%.0f ms of boxes left out of "
			      "it in all; ticket 5109)",
			      who, p.episodeMs, p.title, p.boxNo, wait, p.totalMs);
		else if(ev & VpExeBoxPause::kBegan)
			srvrender::RNote("%s: the EXE shows a box (\"%s\", box %u; its main thread stands in the box until the player answers it): the %s "
			      "wait stands still while it is up (ticket 5109)",
			      who, p.title, p.boxNo, wait);
	}
	return b;
}

}   // namespace srvbox
