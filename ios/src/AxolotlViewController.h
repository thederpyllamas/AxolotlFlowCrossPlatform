#pragma once

#import <UIKit/UIKit.h>

@interface AxolotlViewController : UIViewController
- (void)handleAppWillResignActive;
- (void)handleAppDidBecomeActive;
- (void)handleAppWillTerminate;
@end

@interface AxolotlAppDelegate : UIResponder <UIApplicationDelegate>
@property (nonatomic, strong) UIWindow* window;
@property (nonatomic, strong) AxolotlViewController* rootVc;
@end
