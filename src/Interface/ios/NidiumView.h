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

/*
    The view the application is drawn in : MetalContext adds its layer to the
    one of this view. Its touches and the keys of a keyboard go to the
    application (UIKitUIInterface::queueEvent()).
*/
@interface NidiumView : UIView <UIScrollViewDelegate>
@property (nonatomic, assign) Nidium::Interface::UIKitUIInterface *ui;
/* What the system scrolls by itself once a finger left stops */
- (void)stopMomentum;
@end

#endif
