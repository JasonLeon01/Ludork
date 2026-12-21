#pragma once

#include <StandardApi.hpp>

#include <stdexcept>
#include <string>
#include <system_error>

namespace ludork::standard::detail {

enum class FileReadStatus {
    Complete,
    OpenFailed,
    ReadFailed,
    Cancelled
};

struct LUDORK_STANDARD_API FileReadError : std::runtime_error {
    FileReadError(FileReadStatus state, std::error_code code,
                  const std::string& message)
        : std::runtime_error(message), status(state), error(code) {}

    FileReadStatus status;
    std::error_code error;
};

}  // namespace ludork::standard::detail
