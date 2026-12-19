/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#import "NidiumTextInput.h"

#include <string>

#import "NidiumView.h"
#include "Frontend/Context.h"
#include "Frontend/InputHandler.h"
#include "Graphics/CanvasHandler.h"
#include "Graphics/Paragraph.h"
#include "UIKitUIInterface.h"
#include "modules/skparagraph/include/Paragraph.h"

using Nidium::Frontend::InputEvent;
using Nidium::Graphics::CanvasHandler;
using Nidium::Graphics::Paragraph;
using Nidium::Interface::TextInputOptions;
using Nidium::Interface::UIKitUIInterface;

static const NSRange kNoRange = {NSNotFound, 0};

// {{{ Positions and ranges : offsets in the text
@interface NidiumTextPosition : UITextPosition
@property (nonatomic, readonly) NSUInteger offset;
+ (instancetype)at:(NSUInteger)offset;
@end

@implementation NidiumTextPosition
@synthesize offset = m_Offset;

+ (instancetype)at:(NSUInteger)offset
{
    NidiumTextPosition *position = [[[NidiumTextPosition alloc] init] autorelease];

    position->m_Offset = offset;

    return position;
}
@end

@interface NidiumTextRange : UITextRange
@property (nonatomic, readonly) NSRange range;
+ (instancetype)with:(NSRange)range;
@end

@implementation NidiumTextRange
@synthesize range = m_Range;

+ (instancetype)with:(NSRange)range
{
    NidiumTextRange *textRange = [[[NidiumTextRange alloc] init] autorelease];

    textRange->m_Range = range;

    return textRange;
}

- (UITextPosition *)start
{
    return [NidiumTextPosition at:m_Range.location];
}

- (UITextPosition *)end
{
    return [NidiumTextPosition at:NSMaxRange(m_Range)];
}

- (BOOL)isEmpty
{
    return m_Range.length == 0;
}
@end

/* A rectangle of the selection, as UIKit draws it */
@interface NidiumSelectionRect : UITextSelectionRect
{
@public
    CGRect m_Rect;
    BOOL m_Start, m_End;
}
@end

@implementation NidiumSelectionRect
- (CGRect)rect
{
    return m_Rect;
}

- (NSWritingDirection)writingDirection
{
    return NSWritingDirectionNatural;
}

- (BOOL)containsStart
{
    return m_Start;
}

- (BOOL)containsEnd
{
    return m_End;
}

- (BOOL)isVertical
{
    return NO;
}
@end

static NSUInteger OffsetOf(UITextPosition *position)
{
    return [position isKindOfClass:[NidiumTextPosition class]] ? static_cast<NidiumTextPosition *>(position).offset : 0;
}

static NSRange RangeOf(UITextRange *range)
{
    return [range isKindOfClass:[NidiumTextRange class]] ? static_cast<NidiumTextRange *>(range).range : kNoRange;
}
// }}}

@implementation NidiumTextInput
{
    NSMutableString *m_Text;
    NSRange m_Selected;
    /* What is being composed : kNoRange when nothing is */
    NSRange m_Marked;
    UITextInputStringTokenizer *m_Tokenizer;
    NSDictionary *m_MarkedStyle;
    id<UITextInputDelegate> m_InputDelegate;
    /* Where the caret is when the text isn't known (setCaret:) */
    CGRect m_Caret;
    /* Where the text is : its canvas (0 : not known), its paragraph, where it is in the canvas */
    uint64_t m_Canvas;
    std::shared_ptr<Paragraph> m_Paragraph;
    float m_X, m_Y;
    /* What UIKit was told last (follow) : the paragraph laid out again, or moved in its canvas */
    uint32_t m_Revision;
    /* What the selection shown was (follow) */
    NSRange m_Shown;
    /* The gestures, the magnifier and the menu ; the caret, the selection and its handles */
    UITextInteraction *m_Interaction;
    UITextSelectionDisplayInteraction *m_Display;
}

@synthesize keyboardType, returnKeyType, autocapitalizationType, autocorrectionType, spellCheckingType;
@synthesize smartQuotesType, smartDashesType, smartInsertDeleteType, secureTextEntry, enablesReturnKeyAutomatically;

/* Not retained : the system owns it (the property is weak, which needs ARC to be synthesized) */
- (id<UITextInputDelegate>)inputDelegate
{
    return m_InputDelegate;
}

- (void)setInputDelegate:(id<UITextInputDelegate>)delegate
{
    m_InputDelegate = delegate;
}

- (instancetype)initWithFrame:(CGRect)frame
{
    self = [super initWithFrame:frame];

    if (self) {
        /*
            It draws nothing. The touches in it are for the interaction, and still the application's
            (touchesBegan:). Always : UIKit takes the first responder from a view that stops taking
            them, and the keyboard would go and come back between two fields.
        */
        self.userInteractionEnabled = YES;
        self.opaque                 = NO;
        self.backgroundColor        = [UIColor clearColor];

        m_Text     = [[NSMutableString alloc] init];
        m_Selected = NSMakeRange(0, 0);
        m_Marked   = kNoRange;

        /* Before it's the first responder : it starts then */
        m_Interaction           = [[UITextInteraction textInteractionForMode:UITextInteractionModeEditable] retain];
        m_Interaction.textInput = self;
        [self addInteraction:m_Interaction];

        /*
            It comes with its own display of the caret, the selection and the handles, which it only
            activates after one of its gestures : this activates it while the field is typed in (another
            one would show everything twice)
        */
        for (id<UIInteraction> interaction in self.interactions) {
            if ([(NSObject *)interaction isKindOfClass:[UITextSelectionDisplayInteraction class]]) {
                m_Display = [static_cast<UITextSelectionDisplayInteraction *>(interaction) retain];
            }
        }

        if (!m_Display) {
            m_Display = [[UITextSelectionDisplayInteraction alloc] initWithTextInput:self delegate:nil];
            [self addInteraction:m_Display];
        }
    }

    return self;
}

- (void)dealloc
{
    [self removeInteraction:m_Interaction];
    [m_Interaction release];
    [self removeInteraction:m_Display];
    [m_Display release];

    [m_Text release];
    [m_Tokenizer release];
    [m_MarkedStyle release];
    [super dealloc];
}

- (UIKitUIInterface *)ui
{
    UIView *view = self.superview;

    return [view isKindOfClass:[NidiumView class]] ? static_cast<NidiumView *>(view).ui : nullptr;
}

- (BOOL)canBecomeFirstResponder
{
    return YES;
}

/* The caret and the selection are shown while it's typed in, where the text is known */
- (BOOL)becomeFirstResponder
{
    BOOL became = [super becomeFirstResponder];

    m_Display.activated = became && m_Canvas != 0;
    /* (it doesn't, unless it's told) */
    m_Display.cursorView.blinking = YES;

    return became;
}

- (BOOL)resignFirstResponder
{
    BOOL resigned = [super resignFirstResponder];

    if (resigned) {
        m_Display.activated = NO;
    }

    return resigned;
}

// {{{ The field of the application
- (void)setOptions:(const TextInputOptions &)options
{
    const std::string &type = options.type;

    self.keyboardType = type == "email"     ? UIKeyboardTypeEmailAddress
                        : type == "url"     ? UIKeyboardTypeURL
                        : type == "tel"     ? UIKeyboardTypePhonePad
                        : type == "number"  ? UIKeyboardTypeNumberPad
                        : type == "decimal" ? UIKeyboardTypeDecimalPad
                        : type == "search"  ? UIKeyboardTypeWebSearch
                                            : UIKeyboardTypeDefault;

    const std::string &enter = options.enterKey;

    self.returnKeyType = enter == "done"     ? UIReturnKeyDone
                         : enter == "go"     ? UIReturnKeyGo
                         : enter == "next"   ? UIReturnKeyNext
                         : enter == "search" ? UIReturnKeySearch
                         : enter == "send"   ? UIReturnKeySend
                                             : UIReturnKeyDefault;

    const std::string &capitalize = options.autocapitalize;

    self.autocapitalizationType = capitalize == "none"         ? UITextAutocapitalizationTypeNone
                                  : capitalize == "words"      ? UITextAutocapitalizationTypeWords
                                  : capitalize == "characters" ? UITextAutocapitalizationTypeAllCharacters
                                                               : UITextAutocapitalizationTypeSentences;

    /* Addresses and secrets are typed as they are */
    bool verbatim = type == "email" || type == "url" || type == "password";

    self.autocorrectionType    = options.autocorrect ? UITextAutocorrectionTypeYes : UITextAutocorrectionTypeNo;
    self.spellCheckingType     = options.autocorrect ? UITextSpellCheckingTypeYes : UITextSpellCheckingTypeNo;
    self.smartQuotesType       = verbatim ? UITextSmartQuotesTypeNo : UITextSmartQuotesTypeDefault;
    self.smartDashesType       = verbatim ? UITextSmartDashesTypeNo : UITextSmartDashesTypeDefault;
    self.smartInsertDeleteType = verbatim ? UITextSmartInsertDeleteTypeNo : UITextSmartInsertDeleteTypeDefault;
    self.secureTextEntry       = type == "password";

    if (self.isFirstResponder) {
        /* From a field to another : the keyboard of the new one */
        [self reloadInputViews];
    }
}

- (NSRange)clamp:(NSRange)range in:(NSString *)text
{
    NSUInteger length = text.length;
    NSUInteger start  = MIN(range.location, length);

    return NSMakeRange(start, MIN(range.length, length - start));
}

- (void)setText:(NSString *)text selection:(NSRange)selection
{
    selection = [self clamp:selection in:text];

    bool textChanged = ![m_Text isEqualToString:text];
    /*
        While something is composed the selection is the one of the input method (the field
        only has a caret in it)
    */
    bool selectionChanged = !NSEqualRanges(selection, m_Selected) && (m_Marked.location == NSNotFound || textChanged);

    if (!textChanged && !selectionChanged) {
        return;
    }

    /* The field changed by itself (a key it handled, a script) : the system starts again from it */
    if (textChanged) {
        [self.inputDelegate textWillChange:self];
    }

    [self.inputDelegate selectionWillChange:self];

    if (textChanged) {
        [m_Text setString:text];
        m_Marked = kNoRange;
    }

    m_Selected = selection;

    [self.inputDelegate selectionDidChange:self];

    if (textChanged) {
        [self.inputDelegate textDidChange:self];
    }
}

- (void)setCaret:(CGRect)caret
{
    caret.size.width  = MAX(caret.size.width, 1);
    caret.size.height = MAX(caret.size.height, 1);
    m_Caret           = caret;

    if (!m_Canvas && !CGRectEqualToRect(self.frame, caret)) {
        self.frame = caret;
    }
}

- (void)setLayoutCanvas:(uint64_t)canvas
              paragraph:(std::shared_ptr<Paragraph>)paragraph
                      x:(float)x
                      y:(float)y
{
    const bool moved = canvas != m_Canvas || paragraph != m_Paragraph || x != m_X || y != m_Y;

    m_Canvas    = paragraph ? canvas : 0;
    m_Paragraph = m_Canvas ? std::move(paragraph) : nullptr;
    m_X         = x;
    m_Y         = y;


    if (!m_Canvas) {
        self.frame = m_Caret;
    }

    m_Display.activated            = m_Canvas != 0 && self.isFirstResponder;
    m_Display.cursorView.blinking = YES;

    [self follow];

    if (moved && m_Canvas) {
        [self geometryChanged];
    }
}

- (CanvasHandler *)canvas
{
    UIKitUIInterface *ui = self.ui;

    if (!m_Canvas || !ui || !ui->getNidiumContext()) {
        return nullptr;
    }

    return ui->getNidiumContext()->getCanvasByIdx(m_Canvas);
}

/* The text or the selection moved : UIKit draws its caret, its selection and its handles again */
- (void)geometryChanged
{
    m_Revision = m_Paragraph ? m_Paragraph->revision() : 0;
    m_Shown    = m_Selected;

    [m_Display setNeedsSelectionUpdate];
    /* Shown at once where it is now, then it blinks again */
    [m_Display.cursorView resetBlinkAnimation];
}

- (void)follow
{
    if (!m_Canvas) {
        return;
    }

    CanvasHandler *canvas = self.canvas;

    if (!canvas) {
        return;
    }

    CGRect place = CGRectMake(canvas->getComputedAbsoluteLeft(), canvas->getComputedAbsoluteTop(),
                              MAX(canvas->getComputedWidth(), 1), MAX(canvas->getComputedHeight(), 1));

    if (!CGRectEqualToRect(self.frame, place)) {
        self.frame = place;
    }

    if ((m_Paragraph && m_Paragraph->revision() != m_Revision) || !NSEqualRanges(m_Shown, m_Selected)) {
        [self geometryChanged];
    }
}

- (Paragraph *)paragraph
{
    return m_Canvas && self.canvas && m_Paragraph && m_Paragraph->get() ? m_Paragraph.get() : nullptr;
}

/* Where the caret before |offset| is, in the view */
- (CGRect)caretAt:(NSUInteger)offset
{
    Paragraph *paragraph = self.paragraph;
    float x = 0, top = 0, height = 0;

    if (!paragraph) {
        return self.bounds;
    }

    if (!paragraph->caret(MIN(offset, m_Text.length), &x, &top, &height)) {
        return CGRectMake(m_X, m_Y, 2, MAX(paragraph->get()->getHeight(), 1));
    }

    return CGRectMake(m_X + x - 1, m_Y + top, 2, height);
}

- (void)clear
{
    [self setLayoutCanvas:0 paragraph:nullptr x:0 y:0];
    [m_Text setString:@""];
    m_Selected = NSMakeRange(0, 0);
    m_Marked   = kNoRange;
}
// }}}

// {{{ What the system does : the copy, then the application
- (void)replace:(NSRange)range with:(NSString *)text
{
    [m_Text replaceCharactersInRange:[self clamp:range in:m_Text] withString:text];
}

/* A key for the application, pressed and released : the field does what it does on the other platforms */
- (void)key:(int)code
{
    UIKitUIInterface *ui = self.ui;

    if (ui) {
        ui->queueTextEvent([ui, code] {
            ui->keyEvent(code, 0, 0, false, false);
            ui->keyEvent(code, 0, 0, false, true);
        });
    }
}

- (BOOL)hasText
{
    return m_Text.length > 0;
}

- (void)insertText:(NSString *)text
{
    UIKitUIInterface *ui = self.ui;
    bool composing       = m_Marked.location != NSNotFound;

    if ([text isEqualToString:@"\n"]) {
        /* Return : a new line, or the form is sent, as the key does */
        [self unmarkText];
        [self key:13];

        return;
    }

    NSRange range = composing ? m_Marked : m_Selected;

    [self replace:range with:text];

    m_Selected = NSMakeRange(range.location + text.length, 0);
    m_Marked   = kNoRange;

    if (ui) {
        std::string typed = text.UTF8String;

        ui->queueTextEvent([ui, typed, composing] {
            if (composing) {
                /* What was composed is replaced by what it gave */
                ui->textEditing("", 0, 0);
            }

            ui->textInput(typed.c_str());
        });
    }
}

- (void)deleteBackward
{
    if (m_Marked.location != NSNotFound) {
        /* In what is composed */
        NSString *marked = [m_Text substringWithRange:m_Marked];
        NSString *left   = marked.length > 0
                               ? [marked substringToIndex:[marked rangeOfComposedCharacterSequenceAtIndex:marked.length - 1].location]
                               : @"";

        [self setMarkedText:left selectedRange:NSMakeRange(left.length, 0)];

        return;
    }

    NSRange range = m_Selected;

    if (range.length == 0 && range.location > 0) {
        range = [m_Text rangeOfComposedCharacterSequenceAtIndex:range.location - 1];
    }

    [self replace:range with:@""];
    m_Selected = NSMakeRange(range.location, 0);

    [self key:8];
}

- (void)replaceRange:(UITextRange *)textRange withText:(NSString *)text
{
    UIKitUIInterface *ui = self.ui;
    NSRange range        = [self clamp:RangeOf(textRange) in:m_Text];

    if (range.location == NSNotFound) {
        return;
    }

    /* A correction, a prediction, dictation */
    [self replace:range with:text];

    m_Selected = NSMakeRange(range.location + text.length, 0);
    m_Marked   = kNoRange;

    if (ui) {
        int start = static_cast<int>(range.location), end = static_cast<int>(NSMaxRange(range));
        std::string typed = text.UTF8String;

        ui->queueTextEvent([ui, start, end, typed] {
            ui->textSelect(start, end);

            if (typed.empty()) {
                ui->keyEvent(8, 0, 0, false, false);
                ui->keyEvent(8, 0, 0, false, true);
            } else {
                ui->textInput(typed.c_str());
            }
        });
    }
}

- (UITextRange *)selectedTextRange
{
    return [NidiumTextRange with:m_Selected];
}

- (void)setSelectedTextRange:(UITextRange *)textRange
{
    UIKitUIInterface *ui = self.ui;
    NSRange range        = [self clamp:RangeOf(textRange) in:m_Text];

    if (range.location == NSNotFound || NSEqualRanges(range, m_Selected)) {
        return;
    }

    m_Selected = range;

    if (ui) {
        int start = static_cast<int>(range.location), end = static_cast<int>(NSMaxRange(range));

        ui->queueTextEvent([ui, start, end] { ui->textSelect(start, end); });
    }
}

- (UITextRange *)markedTextRange
{
    return m_Marked.location == NSNotFound ? nil : [NidiumTextRange with:m_Marked];
}

- (NSDictionary<NSAttributedStringKey, id> *)markedTextStyle
{
    return m_MarkedStyle;
}

- (void)setMarkedTextStyle:(NSDictionary<NSAttributedStringKey, id> *)style
{
    [m_MarkedStyle release];
    m_MarkedStyle = [style copy];
}

- (void)setMarkedText:(NSString *)marked selectedRange:(NSRange)selected
{
    UIKitUIInterface *ui = self.ui;
    NSRange range        = m_Marked.location != NSNotFound ? m_Marked : m_Selected;

    marked = marked ?: @"";
    [self replace:range with:marked];

    if (marked.length == 0) {
        m_Marked   = kNoRange;
        m_Selected = NSMakeRange(range.location, 0);
    } else {
        selected   = [self clamp:selected in:marked];
        m_Marked   = NSMakeRange(range.location, marked.length);
        m_Selected = NSMakeRange(range.location + selected.location, selected.length);
    }

    if (ui) {
        /* Where the caret is in it, in characters as Unicode has them (editing.compose()) */
        int cursor = 0;

        for (NSUInteger i = 0; i < MIN(selected.location, marked.length); i++) {
            unichar unit = [marked characterAtIndex:i];

            if (unit < 0xDC00 || unit > 0xDFFF) {
                cursor++;
            }
        }

        std::string text = marked.UTF8String;

        ui->queueTextEvent([ui, text, cursor] { ui->textEditing(text.c_str(), cursor, 0); });
    }
}

- (void)unmarkText
{
    UIKitUIInterface *ui = self.ui;

    if (m_Marked.location == NSNotFound) {
        return;
    }

    /* What is composed stays as it is */
    NSString *marked = [m_Text substringWithRange:[self clamp:m_Marked in:m_Text]];

    m_Selected = NSMakeRange(NSMaxRange(m_Marked), 0);
    m_Marked   = kNoRange;

    if (ui) {
        std::string text = marked.UTF8String;

        ui->queueTextEvent([ui, text] {
            ui->textEditing("", 0, 0);

            if (!text.empty()) {
                ui->textInput(text.c_str());
            }
        });
    }
}
// }}}

// {{{ The text, its positions
- (NSString *)textInRange:(UITextRange *)textRange
{
    NSRange range = [self clamp:RangeOf(textRange) in:m_Text];

    return range.location == NSNotFound ? nil : [m_Text substringWithRange:range];
}

- (UITextPosition *)beginningOfDocument
{
    return [NidiumTextPosition at:0];
}

- (UITextPosition *)endOfDocument
{
    return [NidiumTextPosition at:m_Text.length];
}

- (UITextRange *)textRangeFromPosition:(UITextPosition *)from toPosition:(UITextPosition *)to
{
    NSUInteger a = OffsetOf(from), b = OffsetOf(to);

    return [NidiumTextRange with:NSMakeRange(MIN(a, b), MAX(a, b) - MIN(a, b))];
}

- (UITextPosition *)positionFromPosition:(UITextPosition *)position offset:(NSInteger)offset
{
    NSInteger at = static_cast<NSInteger>(OffsetOf(position)) + offset;

    if (at < 0 || at > static_cast<NSInteger>(m_Text.length)) {
        return nil;
    }

    return [NidiumTextPosition at:static_cast<NSUInteger>(at)];
}

- (UITextPosition *)positionFromPosition:(UITextPosition *)position
                             inDirection:(UITextLayoutDirection)direction
                                  offset:(NSInteger)offset
{
    switch (direction) {
        case UITextLayoutDirectionLeft:
            return [self positionFromPosition:position offset:-offset];
        case UITextLayoutDirectionRight:
            return [self positionFromPosition:position offset:offset];
        default:
            return [self position:OffsetOf(position) lines:direction == UITextLayoutDirectionUp ? -offset : offset];
    }
}

/*
    Up and down (the arrows of a keyboard the system handles, a selection extended by lines) : the lines are
    the ones of the paragraph of the field. The caret goes to the same place on the line above or below, a
    line at a time ; above the first one it's the start of the text, under the last one its end, as in
    the fields of the system.
*/
- (UITextPosition *)position:(NSUInteger)offset lines:(NSInteger)lines
{
    Paragraph *paragraph = self.paragraph;
    NSUInteger at        = MIN(offset, m_Text.length);

    if (!paragraph) {
        /* Without its lines the field is one */
        return [NidiumTextPosition at:lines < 0 ? 0 : m_Text.length];
    }

    const float height = paragraph->get()->getHeight();
    float x = 0, top = 0, line = 0;

    if (!paragraph->caret(at, &x, &top, &line)) {
        return [NidiumTextPosition at:at];
    }

    for (NSInteger i = 0; i < labs(lines); i++) {
        /* The middle of the line above, or below */
        const float y = lines < 0 ? top - line / 2 : top + line * 1.5f;

        if (y < 0) {
            return [NidiumTextPosition at:0];
        }

        if (y >= height) {
            return [NidiumTextPosition at:m_Text.length];
        }

        at = MIN(paragraph->offsetAt(x, y), m_Text.length);

        float ignored = 0;

        if (!paragraph->caret(at, &ignored, &top, &line)) {
            break;
        }
    }

    return [NidiumTextPosition at:at];
}

- (NSComparisonResult)comparePosition:(UITextPosition *)position toPosition:(UITextPosition *)other
{
    NSUInteger a = OffsetOf(position), b = OffsetOf(other);

    return a < b ? NSOrderedAscending : (a > b ? NSOrderedDescending : NSOrderedSame);
}

- (NSInteger)offsetFromPosition:(UITextPosition *)from toPosition:(UITextPosition *)to
{
    return static_cast<NSInteger>(OffsetOf(to)) - static_cast<NSInteger>(OffsetOf(from));
}

- (id<UITextInputTokenizer>)tokenizer
{
    if (!m_Tokenizer) {
        m_Tokenizer = [[UITextInputStringTokenizer alloc] initWithTextInput:self];
    }

    return m_Tokenizer;
}

- (UITextPosition *)positionWithinRange:(UITextRange *)range farthestInDirection:(UITextLayoutDirection)direction
{
    return direction == UITextLayoutDirectionLeft || direction == UITextLayoutDirectionUp ? range.start : range.end;
}

- (UITextRange *)characterRangeByExtendingPosition:(UITextPosition *)position
                                       inDirection:(UITextLayoutDirection)direction
{
    NSUInteger at = MIN(OffsetOf(position), m_Text.length);

    if (direction == UITextLayoutDirectionLeft || direction == UITextLayoutDirectionUp) {
        return at > 0 ? [NidiumTextRange with:[m_Text rangeOfComposedCharacterSequenceAtIndex:at - 1]]
                      : [NidiumTextRange with:NSMakeRange(0, 0)];
    }

    return at < m_Text.length ? [NidiumTextRange with:[m_Text rangeOfComposedCharacterSequenceAtIndex:at]]
                              : [NidiumTextRange with:NSMakeRange(at, 0)];
}

- (NSWritingDirection)baseWritingDirectionForPosition:(UITextPosition *)position
                                          inDirection:(UITextStorageDirection)direction
{
    return NSWritingDirectionNatural;
}

- (void)setBaseWritingDirection:(NSWritingDirection)writingDirection forRange:(UITextRange *)range
{
}
// }}}

// {{{ Geometry : from the paragraph of the field, in the view (the field) ; only the caret without it
- (NSArray<UITextSelectionRect *> *)selectionRectsForRange:(UITextRange *)textRange
{
    Paragraph *paragraph = self.paragraph;
    NSRange range        = [self clamp:RangeOf(textRange) in:m_Text];

    if (!paragraph || range.location == NSNotFound || range.length == 0) {
        return @[];
    }

    std::vector<skia::textlayout::TextBox> boxes = paragraph->get()->getRectsForRange(
        range.location, NSMaxRange(range), skia::textlayout::RectHeightStyle::kMax,
        skia::textlayout::RectWidthStyle::kTight);
    NSMutableArray *rects = [NSMutableArray arrayWithCapacity:boxes.size()];

    for (size_t i = 0; i < boxes.size(); i++) {
        const SkRect &box          = boxes[i].rect;
        NidiumSelectionRect *rect = [[[NidiumSelectionRect alloc] init] autorelease];

        rect->m_Rect  = CGRectMake(m_X + box.left(), m_Y + box.top(), box.width(), box.height());
        rect->m_Start = i == 0;
        rect->m_End   = i == boxes.size() - 1;
        [rects addObject:rect];
    }

    return rects;
}

- (CGRect)firstRectForRange:(UITextRange *)range
{
    NSArray<UITextSelectionRect *> *rects = [self selectionRectsForRange:range];

    return rects.count > 0 ? rects[0].rect : [self caretAt:OffsetOf(range.start)];
}

- (CGRect)caretRectForPosition:(UITextPosition *)position
{
    return [self caretAt:OffsetOf(position)];
}

- (UITextPosition *)closestPositionToPoint:(CGPoint)point
{
    Paragraph *paragraph = self.paragraph;

    if (!paragraph) {
        return [NidiumTextPosition at:NSMaxRange(m_Selected)];
    }

    /* On the first line above the text, on the last one under it */
    float height = paragraph->get()->getHeight();
    float y      = MAX(MIN(static_cast<float>(point.y) - m_Y, height - 1), 0);

    return [NidiumTextPosition at:MIN(paragraph->offsetAt(static_cast<float>(point.x) - m_X, y), m_Text.length)];
}

- (UITextPosition *)closestPositionToPoint:(CGPoint)point withinRange:(UITextRange *)textRange
{
    NSRange range   = RangeOf(textRange);
    NSUInteger at   = OffsetOf([self closestPositionToPoint:point]);

    if (range.location == NSNotFound) {
        return [NidiumTextPosition at:at];
    }

    return [NidiumTextPosition at:MAX(MIN(at, NSMaxRange(range)), range.location)];
}

- (UITextRange *)characterRangeAtPoint:(CGPoint)point
{
    NSUInteger at = OffsetOf([self closestPositionToPoint:point]);

    return at < m_Text.length ? [NidiumTextRange with:[m_Text rangeOfComposedCharacterSequenceAtIndex:at]]
                              : [NidiumTextRange with:NSMakeRange(at, 0)];
}
// }}}

// {{{ The touches in the field are the application's too (the interaction takes the ones it recognizes)
- (void)touchesBegan:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event
{
    [self.superview touchesBegan:touches withEvent:event];
}

- (void)touchesMoved:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event
{
    [self.superview touchesMoved:touches withEvent:event];
}

- (void)touchesEnded:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event
{
    [self.superview touchesEnded:touches withEvent:event];
}

- (void)touchesCancelled:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event
{
    [self.superview touchesCancelled:touches withEvent:event];
}
// }}}

// {{{ The menu : what the keys of the commands do in the field
- (void)command:(int)code
{
    UIKitUIInterface *ui = self.ui;
    const int meta       = InputEvent::kKeyModifier_Meta;

    if (ui) {
        ui->queueTextEvent([ui, code, meta] {
            ui->keyEvent(code, 0, meta, false, false);
            ui->keyEvent(code, 0, meta, false, true);
        });
    }
}

- (BOOL)canPerformAction:(SEL)action withSender:(id)sender
{
    const bool selected = m_Selected.length > 0;

    if (action == @selector(copy:) || action == @selector(cut:)) {
        return selected && !self.secureTextEntry;
    }

    if (action == @selector(paste:)) {
        return [UIPasteboard generalPasteboard].hasStrings;
    }

    if (action == @selector(selectAll:)) {
        return m_Text.length > 0 && m_Selected.length < m_Text.length;
    }

    if (action == @selector(select:)) {
        return !selected && m_Text.length > 0;
    }

    if (action == @selector(delete:)) {
        return selected;
    }

    return NO;
}

- (void)copy:(id)sender
{
    [self command:67];
}

- (void)cut:(id)sender
{
    [self command:88];
}

- (void)paste:(id)sender
{
    UIKitUIInterface *ui = self.ui;

    /* Read now, in what the user asked : later the system would ask again */
    if (ui) {
        NSString *text = [UIPasteboard generalPasteboard].string;

        ui->setPasted(text ? text.UTF8String : "");
    }

    [self command:86];
}

- (void)selectAll:(id)sender
{
    [self command:65];
}

- (void)delete:(id)sender
{
    [self key:8];
}

/* The word at the caret */
- (void)select:(id)sender
{
    UITextPosition *at = [NidiumTextPosition at:m_Selected.location];
    UITextRange *word  = [self.tokenizer rangeEnclosingPosition:at
                                                withGranularity:UITextGranularityWord
                                                    inDirection:UITextStorageDirectionBackward];

    if (!word) {
        word = [self.tokenizer rangeEnclosingPosition:at
                                      withGranularity:UITextGranularityWord
                                          inDirection:UITextStorageDirectionForward];
    }

    if (word) {
        self.selectedTextRange = [NidiumTextRange with:[self clamp:NSMakeRange(OffsetOf(word.start),
                                                                               OffsetOf(word.end) - OffsetOf(word.start))
                                                                in:m_Text]];
    }
}
// }}}

// {{{ The keys of a keyboard : what types goes to the system, which gives it back above
- (NidiumKeys *)keys
{
    UIView *view = self.superview;

    return [view isKindOfClass:[NidiumView class]] ? static_cast<NidiumView *>(view).keys : nil;
}

- (void)pressesBegan:(NSSet<UIPress *> *)presses withEvent:(UIPressesEvent *)event
{
    NidiumKeys *keys         = self.keys;
    NSSet<UIPress *> *system = keys ? [keys began:presses inField:YES composing:m_Marked.location != NSNotFound] : presses;

    if (system.count > 0) {
        [super pressesBegan:system withEvent:event];
    }
}

- (void)pressesEnded:(NSSet<UIPress *> *)presses withEvent:(UIPressesEvent *)event
{
    NidiumKeys *keys         = self.keys;
    NSSet<UIPress *> *system = keys ? [keys ended:presses inField:YES] : presses;

    if (system.count > 0) {
        [super pressesEnded:system withEvent:event];
    }
}

- (void)pressesCancelled:(NSSet<UIPress *> *)presses withEvent:(UIPressesEvent *)event
{
    NidiumKeys *keys         = self.keys;
    NSSet<UIPress *> *system = keys ? [keys ended:presses inField:YES] : presses;

    if (system.count > 0) {
        [super pressesCancelled:system withEvent:event];
    }
}
// }}}

@end
