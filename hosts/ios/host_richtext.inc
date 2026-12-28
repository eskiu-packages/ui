// host_richtext.inc: a Text the user selects or whose links they press (prop 103), a text view
// in the label's place: UIKit's labels do neither. Part of host.mm, which #includes it (one
// translation unit).

static void applyDirection(UIView *view);
typedef UIFont UiFont;
static UIFont *spanFont(UiHostNode *node, const UiSpan &span) {
    NSString *file = span.font.empty() ? node.fontFile : [NSString stringWithUTF8String:span.font.c_str()];
    return labelFont(node, file, span.size ?: node.fontSize, span.weight ?: node.fontWeight, span.italic || node.italic);
}
static UIColor *textColorOf(UiHostNode *node) {
    if ([node.view isKindOfClass:UiRichView.class]) return ((UiRichView *)node.view).ink ?: UIColor.labelColor;
    return ((UILabel *)node.view).textColor ?: UIColor.labelColor;
}
static UIColor *linkColor(void) { return UIColor.linkColor; }
#include "../apple_richtext.inc"

@implementation UiRichView
- (CGSize)sizeThatFits:(CGSize)size {
    UIEdgeInsets inset = self.textContainerInset;
    CGFloat across = inset.left + inset.right, down = inset.top + inset.bottom;
    CGSize fits = [super sizeThatFits:CGSizeMake(size.width < 1e7 ? size.width + across : CGFLOAT_MAX, CGFLOAT_MAX)];
    return CGSizeMake(std::ceil(fits.width - across), std::ceil(fits.height - down));
}
// The link under a point of the view, by the character it is on.
- (NSString *)linkUnder:(CGPoint)point {
    UITextRange *range = [self characterRangeAtPoint:point];
    if (!range || !CGRectContainsPoint(CGRectInset([self firstRectForRange:range], -4, -6), point)) return nil;
    NSInteger at = [self offsetFromPosition:self.beginningOfDocument toPosition:range.start];
    if (at < 0 || at >= (NSInteger)self.attributedText.length) return nil;
    return linkAt(nodes[@(self.tag)], [self.attributedText attribute:kUiLink atIndex:at effectiveRange:nil]);
}
// A text that is not selectable takes touches on its links only: the rest go to what is under.
- (BOOL)pointInside:(CGPoint)point withEvent:(UIEvent *)event {
    if (![super pointInside:point withEvent:event]) return NO;
    return self.picks || [self linkUnder:point] != nil;
}
- (void)tap:(UITapGestureRecognizer *)gesture { pressLink(nodes[@(self.tag)], [self linkUnder:[gesture locationInView:self]]); }
- (BOOL)canBecomeFirstResponder { return self.picks && [super canBecomeFirstResponder]; }
@end

// Prop 103, sent right after the node's creation: its view, while nothing is in it.
static void applyTouch(UiHostNode *node, int touch) {
    UiRichView *view = (UiRichView *)node.view;
    if (touch && ![view isKindOfClass:UiRichView.class]) {
        view = [UiRichView new];
        view.editable = NO;
        view.scrollEnabled = NO;
        view.backgroundColor = UIColor.clearColor;
        view.textContainerInset = UIEdgeInsetsZero;
        view.textContainer.lineFragmentPadding = 0;
        view.adjustsFontForContentSizeCategory = NO;
        view.tag = node.nodeId;
        [view addGestureRecognizer:[[UITapGestureRecognizer alloc] initWithTarget:view action:@selector(tap:)]];
        applyDirection(view);
        node.view = view;
        applyFont(node);
    }
    if (!touch) return;
    view.picks = (touch & 1) != 0;
    view.selectable = view.picks;
}

// A Text's label or text view as its props say.
static void applyText(UiHostNode *node, NSTextAlignment align, NSLineBreakMode breaks) {
    UILabel *label = [node.view isKindOfClass:UILabel.class] ? (UILabel *)node.view : nil;
    UiRichView *view = label ? nil : (UiRichView *)node.view;
    if (label) { label.numberOfLines = node.maxLines; label.lineBreakMode = breaks; label.textAlignment = align; }
    else { view.textContainer.maximumNumberOfLines = node.maxLines; view.textContainer.lineBreakMode = breaks; }
    if (label && !richLabel(node)) { label.text = node.text ?: @""; return; }
    UIFont *font = label ? label.font : labelFont(node, node.fontFile, node.fontSize, node.fontWeight, node.italic);
    NSMutableParagraphStyle *paragraph = [NSMutableParagraphStyle new];
    paragraph.alignment = align;
    // A text view cuts its last line itself: a paragraph that truncates would be one line.
    paragraph.lineBreakMode = label ? breaks : NSLineBreakByWordWrapping;
    CGFloat offset = 0;
    if (node.lineHeight > 0) {
        // In points that follow the text size, as the font does.
        CGFloat height = [UIFontMetrics.defaultMetrics scaledValueForValue:node.lineHeight];
        paragraph.minimumLineHeight = paragraph.maximumLineHeight = height;
        // The extra space splits above and below the glyphs, as CSS's line-height does.
        offset = std::max<CGFloat>(0, (height - font.lineHeight) / 4);
    }
    NSAttributedString *text = labelText(node, font, paragraph, offset);
    if (label) label.attributedText = text; else view.attributedText = text;
    NSMutableArray *actions = [NSMutableArray new];
    int id = node.nodeId;
    for (NSArray<NSString *> *link in labelLinks(node)) {
        [actions addObject:[[UIAccessibilityCustomAction alloc] initWithName:link[0] actionHandler:^BOOL(UIAccessibilityCustomAction *action) {
            pressLink(nodes[@(id)], link[1]);
            return YES;
        }]];
    }
    node.view.accessibilityCustomActions = actions.count ? actions : nil;
}
