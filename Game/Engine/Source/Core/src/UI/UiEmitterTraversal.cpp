#include <UI/UiEmitterTraversal.hpp>

#include <Emitters/EmitterScheduler.hpp>
#include <UI/EmitterView.hpp>
#include <UI/ListView.hpp>

namespace ludork::engine {

void collectUiEmitters(const std::shared_ptr<ControlBase>& root,
                       EmitterScheduler& scheduler) {
    if (root == nullptr || !root->getVisible()) {
        return;
    }
    if (ListView* list = ludork::Cast<ListView>(root.get())) {
        list->applyPositions();
    }
    if (EmitterView* view = ludork::Cast<EmitterView>(root.get());
        view != nullptr && !view->isDisposed()) {
        scheduler.registerEmitter(view->getEmitter(), view->prepareEmitter(),
                                  false);
    }
    for (const std::shared_ptr<ControlBase>& child : root->getChildren()) {
        collectUiEmitters(child, scheduler);
    }
}

}  // namespace ludork::engine
