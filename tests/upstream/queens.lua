local t = {}
local function queens(n, used, left, right)
    if used == n then return 1 end
    local slots = n & ~(used | left | right)
    local ret = 0
    while slots ~= 0 do
        local q = slots & -slots
        slots = slots - q
        ret = ret + queens(n, used | q, (left | q) << 1, (right | q) >> 1)
    end
    return ret
end
for i = 1, 10 do t[i] = queens((1 << i)-1,0,0,0) end
print(table.concat(t," "))
for i=1,10000 do t[i] = string.format("entry-%06d",10001-i) end
collectgarbage()
table.sort(t)
assert(t[321]=="entry-000321")
assert(not pcall(function() error("expected") end))
local co = coroutine.create(function(x) coroutine.yield(x*3) return 42 end)
local ok,a=coroutine.resume(co,7)
assert(ok and a==21)
local ok,b=coroutine.resume(co)
assert(ok and b==42)
print(#t, string.match(t[1234],"(%d+)"),math.floor(math.pi*1000))
