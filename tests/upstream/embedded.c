// A small Lua host using only the core, auxiliary library and six modules.
// The optional argument is a trusted Lua chunk, with no input file required.
#include <lua.h>
#include <lauxlib.h>
#include <lualib.h>
#include <stdio.h>

static const char demo[] =
    "local function queens(mask, cols, l, r)\n"
    "  if cols == mask then return 1 end\n"
    "  local slots, n = mask & ~(cols | l | r), 0\n"
    "  while slots ~= 0 do\n"
    "    local q = slots & -slots\n"
    "    slots = slots - q\n"
    "    n = n + queens(mask, cols | q, (l | q) << 1, (r | q) >> 1)\n"
    "  end\n"
    "  return n\n"
    "end\n"
    "local counts = {}\n"
    "for i=1,8 do counts[i] = queens((1<<i)-1,0,0,0) end\n"
    "print(_VERSION, table.concat(counts, ' '))\n"
    "local t = {}\n"
    "for i=1,100 do t[i] = string.format('item-%03d',101-i) end\n"
    "table.sort(t)\n"
    "assert(t[42]=='item-042')\n"
    "assert(tonumber('1.25e2') == 125 and 1.5^3 == 3.375)\n"
    "assert(tonumber('0x1.8p+3') == 12 and 10.5 % 3 == 1.5)\n"
    "assert(utf8.len('a'..utf8.char(0x1F642)) == 2)\n"
    "local ok,msg=pcall(function() error('caught') end)\n"
    "assert(not ok and msg:match('caught'))\n"
    "local c=coroutine.create(function(x) coroutine.yield(x+1) return x*2 end)\n"
    "local a,b=coroutine.resume(c,21)\n"
    "local d,e=coroutine.resume(c)\n"
    "assert(a and b==22 and d and e==42)\n"
    "assert(math.sqrt(1764)==42 and math.floor(math.pi*1000)==3141)\n"
    "assert(math.abs(math.sin(math.pi/6)-0.5)<1e-15)\n"
    "assert(math.abs(math.atan(1,1)-math.pi/4)<1e-15)\n"
    "assert(math.log(1024,2)==10 and math.max(4,8,2)==8)\n"
    "assert(string.format('%.3f',math.sqrt(2))=='1.414' and tostring(0.125)=='0.125')\n"
    "print(string.format('pi=%.12f',math.pi),math.sqrt(2))\n"
    "collectgarbage()\n"
    "print(t[e],b,e,'ok')\n";

int main(int argc, char **argv) {
    lua_State *state = luaL_newstate();
    if (!state)
        return 1;
    luaL_requiref(state, "_G", luaopen_base, 1);
    luaL_requiref(state, LUA_TABLIBNAME, luaopen_table, 1);
    luaL_requiref(state, LUA_STRLIBNAME, luaopen_string, 1);
    luaL_requiref(state, LUA_COLIBNAME, luaopen_coroutine, 1);
    luaL_requiref(state, LUA_UTF8LIBNAME, luaopen_utf8, 1);
    luaL_requiref(state, LUA_MATHLIBNAME, luaopen_math, 1);
    lua_settop(state, 0);
    int status = luaL_loadstring(state, argc > 1 ? argv[1] : demo);
    if (!status)
        status = lua_pcall(state, 0, 0, 0);
    if (status)
        fprintf(stderr, "%s\n", lua_tostring(state, -1));
    lua_close(state);
    return status;
}
