#include "VideoAudioStream.hpp"

#if LUDORK_HAS_FFMPEG
#include "VideoAudioStreamImpl.hpp"
#include "VideoAudio.hpp"
#include "VideoDecoder.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <stdexcept>

namespace ludork::video {
VideoAudioStream::Impl::Impl(const std::string& path)
    : format(openFormat(path)) {
    streamIndex = av_find_best_stream(format.get(), AVMEDIA_TYPE_AUDIO, -1, -1,
                                      nullptr, 0);
    if (streamIndex == AVERROR_STREAM_NOT_FOUND) {
        return;
    }
    requireFfmpeg(streamIndex, "Failed to find video audio stream");
    stream = format.selectStream(streamIndex);
    decoder = openCodec(stream, AV_CODEC_ID_AAC, "audio");

    channelCount = decoder->ch_layout.nb_channels == 1 ? 1U : 2U;
    sampleRate = static_cast<unsigned int>(decoder->sample_rate);
    if (sampleRate == 0) {
        throw std::runtime_error("Video audio sample rate is unavailable");
    }
    channelMap = channelCount == 1 ? std::vector{sf::SoundChannel::Mono}
                                   : std::vector{sf::SoundChannel::FrontLeft,
                                                 sf::SoundChannel::FrontRight};
    resampler = createAudioResampler(decoder.get(), channelCount);

    packet.reset(av_packet_alloc());
    frame.reset(av_frame_alloc());
    if (packet == nullptr || frame == nullptr) {
        throw std::runtime_error(
            "Failed to allocate video audio decode buffers");
    }

    const std::size_t ringFrames = std::max<std::size_t>(
        ChunkFrames * 4U,
        (static_cast<std::size_t>(sampleRate) * RingDurationMilliseconds) /
            1000U);
    ring.assign(ringFrames * channelCount, 0);
    prebufferSamples =
        std::max<std::size_t>(
            1, (static_cast<std::size_t>(sampleRate) * PrebufferMilliseconds) /
                   1000U) *
        channelCount;
    playbackChunk.reserve(ChunkFrames * channelCount);
    silenceChunk.assign(UnderrunSilenceFrames * channelCount, 0);
    hasAudio = true;
}

void VideoAudioStream::Impl::startProducer() {
#ifndef __EMSCRIPTEN__
    if (!hasAudio || producer.joinable()) {
        return;
    }
    producer = std::thread([this]() {
        producerLoop();
    });
#endif
}

void VideoAudioStream::Impl::decodeStep() {
    decodeScratch.clear();
    scratchRead = 0;
    const int result = avcodec_receive_frame(decoder.get(), frame.get());
    if (result == 0) {
        const int64_t start =
            stream->start_time == AV_NOPTS_VALUE ? 0 : stream->start_time;
        if (frame->best_effort_timestamp != AV_NOPTS_VALUE) {
            nextSample = av_rescale_q(frame->best_effort_timestamp - start,
                                      stream->time_base,
                                      {1, static_cast<int>(sampleRate)});
        }
        appendResampledFrame(resampler.get(), decoder.get(), frame.get(),
                             channelCount, decodeScratch);
        const auto produced =
            static_cast<std::int64_t>(decodeScratch.size() / channelCount);
        scratchRead = static_cast<std::size_t>(std::clamp(
                          trimBefore - nextSample, std::int64_t{0}, produced)) *
                      channelCount;
        nextSample += produced;
        av_frame_unref(frame.get());
        return;
    }
    if (result == AVERROR_EOF) {
        flushAudioResampler(resampler.get(), channelCount, decodeScratch);
        decoderEof = true;
        return;
    }
    if (result != AVERROR(EAGAIN) || flushing) {
        requireFfmpeg(result, "Failed to decode video audio");
    }
    flushing = submitNextPacket(format.get(), decoder.get(), packet.get(),
                                streamIndex);
}

void VideoAudioStream::Impl::applySeek(std::int64_t target) {
    // Decode an AAC preroll frame for the overlapping transform before trimming
    // to the requested PCM frame. FFmpeg also applies container priming
    // information.
    const auto preroll = std::max(decoder->frame_size, 2048);
    nextSample = std::max<std::int64_t>(0, target - preroll);
    const auto start =
        stream->start_time == AV_NOPTS_VALUE ? 0 : stream->start_time;
    const auto timestamp =
        start + av_rescale_q(nextSample, {1, static_cast<int>(sampleRate)},
                             stream->time_base);
    requireFfmpeg(av_seek_frame(format.get(), streamIndex, timestamp,
                                AVSEEK_FLAG_BACKWARD),
                  "Failed to seek video audio");
    avcodec_flush_buffers(decoder.get());
    av_packet_unref(packet.get());
    av_frame_unref(frame.get());
    resampler = createAudioResampler(decoder.get(), channelCount);
    trimBefore = target;
    flushing = false;
    decoderEof = false;
    decodeScratch.clear();
    scratchRead = 0;
}

void VideoAudioStream::Impl::pushScratchToRing() {
    const std::size_t count =
        std::min(ring.size() - ringSize, decodeScratch.size() - scratchRead);
    const std::size_t first = std::min(count, ring.size() - ringWrite);
    if (count > 0) {
        std::copy_n(decodeScratch.data() + scratchRead, first,
                    ring.data() + ringWrite);
        std::copy_n(decodeScratch.data() + scratchRead + first, count - first,
                    ring.data());
        ringWrite = (ringWrite + count) % ring.size();
        ringSize += count;
        scratchRead += count;
    }
    eof = decoderEof && scratchRead == decodeScratch.size();
}

void VideoAudioStream::Impl::produceStep() {
    std::uint64_t requested;
    std::int64_t target;
    {
        const std::lock_guard lock(mutex);
        if (stopping || eof || ringSize == ring.size()) {
            return;
        }
        requested = generation;
        target = seekTarget;
    }
    try {
        if (decodingGeneration != requested) {
            applySeek(target);
            decodingGeneration = requested;
        }
        if (scratchRead == decodeScratch.size() && !decoderEof) {
            decodeStep();
        }
        const std::lock_guard lock(mutex);
        if (!stopping && generation == requested) {
            pushScratchToRing();
        }
    } catch (...) {
        const std::lock_guard lock(mutex);
        if (!stopping && generation == requested) {
            failure = std::current_exception();
            eof = true;
        }
    }
}

void VideoAudioStream::Impl::producerLoop() {
    for (;;) {
        {
            std::unique_lock lock(mutex);
            spaceAvailable.wait(lock, [this]() {
                return stopping || (!eof && ringSize < ring.size());
            });
            if (stopping) {
                return;
            }
        }
        produceStep();
    }
}

bool VideoAudioStream::Impl::popPlaybackChunk(sf::SoundStream::Chunk& data) {
    std::unique_lock lock(mutex);
    if (stopping) {
        return false;
    }
    const auto count = std::min(ringSize, ChunkFrames * channelCount);
    const bool resumeProducer = !eof && ringSize == ring.size() && count != 0;
    if (count == 0) {
        lastRealFrames = 0;
        if (eof) {
            return false;
        }
        data.samples = silenceChunk.data();
        data.sampleCount = silenceChunk.size();
    } else {
        playbackChunk.resize(count);
        const std::size_t first = std::min(count, ring.size() - ringRead);
        std::copy_n(ring.data() + ringRead, first, playbackChunk.data());
        std::copy_n(ring.data(), count - first, playbackChunk.data() + first);
        ringRead = (ringRead + count) % ring.size();
        ringSize -= count;
        data.samples = playbackChunk.data();
        data.sampleCount = count;
        lastRealFrames = static_cast<std::int64_t>(count / channelCount);
        mediaEnd += lastRealFrames;
    }
    outputEnd += static_cast<std::int64_t>(data.sampleCount / channelCount);
    lock.unlock();
    if (resumeProducer) {
        spaceAvailable.notify_one();
    }
    return true;
}

double VideoAudioStream::Impl::mediaTime(std::int64_t rawCursor) const {
    const std::lock_guard lock(mutex);
    const auto outstanding =
        std::clamp(outputEnd - rawCursor, std::int64_t{0}, lastRealFrames);
    return static_cast<double>(mediaEnd - outstanding) / sampleRate;
}

void VideoAudioStream::Impl::requestSeek(std::int64_t target) {
    {
        const std::lock_guard lock(mutex);
        if (stopping) {
            return;
        }
        ++generation;
        seekTarget = target;
        ringRead = ringWrite = ringSize = 0;
        eof = false;
        failure = nullptr;
        outputEnd = lastRealFrames = 0;
        mediaEnd = target;
    }
    spaceAvailable.notify_one();
}

void VideoAudioStream::Impl::rethrowError() const {
    std::exception_ptr error;
    {
        const std::lock_guard<std::mutex> lock(mutex);
        error = failure;
    }
    if (error != nullptr) {
        std::rethrow_exception(error);
    }
}

VideoAudioStream::VideoAudioStream(const std::string& path)
    : impl_(std::make_unique<Impl>(path)) {
    if (impl_->hasAudio) {
        initialize(impl_->channelCount, impl_->sampleRate, impl_->channelMap);
        setSpatializationEnabled(false);
        impl_->startProducer();
    }
}

VideoAudioStream::~VideoAudioStream() {
    close();
}

std::unique_ptr<VideoAudioStream> VideoAudioStream::openForVideo(
    const std::string& path, const VideoDecoder& video, bool mute) {
    if (mute || !video.hasAudioTrack()) {
        return {};
    }
    auto audio = std::make_unique<VideoAudioStream>(path);
    if (!audio->hasAudio()) {
        return {};
    }
    return audio;
}

bool VideoAudioStream::hasAudio() const noexcept {
    return impl_ != nullptr && impl_->hasAudio;
}

bool VideoAudioStream::readyToPlay() const {
    const std::lock_guard lock(impl_->mutex);
    return impl_->eof || impl_->ringSize >= impl_->prebufferSamples;
}

double VideoAudioStream::mediaTime() const {
    const auto offset = getPlayingOffset().asMicroseconds();
    return impl_->mediaTime(av_rescale(offset, impl_->sampleRate, 1000000));
}

void VideoAudioStream::seekToMediaTime(double seconds) {
    // stop synchronises with SFML's mix callback and queues a zero-based device
    // cursor for the next play. The media position is owned by the decoder.
    sf::SoundStream::stop();
    impl_->requestSeek(std::llround(seconds * impl_->sampleRate));
}

void VideoAudioStream::pumpDecode() {
#ifdef __EMSCRIPTEN__
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::milliseconds(2);
    do {
        {
            const std::lock_guard lock(impl_->mutex);
            if (impl_->stopping || impl_->eof ||
                impl_->ringSize >= impl_->ring.size() / 2) {
                return;
            }
        }
        impl_->produceStep();
    } while (std::chrono::steady_clock::now() < deadline);
#endif
}

void VideoAudioStream::rethrowError() const {
    if (impl_ != nullptr) {
        impl_->rethrowError();
    }
}

void VideoAudioStream::close() noexcept {
    {
        const std::lock_guard lock(impl_->mutex);
        if (impl_->stopping) {
            return;
        }
        impl_->stopping = true;
    }
    impl_->spaceAvailable.notify_all();
    if (impl_->hasAudio) {
        sf::SoundStream::stop();
    }
#ifndef __EMSCRIPTEN__
    if (impl_->producer.joinable()) {
        impl_->producer.join();
    }
#endif
}

bool VideoAudioStream::onGetData(Chunk& data) {
    return impl_ != nullptr && impl_->popPlaybackChunk(data);
}

void VideoAudioStream::onSeek(sf::Time) {
    // SFML resets its output cursor on stop/end. Only seekToMediaTime changes
    // the media position, before reopening playback after prebuffering.
}

}  // namespace ludork::video
#endif
