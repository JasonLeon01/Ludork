#pragma once

#include "VideoAudioStream.hpp"

#if LUDORK_HAS_FFMPEG
#include <SFML/Audio/SoundChannel.hpp>

#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace ludork::video {

struct VideoAudioStream::Impl {
    explicit Impl(const std::string& path);

    void startProducer();
    void decodeStep();
    void produceStep();
    void applySeek(std::int64_t target);
    void pushScratchToRing();
    void producerLoop();
    bool popPlaybackChunk(sf::SoundStream::Chunk& data);
    void requestSeek(std::int64_t target);
    double mediaTime(std::int64_t rawCursor) const;
    void rethrowError() const;

    static constexpr std::size_t ChunkFrames = 2048;
    static constexpr std::size_t UnderrunSilenceFrames = 512;
    static constexpr std::size_t RingDurationMilliseconds = 1000;
    static constexpr std::size_t PrebufferMilliseconds = 150;

    bool hasAudio = false;
    unsigned int channelCount = 0;
    unsigned int sampleRate = 0;
    std::vector<sf::SoundChannel> channelMap;

    FormatInput format;
    AVStream* stream = nullptr;
    int streamIndex = -1;
    CodecContextPtr decoder;
    SwrContextPtr resampler;
    PacketPtr packet;
    FramePtr frame;
    bool flushing = false;
    bool decoderEof = false;
    std::int64_t trimBefore = 0;
    std::int64_t nextSample = 0;
    std::uint64_t decodingGeneration = 0;

    std::vector<std::int16_t> decodeScratch;
    std::size_t scratchRead = 0;

    mutable std::mutex mutex;
    std::condition_variable spaceAvailable;
    std::vector<std::int16_t> ring;
    std::size_t ringRead = 0;
    std::size_t ringWrite = 0;
    std::size_t ringSize = 0;
    std::size_t prebufferSamples = 0;
    bool eof = false;
    bool stopping = false;
    std::uint64_t generation = 0;
    std::int64_t seekTarget = 0;
    std::int64_t outputEnd = 0;
    std::int64_t mediaEnd = 0;
    std::int64_t lastRealFrames = 0;
    std::exception_ptr failure;

    std::vector<std::int16_t> playbackChunk;
    std::vector<std::int16_t> silenceChunk;

#ifndef __EMSCRIPTEN__
    std::thread producer;
#endif
};

}  // namespace ludork::video
#endif
