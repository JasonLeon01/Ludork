#include "TextureManagerImpl.hpp"

#include <BatchWorkerPool.hpp>
#include <EngineState.hpp>
#include <Graphics/AutoTileAtlas.hpp>
#include <Runtime/AssetInputStream.hpp>
#include <Runtime/AssetStore.hpp>

#include <algorithm>
#include <chrono>
#include <stdexcept>
#include <string_view>
#include <utility>

#ifndef LUDORK_PLATFORM
#define LUDORK_PLATFORM ""
#endif

namespace ludork::global::texture_manager_impl {

namespace {

constexpr bool PinTextures = std::string_view(LUDORK_PLATFORM) == "ios";
constexpr std::chrono::duration<double, std::milli> UploadTimeLimit(1.0);

std::chrono::steady_clock::time_point statisticsTime(
    [[maybe_unused]] bool enabled) noexcept {
#if LUDORK_WITH_PROFILER
    if (enabled) {
        return std::chrono::steady_clock::now();
    }
#endif
    return {};
}

bool precedes(const std::shared_ptr<DecodeTicket>& left,
              const std::shared_ptr<DecodeTicket>& right) {
    return left->priority > right->priority ||
           (left->priority == right->priority &&
            left->sequence < right->sequence);
}

}  // namespace

void TextureManagerImpl::ensureWorkersLocked() {
    const auto desired =
        std::min(workerLimit_, activeDecodes_ + queued_.size() + 1);
    while (workers_.size() < desired) {
        workers_.emplace_back([this] {
            workerLoop();
        });
    }
}

bool TextureManagerImpl::canDecodeLocked() const {
    return !queued_.empty() && activeDecodes_ < workerLimit_ &&
           (readyBytes_ < ReadyByteLimit ||
            std::any_of(
                queued_.begin(), queued_.end(),
                [](const auto& ticket) {
                    return ticket->resolveRequested;
                }));
}

void TextureManagerImpl::workerLoop() {
    while (true) {
        {
            std::unique_lock lock(mutex_);
            ludork::standard::BackgroundTask::wait(decodeReady_, lock, [this] {
                return stopping_ || canDecodeLocked();
            });
            if (stopping_) {
                return;
            }
        }
        if (!ludork::standard::BatchWorkerPool::tryRunBackground(
                [this] {
                    return stopping_.load();
                },
                [this] {
                    decodeNext();
                })) {
            return;
        }
        ludork::standard::BackgroundTask::yield();
    }
}

void TextureManagerImpl::decodeNext() {
    std::shared_ptr<DecodeTicket> ticket;
    bool collectStatistics;
    {
        const std::lock_guard lock(mutex_);
        if (stopping_ || !canDecodeLocked()) {
            return;
        }
        const auto selected = std::min_element(
            queued_.begin(), queued_.end(),
            [](const auto& left, const auto& right) {
                if (left->resolveRequested != right->resolveRequested) {
                    return left->resolveRequested;
                }
                return precedes(left, right);
            });
        ticket = *selected;
        queued_.erase(selected);
        ticket->stage = LoadStage::Decoding;
        ++activeDecodes_;
        collectStatistics = statistics_ != nullptr;
    }
    decode(ticket, collectStatistics);
}

void TextureManagerImpl::decode(const std::shared_ptr<DecodeTicket>& ticket,
                                bool collectStatistics) {
    const auto started = statisticsTime(collectStatistics);
    std::unique_ptr<sf::Image> image;
    std::shared_ptr<ludork::engine::AutoTileAtlas> atlas;
    std::size_t bytes = 0;
    std::exception_ptr failure;
    try {
        image = std::make_unique<sf::Image>();
        const std::unique_ptr<ludork::runtime::AssetInputStream> stream =
            ludork::runtime::assetStore().open(ticket->filePath);
        if (!image->loadFromStream(*stream)) {
            throw std::runtime_error("Failed to load texture from file: " +
                                     ticket->filePath);
        }
        if (ticket->autoTile) {
            atlas = ludork::engine::AutoTileAtlas::compose(
                *image, EngineState::CellSize);
        }
        const auto size = image->getSize();
        bytes = static_cast<std::size_t>(size.x) * size.y * 4;
        if (atlas) {
            bytes += atlas->pendingPixelBytes();
        }
    } catch (...) {
        failure = std::current_exception();
    }
    const double elapsed = std::chrono::duration<double, std::milli>(
                               statisticsTime(collectStatistics) - started)
                               .count();
    bool moreWork = false;
    {
        const std::lock_guard lock(mutex_);
        --activeDecodes_;
        if (ticket->generation == generation_ && !stopping_) {
            const auto found = entries_.find(ticket->key);
            if (found == entries_.end() || found->second->ticket != ticket) {
                ticket->stage = LoadStage::Cancelled;
            }
            if (ticket->stage != LoadStage::Cancelled) {
                if (!failure) {
                    try {
                        ready_.push_back(ticket);
                        found->second->preparingAtlas = std::move(atlas);
                        ticket->bytes = bytes;
                        ticket->image = std::move(image);
                        ticket->stage = LoadStage::Ready;
                        readyBytes_ += ticket->bytes;
                        hasReadyUploads_.store(true, std::memory_order_relaxed);
                        if (collectStatistics && statistics_) {
                            statistics_->peakReadyBytes = std::max(
                                statistics_->peakReadyBytes, readyBytes_);
                        }
                    } catch (...) {
                        failure = std::current_exception();
                    }
                }
                if (failure) {
                    ticket->failure = failure;
                    ticket->stage = LoadStage::Failed;
                }
            }
            if (collectStatistics && statistics_) {
                statistics_->decodeMilliseconds += elapsed;
                if (failure) {
                    ++statistics_->failedCount;
                } else {
                    ++statistics_->decodedCount;
                }
            }
        }
        moreWork = canDecodeLocked();
    }
    if (moreWork) {
        decodeReady_.notify_one();
    }
    changed_.notify_all();
}

std::shared_ptr<sf::Texture> TextureManagerImpl::resolve(RequestState& state) {
    while (true) {
        std::shared_ptr<TextureEntry> entry;
        std::shared_ptr<DecodeTicket> decodeTicket;
        std::unique_ptr<sf::Image> image;
        std::size_t bytes = 0;
        bool collectStatistics;
        {
            std::unique_lock lock(mutex_);
            if (state.cancelled || state.entry == nullptr ||
                !isPending(state.entry->ticket->stage)) {
                return textureLocked(state);
            }
            DecodeTicket& ticket = *state.entry->ticket;
            collectStatistics = statistics_ != nullptr;
            if (ticket.stage == LoadStage::Queued && !ticket.autoTile &&
                activeDecodes_ < workerLimit_) {
                removeQueuedLocked(state.entry->ticket);
                ticket.stage = LoadStage::Decoding;
                ++activeDecodes_;
                decodeTicket = state.entry->ticket;
            } else if (ticket.stage == LoadStage::Ready) {
                entry = state.entry;
                bytes = nextUploadBytes(*entry);
                image = claimUploadLocked(*entry);
            } else {
                const LoadStage waitingFor = ticket.stage;
                if (waitingFor == LoadStage::Queued && ticket.autoTile &&
                    !state.resolving) {
                    state.resolving = true;
                    ticket.resolveRequested = true;
                    decodeReady_.notify_one();
                }
                lock.unlock();
                ludork::standard::BatchWorkerPool::withoutCpuSlot([&] {
                    std::unique_lock waitLock(mutex_);
                    ludork::standard::BackgroundTask::wait(
                        changed_, waitLock, [&] {
                            return state.cancelled || state.entry == nullptr ||
                                   state.entry->ticket->stage != waitingFor ||
                                   (waitingFor == LoadStage::Queued &&
                                    !state.entry->ticket->autoTile &&
                                    activeDecodes_ < workerLimit_);
                        });
                });
            }
        }
        if (decodeTicket != nullptr) {
            decode(decodeTicket, collectStatistics);
        } else if (entry != nullptr) {
            upload(entry, std::move(image), bytes, collectStatistics);
        }
    }
}

std::unique_ptr<sf::Image> TextureManagerImpl::claimUploadLocked(
    TextureEntry& entry) {
    DecodeTicket& ticket = *entry.ticket;
    std::unique_ptr<sf::Image> image = std::move(ticket.image);
    const std::size_t claimedBytes =
        image ? static_cast<std::size_t>(image->getSize().x) *
                    image->getSize().y * 4
              : entry.preparingAtlas->nextPageBytes();
    ticket.bytes -= claimedBytes;
    const auto previousBytes = readyBytes_;
    readyBytes_ -= claimedBytes;
    std::erase(ready_, entry.ticket);
    hasReadyUploads_.store(!ready_.empty(), std::memory_order_relaxed);
    ticket.stage = LoadStage::Uploading;
    ++activeUploads_;
    if (previousBytes >= ReadyByteLimit && readyBytes_ < ReadyByteLimit) {
        decodeReady_.notify_all();
    }
    return image;
}

void TextureManagerImpl::upload(const std::shared_ptr<TextureEntry>& entry,
                                std::unique_ptr<sf::Image> image,
                                std::size_t bytes, bool collectStatistics) {
    const auto started = statisticsTime(collectStatistics);
    std::shared_ptr<sf::Texture> texture = entry->preparingTexture;
    std::shared_ptr<ludork::engine::AutoTileAtlas> atlas =
        entry->preparingAtlas;
    const bool sourceUpload = image != nullptr;
    std::exception_ptr failure;
    try {
        if (sourceUpload) {
            texture = std::make_shared<sf::Texture>();
            const bool loaded =
                entry->area.has_value()
                    ? texture->loadFromImage(*image, entry->sRGB, *entry->area)
                    : texture->loadFromImage(*image, entry->sRGB);
            if (!loaded) {
                throw std::runtime_error("Failed to load texture from file: " +
                                         entry->ticket->filePath);
            }
            texture->setSmooth(entry->smooth);
            if (atlas) {
                texture = ludork::engine::AutoTileAtlas::manage(
                    std::move(texture), atlas);
            }
        } else {
            atlas->prepareNextPage();
        }
    } catch (...) {
        failure = std::current_exception();
    }
    image.reset();
    const double elapsed = std::chrono::duration<double, std::milli>(
                               statisticsTime(collectStatistics) - started)
                               .count();
    {
        const std::lock_guard lock(mutex_);
        DecodeTicket& ticket = *entry->ticket;
        if (ticket.generation == generation_ && !stopping_) {
            if (collectStatistics && statistics_) {
                statistics_->uploadMilliseconds += elapsed;
                if (failure == nullptr && sourceUpload) {
                    ++statistics_->uploadedCount;
                    statistics_->uploadedBytes += bytes;
                } else if (failure != nullptr) {
                    ++statistics_->failedCount;
                }
            }
            if (ticket.stage != LoadStage::Cancelled) {
                if (failure == nullptr && atlas && !atlas->isReady()) {
                    try {
                        ready_.push_back(entry->ticket);
                        entry->preparingTexture = texture;
                        entry->preparingAtlas = atlas;
                        ticket.stage = LoadStage::Ready;
                        hasReadyUploads_.store(true, std::memory_order_relaxed);
                    } catch (...) {
                        failure = std::current_exception();
                        if (collectStatistics && statistics_) {
                            ++statistics_->failedCount;
                        }
                    }
                }
                if (failure != nullptr) {
                    const auto previousBytes = readyBytes_;
                    removeReadyLocked(entry->ticket);
                    if (previousBytes >= ReadyByteLimit &&
                        readyBytes_ < ReadyByteLimit) {
                        decodeReady_.notify_all();
                    }
                    ticket.failure = failure;
                    ticket.stage = LoadStage::Failed;
                } else if (ticket.stage == LoadStage::Uploading) {
                    entry->texture = texture;
                    if constexpr (PinTextures) {
                        entry->pinnedTexture = texture;
                    }
                    for (const std::weak_ptr<RequestState>& weak :
                         entry->requests) {
                        if (const std::shared_ptr<RequestState> state =
                                weak.lock();
                            state != nullptr && !state->cancelled) {
                            state->texture = texture;
                        }
                    }
                    ticket.stage = LoadStage::Completed;
                }
            }
            if (ticket.stage != LoadStage::Ready) {
                entry->preparingTexture.reset();
                entry->preparingAtlas.reset();
            }
        }
    }
    texture.reset();
    {
        const std::lock_guard lock(mutex_);
        --activeUploads_;
    }
    changed_.notify_all();
}

void TextureManagerImpl::pumpUploads() {
    const auto started = std::chrono::steady_clock::now();
    std::size_t count = 0;
    std::size_t bytesUploaded = 0;
    while (count < UploadCountLimit) {
        if (count > 0 &&
            std::chrono::steady_clock::now() - started >= UploadTimeLimit) {
            return;
        }
        std::shared_ptr<TextureEntry> entry;
        std::unique_ptr<sf::Image> image;
        std::size_t bytes = 0;
        bool collectStatistics;
        {
            const std::lock_guard lock(mutex_);
            if (stopping_ || ready_.empty()) {
                return;
            }
            const auto selected =
                std::min_element(ready_.begin(), ready_.end(), precedes);
            const auto found = entries_.find((*selected)->key);
            if (found == entries_.end() || found->second->ticket != *selected) {
                const std::shared_ptr<DecodeTicket> ticket = *selected;
                removeReadyLocked(ticket);
                ticket->stage = LoadStage::Cancelled;
                changed_.notify_all();
                continue;
            }
            entry = found->second;
            bytes = nextUploadBytes(*entry);
            if (count > 0 && (bytesUploaded >= UploadByteLimit ||
                              bytes > UploadByteLimit - bytesUploaded)) {
                return;
            }
            image = claimUploadLocked(*entry);
            collectStatistics = statistics_ != nullptr;
        }
        upload(entry, std::move(image), bytes, collectStatistics);
        ++count;
        bytesUploaded += bytes;
    }
}

std::size_t TextureManagerImpl::nextUploadBytes(const TextureEntry& entry) {
    if (!entry.ticket->image) {
        return entry.preparingAtlas->nextPageBytes();
    }
    const sf::Vector2u size = entry.ticket->image->getSize();
    if (!entry.area.has_value()) {
        return static_cast<std::size_t>(size.x) * size.y * 4;
    }
    const sf::IntRect& area = *entry.area;
    const sf::Vector2i bounds(size);
    if (area.size.x == 0 || area.size.y == 0 ||
        (area.position.x <= 0 && area.position.y <= 0 &&
         area.size.x >= bounds.x && area.size.y >= bounds.y)) {
        return static_cast<std::size_t>(size.x) * size.y * 4;
    }
    const int width = std::max(
        0, std::min(area.size.x, bounds.x - std::max(0, area.position.x)));
    const int height = std::max(
        0, std::min(area.size.y, bounds.y - std::max(0, area.position.y)));
    return static_cast<std::size_t>(width) * static_cast<std::size_t>(height) *
           4;
}

}  // namespace ludork::global::texture_manager_impl
