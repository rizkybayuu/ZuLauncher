#import <UIKit/UIKit.h>

@interface ZlIosGLView : UIView
- (void)startDisplayLoop;
- (void)stopDisplayLoop;
- (void)handleAppDidEnterBackground;
- (void)handleAppWillEnterForeground;
- (void)setPresentationController:(UIViewController *)vc;
- (void)applyPickedURL:(NSURL *)url;
@end
