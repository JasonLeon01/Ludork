---@enum Common.Enums.NetError
local NetError = {
    DISABLED = "Disabled",
    CONNECTION_FAILED = "ConnectionFailed",
    INVALID_RESPONSE = "InvalidResponse",
    QUEUE_FULL = "QueueFull",
    INVALID_ARGUMENT = "InvalidArgument",
    AUTHENTICATION_REQUIRED = "AuthenticationRequired",
    AUTHENTICATION_FAILED = "AuthenticationFailed",
    RATE_LIMITED = "RateLimited",
    STORAGE_FAILURE = "StorageFailure",
    SERVER_FAILURE = "ServerFailure",
    TIMEOUT = "Timeout"
}

return NetError
