#pragma once

#include <cstddef>
#include <cstdint>
#include <exception>
#include <list>
#include <memory>
#include <mutex>
#include <string>

namespace sf {
class Image;
}

namespace ludork::engine {

class AnimationFrame {
public:
    AnimationFrame(const std::string& encoded, bool base64,
                   std::uint64_t generation);
    void prepare();

private:
    friend class AnimationFrameCache;

    const std::string encoded_;
    const bool base64_;
    const std::uint64_t generation_;
    std::once_flag decoded_;
    std::shared_ptr<const sf::Image> image_;
    std::exception_ptr failure_;
    std::size_t bytes_ = 0;
    bool retained_ = false;
    std::list<std::shared_ptr<AnimationFrame>>::iterator position_;
};

}  // namespace ludork::engine
