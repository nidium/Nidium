/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef interface_ios_nidiumtextinput_h__
#define interface_ios_nidiumtextinput_h__

#import <UIKit/UIKit.h>

#include <memory>

#include "Interface/UIInterface.h"

namespace Nidium {
namespace Graphics {
class Paragraph;
}
}

/*
    The field that text is typed in, for the system (the keyboard of the screen, its
    corrections and predictions, the input methods, dictation) : the first responder while a
    field of the application has the focus (UIInterface::startTextInput()), a subview of the
    NidiumView that draws nothing, placed where the caret is (setTextInputArea()).

    The questions of the system are synchronous, the field is the application's : this keeps a
    copy of it (its text, its selection, what is being composed), which the application updates
    (setTextInputState()). What the system does changes the copy at once, and goes to the
    application as on the other platforms : the text typed (UIInterface::textInput()), what is
    composed (textEditing()), Backspace and Return as keys, the selection (textSelect()).
    Offsets are UTF-16 code units, as in the DOM.
*/
@interface NidiumTextInput : UIView <UITextInput>

/* UITextInputTraits */
@property (nonatomic) UIKeyboardType keyboardType;
@property (nonatomic) UIReturnKeyType returnKeyType;
@property (nonatomic) UITextAutocapitalizationType autocapitalizationType;
@property (nonatomic) UITextAutocorrectionType autocorrectionType;
@property (nonatomic) UITextSpellCheckingType spellCheckingType;
@property (nonatomic) UITextSmartQuotesType smartQuotesType;
@property (nonatomic) UITextSmartDashesType smartDashesType;
@property (nonatomic) UITextSmartInsertDeleteType smartInsertDeleteType;
@property (nonatomic, getter=isSecureTextEntry) BOOL secureTextEntry;
@property (nonatomic) BOOL enablesReturnKeyAutomatically;

/* What the keyboard is made for ; it's shown again when it's already there */
- (void)setOptions:(const Nidium::Interface::TextInputOptions &)options;
/* The field of the application, as it is now */
- (void)setText:(NSString *)text selection:(NSRange)selection;
/* Where its caret is in the view, in points : where the view is, when its text isn't known */
- (void)setCaret:(CGRect)caret;
/*
    Where its text is (UIInterface::setTextInputLayout()) : the view is then the field, and the
    system shows the caret, the selection, its handles, the magnifier and the menu
    (UITextInteraction), from the paragraph. A canvas 0 : not known.
*/
- (void)setLayoutCanvas:(uint64_t)canvas
              paragraph:(std::shared_ptr<Nidium::Graphics::Paragraph>)paragraph
                      x:(float)x
                      y:(float)y;
/* At each frame : where the field is now (the page scrolled), and its text, which may be laid out again */
- (void)follow;
/* No field anymore */
- (void)clear;

@end

#endif
