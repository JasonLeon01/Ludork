#pragma once

#include <LudorkRuntimeBinding/Annotations.hpp>

#include <cstdint>
#include <string>

BIND_FUNCTION(metadata = false)
void playVideo(const std::string& path, bool mute = false, bool skipable = true,
               const std::string& subtitlePath = "");

void initializeVideoPlayback();
void bindVideoPlaybackThread();
void processPendingVideoPlayback();
std::uint64_t getVideoPlaybackCompletionSequence() noexcept;
void shutdownVideoPlayback() noexcept;
