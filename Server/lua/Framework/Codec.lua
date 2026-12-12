local Codec = {}
local encodeBytes = __EncodeBytes
local decodeBytes = __DecodeBytes

local function encoder()
    local nodes = 0
    local active = {}
    local function encode(value, depth)
        nodes = nodes + 1
        if nodes > 65536 or depth > 64 then
            error("Lua data exceeds the depth or node limit.")
        end
        local kind = type(value)
        if kind == "nil" then
            return '["nil"]'
        elseif kind == "boolean" then
            return '["bool",' .. tostring(value) .. ']'
        elseif kind == "string" then
            return '["string","' .. encodeBytes(value) .. '"]'
        elseif kind == "number" then
            if math.type(value) == "integer" then
                return '["int","' .. string.format("%d", value) .. '"]'
            end
            if value ~= value or value == math.huge or value == -math.huge then
                error("Only finite numbers can cross the network.")
            end
            return '["float","' .. string.format("%.17g", value) .. '"]'
        elseif kind ~= "table" then
            error("Only nil, booleans, numbers, strings and ordinary tables can cross the network.")
        end
        if getmetatable(value) ~= nil or active[value] then
            error("Metatables and cyclic tables cannot cross the network.")
        end
        active[value] = true
        local entries = {}
        for key, item in pairs(value) do
            local keyKind = type(key)
            if keyKind ~= "boolean" and keyKind ~= "number" and keyKind ~= "string" then
                error("Table keys must be booleans, finite numbers, or strings.")
            end
            entries[#entries + 1] = '[' .. encode(key, depth + 1) .. ',' .. encode(item, depth + 1) .. ']'
        end
        active[value] = nil
        return '["table",[' .. table.concat(entries, ',') .. ']]'
    end
    return encode
end

function Codec.Encode(value)
    return encoder()(value, 0)
end

function Codec.EncodeArgs(...)
    local encode = encoder()
    local result = {}
    for index = 1, select("#", ...) do
        result[index] = encode(select(index, ...), 0)
    end
    return '[' .. table.concat(result, ',') .. ']'
end

function Codec.Decode(value)
    local tag = value[1]
    if tag == "nil" then
        return nil
    elseif tag == "bool" then
        return value[2]
    elseif tag == "int" then
        return assert(math.tointeger(tonumber(value[2])))
    elseif tag == "float" then
        local text = value[2]
        if not string.find(text, "[.eE]") then
            text = text .. ".0"
        end
        return assert(tonumber(text))
    elseif tag == "string" then
        return decodeBytes(value[2])
    end
    local result = {}
    for _, entry in ipairs(value[2]) do
        result[Codec.Decode(entry[1])] = Codec.Decode(entry[2])
    end
    return result
end

return Codec
