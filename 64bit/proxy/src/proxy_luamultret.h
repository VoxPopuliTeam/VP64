// proxy_luamultret.h - a call through the engine's CallFunction that keeps every result (kRtE_LuaCall with
// nret = LUA_MULTRET, which is what the server's engine-function stub always asks for). Hand-written.
//
// The engine's ICvEngineScriptSystem1::CallFunction(L, nArgs, nRet) looks for an error handler in the thread's
// globals (the function quicktraceback, else debug.traceback, present when config.ini has EnableLuaDebugLibrary = 1),
// puts it below the callee, calls lua_pcall and then takes the handler off the stack at the index -1 - nRet. For a
// fixed nRet that index is the handler's. For LUA_MULTRET (-1) it is index 0, and lua_remove(L, 0) takes the value
// on TOP off instead: the last result is lost and the handler stays below the others as if it were the first result.
// A function that returns one table (a map script's GetMapInitData, GetGameInitialItemsOverrides) then comes back
// as the handler function alone, and the DLL, finding no table, uses its defaults (the world size's own grid).
// With no handler to find the engine removes nothing and every result arrives, which is why this was only seen with
// the debug library on (research/03-dll-engine-boundary/proxy-design.md, 11.5).
//
// So LUA_MULTRET is never given to the engine. The callee is called by Pack below, which puts its results into one
// table; the engine is asked for one result; the table is unpacked onto the stack. The engine's own call is kept:
// its Lua lock, its error handler and its "Runtime Error" line in Lua.log are as before.
// Test: proxy/tests/luamultret (the engine's handling of the handler is stood in for there).
#ifndef PROXY_LUAMULTRET_H
#define PROXY_LUAMULTRET_H

extern "C" {
#include <lua.h>
#include <lauxlib.h>
}

namespace ProxyLuaMultret
{
// A C function for the engine to call in the callee's place. Stack on entry: the callee, then its arguments.
// Returns one table: [1..n] the callee's results (a nil result is a hole), field "n" their count.
// An error of the callee, or one raised here, goes to the engine's lua_pcall like any error of the callee.
inline int Pack(lua_State* L)
{
	lua_call(L, lua_gettop(L) - 1, LUA_MULTRET);
	const int n = lua_gettop(L);
	luaL_checkstack(L, 3, "too many results to pack");
	lua_createtable(L, n, 1);
	lua_insert(L, 1);
	for (int i = n; i >= 1; --i) lua_rawseti(L, 1, i);
	lua_pushliteral(L, "n");
	lua_pushinteger(L, n);
	lua_rawset(L, 1);
	return 1;
}

// The stack holds the callee at the absolute index iCallee and its arguments above it: puts Pack below the callee.
// The engine is then called with one argument more (the callee) and for one result.
inline void Wrap(lua_State* L, int iCallee)
{
	lua_pushcfunction(L, Pack);
	lua_insert(L, iCallee);
}

// After the engine's call for one result succeeded: the table Pack made, at the absolute index iTable (the top),
// is replaced by the values it holds, in order. False, with the stack as it was, when the value there is not such a
// table or the stack cannot hold the values.
inline bool Unpack(lua_State* L, int iTable)
{
	if (lua_type(L, iTable) != LUA_TTABLE || !lua_checkstack(L, 2)) return false;
	lua_pushliteral(L, "n");
	lua_rawget(L, iTable);
	const bool counted = lua_type(L, -1) == LUA_TNUMBER;
	const int n = (int)lua_tointeger(L, -1);
	lua_pop(L, 1);
	if (!counted || n < 0 || !lua_checkstack(L, n + 1)) return false;
	for (int i = 1; i <= n; ++i) lua_rawgeti(L, iTable, i);
	lua_remove(L, iTable);
	return true;
}
}  // namespace ProxyLuaMultret

#endif
