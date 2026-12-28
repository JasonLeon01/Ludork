#pragma once
#include <Manager/FontManager.hpp>
#include <Runtime/ConcurrentResourceCache.hpp>
#include <shared_mutex>
#include <unordered_map>
#include <cstdint>

struct FontManager::Impl {
    ludork::runtime::ConcurrentResourceCache<sf::Font> resources;
    std::shared_mutex mutex;
    std::unordered_map<std::string, std::shared_ptr<sf::Font>> fonts;
    std::unordered_map<std::string, std::string> filenames;
    std::unordered_map<std::string, std::string> familyByFilename;
    std::uint64_t generation = 0;
};
