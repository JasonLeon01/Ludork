#include <Manager/SoundLoadRequest.hpp>

bool SoundLoadRequest::isReady() const {
    if (task_) {
        if (!task_->ready()) {
            return false;
        }
        task_->wait();
    }
    return true;
}
