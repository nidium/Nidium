/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    The application of iOS : a scene (UIKit requires them) whose window has one
    view, the one nidium draws in (NidiumView). The application is the NML
    given as the first argument (simctl launch <device> <identifier> <path>),
    relative to Documents if it isn't absolute, else the one the bundle is made
    of (NIDIUM_APP, in app/), else the one of src/Embed (embed://default.nml).
*/
#import <UIKit/UIKit.h>

#include <time.h>
#include <unistd.h>

#include <vector>

#include "Interface/ios/NidiumView.h"
#include "Interface/ios/System.h"
#include "Interface/ios/UIKitUIInterface.h"

/* The file is built without ARC : what is kept is retained by hand */

unsigned long _ape_seed;

namespace Nidium {
namespace Interface {
SystemInterface *SystemInterface::_interface = new System();
UIInterface *__NidiumUI;
} // namespace Interface
} // namespace Nidium

using Nidium::Interface::System;
using Nidium::Interface::UIKitUIInterface;

// {{{ NidiumViewController
@interface NidiumViewController : UIViewController
@end

static UIKitUIInterface *g_UI = nullptr;

@implementation NidiumViewController

- (void)loadView
{
    self.view = [[[NidiumContainer alloc] initWithFrame:CGRectZero] autorelease];
}

- (void)viewDidAppear:(BOOL)animated
{
    [super viewDidAppear:animated];

    /* The keys of a keyboard go to the view */
    [static_cast<NidiumContainer *>(self.view).nidiumView becomeFirstResponder];
}

/* What the application asks for (<orientation>) */
- (UIInterfaceOrientationMask)supportedInterfaceOrientations
{
    return static_cast<UIInterfaceOrientationMask>(UIKitUIInterface::SupportedOrientations());
}

/* The bars of the system, as the application asked (window.statusBarText..., <statusbar>) */
- (UIStatusBarStyle)preferredStatusBarStyle
{
    if (!g_UI) {
        return UIStatusBarStyleDefault;
    }

    switch (g_UI->getSystemBars().statusBarText) {
        case Nidium::Interface::UIInterface::kStatusBarText_Dark:
            return UIStatusBarStyleDarkContent;
        case Nidium::Interface::UIInterface::kStatusBarText_Light:
            return UIStatusBarStyleLightContent;
        default:
            return UIStatusBarStyleDefault;
    }
}

- (BOOL)prefersStatusBarHidden
{
    return g_UI && g_UI->getSystemBars().statusBarHidden;
}

- (UIStatusBarAnimation)preferredStatusBarUpdateAnimation
{
    return UIStatusBarAnimationFade;
}

- (BOOL)prefersHomeIndicatorAutoHidden
{
    return g_UI && g_UI->getSystemBars().homeIndicatorHidden;
}

- (UIRectEdge)preferredScreenEdgesDeferringSystemGestures
{
    return g_UI && g_UI->getSystemBars().edgeGesturesDeferred ? UIRectEdgeAll : UIRectEdgeNone;
}

@end
// }}}

// {{{ The application
/*
    The engine belongs to the application, not to a scene : a scene the system
    discarded (in the background) and connects again gets a new view, where the
    application goes on.
*/
/* The application, the first time a scene connects : it has a view to draw in */
static void StartApplication(NidiumView *view, UIWindow *window)
{
    static_cast<System *>(Nidium::Interface::SystemInterface::GetInstance())
        ->setBackingStorePixelRatio(window.traitCollection.displayScale);

    g_UI                          = new UIKitUIInterface();
    Nidium::Interface::__NidiumUI = g_UI;
    g_UI->setView(view);

    NSArray<NSString *> *arguments = [NSProcessInfo processInfo].arguments;
    const char *path               = "embed://default.nml";

    /* process.argv : the ones devicectl (or Xcode) gives, kept for the life of the process */
    static std::vector<char *> argv;

    for (NSString *one in arguments) {
        argv.push_back(strdup(one.UTF8String));
    }

    argv.push_back(nullptr);
    g_UI->setArguments(static_cast<int>(arguments.count), argv.data());

    /*
        What the system adds (-NSDocumentRevisionsDebugMode YES...) starts with a dash. A path that
        isn't absolute nor a URL is in Documents, where an application can be copied (devicectl device
        copy to --domain-type appDataContainer, then the path from Documents)
    */
    NSString *argument = arguments.count > 1 && ![arguments[1] hasPrefix:@"-"] ? arguments[1] : nil;

    if (argument && ![argument hasPrefix:@"/"] && [argument rangeOfString:@"://"].location == NSNotFound) {
        NSString *documents
            = NSSearchPathForDirectoriesInDomains(NSDocumentDirectory, NSUserDomainMask, YES).firstObject;

        argument = [documents stringByAppendingPathComponent:argument];
    }

    /* An application the bundle is made of (NIDIUM_APP : its files are in app/, Info.plist says which NML) */
    NSString *bundled = [[NSBundle mainBundle] objectForInfoDictionaryKey:@"NidiumApplication"];

    if (argument) {
        path = argument.UTF8String;
    } else if ([bundled isKindOfClass:[NSString class]] && bundled.length > 0) {
        path = [[NSBundle mainBundle].resourcePath stringByAppendingPathComponent:bundled].UTF8String;
    }

    _ape_seed = time(NULL) ^ (getpid() << 16);

    if (!g_UI->runApplication(path)) {
        g_UI->applicationFailed("its file wasn't found");
        return;
    }

    g_UI->runLoop();
}
// }}}

// {{{ NidiumSceneDelegate
@interface NidiumSceneDelegate : UIResponder <UIWindowSceneDelegate>
@property (nonatomic, retain) UIWindow *window;
@end

@implementation NidiumSceneDelegate

@synthesize window;

- (void)scene:(UIScene *)scene willConnectToSession:(UISceneSession *)session
      options:(UISceneConnectionOptions *)options
{
    UIWindowScene *windowScene = static_cast<UIWindowScene *>(scene);
    UIWindow *win              = [[[UIWindow alloc] initWithWindowScene:windowScene] autorelease];
    NidiumViewController *root = [[[NidiumViewController alloc] init] autorelease];

    win.rootViewController = root;
    self.window            = win;
    [win makeKeyAndVisible];

    /* The view has the size of the window from here */
    NidiumContainer *container = static_cast<NidiumContainer *>(root.view);
    NidiumView *view           = container.nidiumView;

    container.frame = win.bounds;
    [container layoutIfNeeded];

    if (g_UI) {
        /* Connected again : the application goes on in the new view */
        g_UI->setView(view);
        g_UI->setActive(true);
    } else {
        StartApplication(view, win);
    }
}

/* Nothing is drawn in the background : the GPU can't be used there */
- (void)sceneDidEnterBackground:(UIScene *)scene
{
    if (g_UI) {
        g_UI->setActive(false);
    }
}

- (void)sceneWillEnterForeground:(UIScene *)scene
{
    if (g_UI) {
        g_UI->setActive(true);
    }
}

/* The system discarded the scene (the application stays) : its view goes */
- (void)sceneDidDisconnect:(UIScene *)scene
{
    if (g_UI) {
        g_UI->setActive(false);
        g_UI->setView(nullptr);
    }
}

- (void)dealloc
{
    [window release];
    [super dealloc];
}

@end
// }}}

// {{{ NidiumAppDelegate
@interface NidiumAppDelegate : UIResponder <UIApplicationDelegate>
@end

@implementation NidiumAppDelegate

- (BOOL)application:(UIApplication *)application didFinishLaunchingWithOptions:(NSDictionary *)options
{
    return YES;
}

- (UISceneConfiguration *)application:(UIApplication *)application
    configurationForConnectingSceneSession:(UISceneSession *)session
                                   options:(UISceneConnectionOptions *)options
{
    UISceneConfiguration *configuration =
        [[[UISceneConfiguration alloc] initWithName:@"Default" sessionRole:session.role] autorelease];

    configuration.delegateClass = [NidiumSceneDelegate class];

    return configuration;
}

- (void)applicationDidReceiveMemoryWarning:(UIApplication *)application
{
    if (g_UI) {
        g_UI->memoryWarning();
    }
}

@end
// }}}

int main(int argc, char *argv[])
{
    @autoreleasepool {
        return UIApplicationMain(argc, argv, nil, NSStringFromClass([NidiumAppDelegate class]));
    }
}
