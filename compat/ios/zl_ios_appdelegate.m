#import "zl_ios_appdelegate.h"
#import "zl_ios_glview.h"

@interface ZlRootViewController : UIViewController <UIDocumentPickerDelegate>
@property (nonatomic, strong) ZlIosGLView *glView;
@end

@implementation ZlRootViewController

- (void)viewDidLoad {
    [super viewDidLoad];
    self.view.backgroundColor = [UIColor colorWithRed:0.086 green:0.106 blue:0.133 alpha:1.0];
    self.glView = [[ZlIosGLView alloc] initWithFrame:self.view.bounds];
    self.glView.translatesAutoresizingMaskIntoConstraints = NO;
    [self.glView setPresentationController:self];
    [self.view addSubview:self.glView];
    UILayoutGuide *safe = self.view.safeAreaLayoutGuide;
    [NSLayoutConstraint activateConstraints:@[
        [self.glView.topAnchor constraintEqualToAnchor:safe.topAnchor],
        [self.glView.bottomAnchor constraintEqualToAnchor:safe.bottomAnchor],
        [self.glView.leadingAnchor constraintEqualToAnchor:safe.leadingAnchor],
        [self.glView.trailingAnchor constraintEqualToAnchor:safe.trailingAnchor],
    ]];
    [self.glView startDisplayLoop];
}

- (BOOL)prefersStatusBarHidden {
    return YES;
}

- (void)documentPicker:(UIDocumentPickerViewController *)controller didPickDocumentsAtURLs:(NSArray<NSURL *> *)urls {
    (void)controller;
    if (urls.count > 0) {
        [self.glView applyPickedURL:urls.firstObject];
    }
}

@end

@implementation ZlIosAppDelegate

- (BOOL)application:(UIApplication *)application didFinishLaunchingWithOptions:(NSDictionary *)launchOptions {
    (void)application; (void)launchOptions;
    self.window = [[UIWindow alloc] initWithFrame:[UIScreen mainScreen].bounds];
    self.window.rootViewController = [[ZlRootViewController alloc] init];
    [self.window makeKeyAndVisible];
    return YES;
}

- (void)applicationDidEnterBackground:(UIApplication *)application {
    (void)application;
    ZlRootViewController *rvc = (ZlRootViewController *)self.window.rootViewController;
    [rvc.glView handleAppDidEnterBackground];
}

- (void)applicationWillEnterForeground:(UIApplication *)application {
    (void)application;
    ZlRootViewController *rvc = (ZlRootViewController *)self.window.rootViewController;
    [rvc.glView handleAppWillEnterForeground];
}

@end
