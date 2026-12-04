local FileBatch = {}

function FileBatch.FormatError(errorData)
    if errorData == nil then
        return "File batch failed"
    end
    return string.format("%s failed for %s: %s", errorData.operation, errorData.path, errorData.message)
end

function FileBatch.ReadData(conversion, remainingMilliseconds)
    while true do
        local done, _, value = asyncio.step_file_batch_data(conversion, 4096, remainingMilliseconds and remainingMilliseconds() or 4)
        if done then
            return value
        end
    end
end

return FileBatch
