// apple_richtext.inc: a Text as an attributed string, for the iOS and macOS hosts: its line
// height, the lines on it, its letter spacing (props 85, 101 and 102) and a RichText's runs
// (string prop 10). Each host #includes it once its fonts and colors are defined, and gives
// UiFont, UiColor, spanFont (a run's font), textColorOf and linkColor.

// A run's link, by its index in node.spans.
static NSAttributedStringKey const kUiLink = @"UiLink";

// Whether a Text needs an attributed string: a plain one keeps the label's own look.
static bool richLabel(UiHostNode *node) {
    return node.lineHeight > 0 || node.textLines || node.letterSpacing || !node.spans.empty();
}

static NSAttributedString *labelText(UiHostNode *node, UiFont *font, NSParagraphStyle *paragraph, CGFloat baseline) {
    NSMutableDictionary *base = [@{NSFontAttributeName: font, NSForegroundColorAttributeName: textColorOf(node),
                                   NSParagraphStyleAttributeName: paragraph} mutableCopy];
    if (baseline) base[NSBaselineOffsetAttributeName] = @(baseline);
    if (node.letterSpacing) base[NSKernAttributeName] = @(node.letterSpacing / 1000.0);
    if (node.textLines & 1) base[NSUnderlineStyleAttributeName] = @(NSUnderlineStyleSingle);
    if (node.textLines & 2) base[NSStrikethroughStyleAttributeName] = @(NSUnderlineStyleSingle);
    const std::vector<UiSpan> &spans = node.spans;
    if (spans.empty()) return [[NSAttributedString alloc] initWithString:node.text ?: @"" attributes:base];
    NSMutableAttributedString *all = [NSMutableAttributedString new];
    for (size_t i = 0; i < spans.size(); i++) {
        const UiSpan &span = spans[i];
        NSString *text = [NSString stringWithUTF8String:span.text.c_str()];
        if (!text) continue;
        NSMutableDictionary *own = [base mutableCopy];
        if (span.size || span.weight || span.italic || !span.font.empty()) own[NSFontAttributeName] = spanFont(node, span);
        if (span.color) own[NSForegroundColorAttributeName] = colorOf(span.color);
        else if (!span.link.empty()) own[NSForegroundColorAttributeName] = linkColor();
        if (span.background) own[NSBackgroundColorAttributeName] = colorOf(span.background);
        if (span.underline) own[NSUnderlineStyleAttributeName] = @(NSUnderlineStyleSingle);
        if (span.strike) own[NSStrikethroughStyleAttributeName] = @(NSUnderlineStyleSingle);
        if (span.spacing) own[NSKernAttributeName] = @(span.spacing);
        if (!span.link.empty()) own[kUiLink] = @(i);
        [all appendAttributedString:[[NSAttributedString alloc] initWithString:text attributes:own]];
    }
    return all;
}

// The links of a RichText, each its text and what it opens, for a screen reader.
static NSArray<NSArray<NSString *> *> *labelLinks(UiHostNode *node) {
    NSMutableArray *links = [NSMutableArray new];
    for (const UiSpan &span : node.spans) {
        NSString *text = [NSString stringWithUTF8String:span.text.c_str()], *link = [NSString stringWithUTF8String:span.link.c_str()];
        if (text && link.length) [links addObject:@[text, link]];
    }
    return links;
}

static bool disabledAbove(UiHostNode *node);
static void pressLink(UiHostNode *node, NSString *link) {
    if (node && link.length && !disabledAbove(node)) ui_dispatch_link(node.nodeId, node.generation, link.UTF8String);
}
// The link of the run with `index`, or nil.
static NSString *linkAt(UiHostNode *node, NSNumber *index) {
    if (!node || !index || index.unsignedLongValue >= node.spans.size()) return nil;
    return [NSString stringWithUTF8String:node.spans[index.unsignedLongValue].link.c_str()];
}
