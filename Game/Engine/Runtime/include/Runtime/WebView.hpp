#pragma once

#include <LudorkRuntimeBinding/Annotations.hpp>
#include <RuntimeApi.hpp>

#include <string>

namespace ludork::runtime {

/// Open an HTTP or HTTPS page. WebGL requests a new browser tab on each
/// call. Supported native platforms reuse an overlay above the game.
/// @param url Absolute webpage URL.
/// @return True when the request is accepted, before the page loads.
/// Invalid URLs, unavailable hosts and blocked pop-ups return false.
BIND_FUNCTION(name = "OpenWebView", returns = "accepted")
LUDORK_RUNTIME_API bool OpenWebView(const std::string& url);

}  // namespace ludork::runtime
