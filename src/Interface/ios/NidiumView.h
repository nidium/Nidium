/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef interface_ios_nidiumview_h__
#define interface_ios_nidiumview_h__

#import <UIKit/UIKit.h>

namespace Nidium {
namespace Interface {
class UIKitUIInterface;
}
}

@class NidiumView;

/*
    The keys of a keyboard (an iPad's, the Mac's in the simulator) for a view : their keydown
    and keyup, what they type, and a key that is held repeats. In a field (NidiumTextInput)
    what types goes to the system instead, which gives the text to the field.
*/
@interface NidiumKeys : NSObject
- (instancetype)initWithView:(NidiumView *)view;
/*
    Returns what the system gets (super's pressesBegan) : the field's go up to the view, which
    lets them go by
*/
- (NSSet<UIPress *> *)began:(NSSet<UIPress *> *)presses inField:(BOOL)field composing:(BOOL)composing;
- (NSSet<UIPress *> *)ended:(NSSet<UIPress *> *)presses inField:(BOOL)field;
/* No key repeats anymore */
- (void)stop;
@end

/*
    The view the application is drawn in : MetalContext adds its layer to the
    one of this view. Its touches and the keys of a keyboard go to the
    application (UIKitUIInterface::queueEvent()).
*/
@interface NidiumView : UIView <UIScrollViewDelegate>
@property (nonatomic, assign) Nidium::Interface::UIKitUIInterface *ui;
@property (nonatomic, readonly) NidiumKeys *keys;
/* Gives the size of the window (above the keyboard of the screen) to the application */
- (void)tellSize;
/* At each frame : the window follows the keyboard of the screen while it moves (window.keyboardResize) */
- (void)keyboardStep;
/* Gives the application whether the system is dark (prefers-color-scheme) */
- (void)tellColorScheme;
/* The keyboard moves, and the window with it */
@property (nonatomic, readonly) BOOL keyboardMoves;
/* What the system scrolls by itself once a finger left stops */
- (void)stopMomentum;
@end

/*
    The view of the controller, which has NidiumView : at the size of the screen, unless the
    application needs more than that (its <minsize>, fitSize) ; then the window has that much at
    least, scaled down to fit (a transform : the touches, the keyboard and the text fields are in
    the points of the window)
*/
@interface NidiumContainer : UIView
@property (nonatomic, readonly) NidiumView *nidiumView;
@property (nonatomic) CGSize fitSize;
/* How much the window is scaled down for a size of the screen (1 : not) */
- (CGFloat)scaleFor:(CGSize)size;
@end

#endif
