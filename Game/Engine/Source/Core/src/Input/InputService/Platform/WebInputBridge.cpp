#include "WebInputBridge.hpp"
#include "PlatformInputBridge.hpp"

#if defined(__EMSCRIPTEN__)
#include <emscripten.h>

namespace ludork::engine::platform_input {
namespace {

// clang-format off
EM_JS(void, attachInputListeners, (const char* selector), {
    var canvas = document.querySelector(UTF8ToString(selector));
    var previous = Module['ludorkWebInput'];
    if (previous?.canvas === canvas) return;
    previous?.dispose();
    if (!canvas) return;
    var state = { canvas, active: new Set(), ends: [], pointerFocus: false, focusLost: false };
    var claim = event => {
        if (event.isTrusted && event.target === canvas && !document.hidden) state.pointerFocus = true;
    };
    var start = event => {
        claim(event);
        for (var touch of event.changedTouches) {
            if (state.active.size < 32) state.active.add(touch.identifier);
        }
    };
    var end = event => {
        for (var touch of event.changedTouches) {
            if (state.active.delete(touch.identifier)) state.ends.push(event.type === 'touchcancel');
        }
    };
    var release = () => {
        state.pointerFocus = false;
        state.focusLost = true;
        for (var ignored of state.active) state.ends.push(true);
        state.active.clear();
    };
    var blur = event => {
        if (event.isTrusted && (event.target === window || event.target === canvas)) release();
    };
    var focusIn = event => { if (event.isTrusted && event.target !== canvas) release(); };
    var hidden = () => { if (document.hidden) release(); };
    canvas.addEventListener('pointerdown', claim, true);
    canvas.addEventListener('touchstart', start, true);
    canvas.addEventListener('touchend', end, true);
    canvas.addEventListener('touchcancel', end, true);
    window.addEventListener('blur', blur, true);
    document.addEventListener('focusin', focusIn, true);
    document.addEventListener('visibilitychange', hidden, true);
    state.dispose = () => {
        canvas.removeEventListener('pointerdown', claim, true);
        canvas.removeEventListener('touchstart', start, true);
        canvas.removeEventListener('touchend', end, true);
        canvas.removeEventListener('touchcancel', end, true);
        window.removeEventListener('blur', blur, true);
        document.removeEventListener('focusin', focusIn, true);
        document.removeEventListener('visibilitychange', hidden, true);
    };
    Module['ludorkWebInput'] = state;
});

EM_JS(void, detachInputListeners, (), {
    Module['ludorkWebInput']?.dispose();
    delete Module['ludorkWebInput'];
});

EM_JS(bool, hasCanvasPointerFocus, (), {
    var state = Module['ludorkWebInput'];
    return !!state && state.pointerFocus && !document.hidden && document.activeElement === state.canvas;
});

EM_JS(bool, consumeFocusLoss, (), {
    var state = Module['ludorkWebInput'];
    if (!state?.focusLost) return false;
    state.focusLost = false;
    return true;
});

EM_JS(bool, consumeTouchCancellation, (), {
    return Module['ludorkWebInput']?.ends.shift() === true;
});
// clang-format on

}  // namespace

bool hasWindowFocus(const sf::WindowBase& window) {
    return window.hasFocus() || hasCanvasPointerFocus();
}

void attachWebInput(sf::WindowBase& window) {
    attachInputListeners(window.getNativeHandle());
}

void detachWebInput() noexcept {
    detachInputListeners();
}

bool consumeWebFocusLoss() {
    return consumeFocusLoss();
}

bool consumeWebTouchCancellation() {
    return consumeTouchCancellation();
}

}  // namespace ludork::engine::platform_input
#endif
