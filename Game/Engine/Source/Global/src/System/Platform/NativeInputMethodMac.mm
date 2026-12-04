#include "NativeInputMethod.hpp"

#import <AppKit/AppKit.h>
#include <SFML/Window/CocoaInput.hpp>

namespace ludork::global {
namespace {

NSTextInputContext* controlledInputContext = nil;
NSArray<NSString*>* previousAllowedInputSourceLocales = nil;
NSString* previousInputSource = nil;
bool inputMethodDisabled = false;

void clearSavedInputContext() noexcept {
    [controlledInputContext release];
    [previousAllowedInputSourceLocales release];
    [previousInputSource release];
    controlledInputContext = nil;
    previousAllowedInputSourceLocales = nil;
    previousInputSource = nil;
    inputMethodDisabled = false;
}

void restoreInputContext() noexcept {
    if (!inputMethodDisabled) {
        return;
    }
    [controlledInputContext discardMarkedText];
    [controlledInputContext
        setAllowedInputSourceLocales:previousAllowedInputSourceLocales];
    if (previousInputSource != nil &&
        [[controlledInputContext keyboardInputSources]
            containsObject:previousInputSource]) {
        [controlledInputContext
            setSelectedKeyboardInputSource:previousInputSource];
    }
    clearSavedInputContext();
}

}  // namespace

bool setNativeInputMethodDisabled(sf::WindowHandle windowHandle,
                                  bool disabled) noexcept {
    @autoreleasepool {
        if (!disabled) {
            if (!inputMethodDisabled) {
                return true;
            }
            restoreInputContext();
            return true;
        }
        NSTextInputContext* inputContext =
            sf::macOS::getTextInputContext(windowHandle);
        if (inputContext == nil) {
            return false;
        }
        if (inputMethodDisabled && controlledInputContext == inputContext) {
            return true;
        }
        restoreInputContext();
        controlledInputContext = [inputContext retain];
        previousAllowedInputSourceLocales =
            [[inputContext allowedInputSourceLocales] copy];
        previousInputSource = [[inputContext selectedKeyboardInputSource] copy];
        [inputContext discardMarkedText];
        [inputContext setAllowedInputSourceLocales:@[
            NSAllRomanInputSourcesLocaleIdentifier
        ]];
        inputMethodDisabled = true;
        return true;
    }
}

bool isNativeWindowLiveResizing(sf::WindowHandle windowHandle) noexcept {
    @autoreleasepool {
        id nativeHandle = static_cast<id>(windowHandle);
        NSView* rootView = nil;
        if ([nativeHandle isKindOfClass:[NSWindow class]]) {
            rootView = [static_cast<NSWindow*>(nativeHandle) contentView];
        } else if ([nativeHandle isKindOfClass:[NSView class]]) {
            rootView = static_cast<NSView*>(nativeHandle);
        }
        return [rootView inLiveResize];
    }
}

void restoreNativeInputMethod() noexcept {
    @autoreleasepool {
        restoreInputContext();
    }
}

}  // namespace ludork::global
