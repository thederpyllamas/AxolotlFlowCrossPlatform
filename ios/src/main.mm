#import "AxolotlViewController.h"

@implementation AxolotlAppDelegate

- (BOOL)application:(UIApplication*)application didFinishLaunchingWithOptions:(NSDictionary*)launchOptions {
    (void)application;
    (void)launchOptions;

    CGRect bounds = [[UIScreen mainScreen] bounds];
    self.window = [[UIWindow alloc] initWithFrame:bounds];
    self.rootVc = [[AxolotlViewController alloc] init];
    self.window.rootViewController = self.rootVc;
    [self.window makeKeyAndVisible];
    return YES;
}

- (void)applicationWillResignActive:(UIApplication*)application {
    (void)application;
    [self.rootVc handleAppWillResignActive];
}

- (void)applicationDidBecomeActive:(UIApplication*)application {
    (void)application;
    [self.rootVc handleAppDidBecomeActive];
}

- (void)applicationWillTerminate:(UIApplication*)application {
    (void)application;
    [self.rootVc handleAppWillTerminate];
}

@end

int main(int argc, char* argv[]) {
    @autoreleasepool {
        return UIApplicationMain(argc, argv, nil, NSStringFromClass([AxolotlAppDelegate class]));
    }
}
