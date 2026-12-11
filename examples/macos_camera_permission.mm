#import <AVFoundation/AVFoundation.h>
#include <iostream>
#include <stdexcept>

void requestMacCameraAccess()
{
    @autoreleasepool
    {
        const auto status = [AVCaptureDevice authorizationStatusForMediaType:AVMediaTypeVideo];
        if (status == AVAuthorizationStatusAuthorized) return;
        if (status == AVAuthorizationStatusNotDetermined)
        {
            std::cout << "Waiting for macOS camera permission. Choose Allow in the dialog.\n" << std::flush;
            __block BOOL completed = NO;
            __block BOOL granted = NO;
            [AVCaptureDevice requestAccessForMediaType:AVMediaTypeVideo completionHandler:^(BOOL allowed) {
                dispatch_async(dispatch_get_main_queue(), ^{
                    granted = allowed;
                    completed = YES;
                });
            }];
            NSDate* deadline = [NSDate dateWithTimeIntervalSinceNow:60.0];
            while (!completed && [deadline timeIntervalSinceNow] > 0)
                [[NSRunLoop mainRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.1]];
            if (granted) return;
        }
        throw std::runtime_error("Camera access unavailable. Enable it in System Settings > Privacy & Security > Camera for the app that launched RailFlow.");
    }
}
