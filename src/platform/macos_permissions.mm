#include "platform/macos_audio.h"
#include <atomic>
#import <AVFoundation/AVFoundation.h>

namespace tpl::platform::device {
bool microphone_authorized(std::string& error) {
    static std::atomic<bool> pending = false;
    switch ([AVCaptureDevice authorizationStatusForMediaType:AVMediaTypeAudio]) {
    case AVAuthorizationStatusAuthorized:
        return true;
    case AVAuthorizationStatusNotDetermined:
        error = "Allow microphone access in the macOS permission prompt";
        if (!pending.exchange(true)) {
            [AVCaptureDevice requestAccessForMediaType:AVMediaTypeAudio completionHandler:^(BOOL) {
                pending.store(false);
            }];
        }
        return false;
    default:
        error = "Microphone access denied; enable this app in System Settings > Privacy & Security > Microphone";
        return false;
    }
}
}
