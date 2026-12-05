/* Homebrew mods (this fork, homebrew.h): PlayStation button prompts as the player's button icon mod draws them
   (HOMEBREW_PS_PROMPTS, the Homebrew page; homebrew_mods.h says when it is available). Read by upstream's
   input_prompts.m, whose runtime_prompt_draw asks homebrew_prompt_draw first for every prompt glyph it would redraw.

   Upstream's live prompts draw every controller button as a generic keycap (a white pill the size of the original
   glyph's box, a bold text label in it: "×", "○", "L3" ...): over a button icon mod's PlayStation artwork, the circles
   come out as squashed ovals and a stick's tilt as "R3". With the switch on, a PlayStation glyph whose button is the one
   the default controller layout gives it -- the button the icon mod's glyph already shows -- keeps the font's own glyph
   (0: the renderer then leaves those pixels as the game drew them). A remapped button is drawn here in the icon mod's
   proportions instead: a round disc (never stretched to the box), ✕ ○ □ △ as thin outlines, the shoulder buttons and the
   touchpad as rounded rectangles. Keyboard keys and the other controller styles stay upstream's (-1). */
#pragma once
#include "homebrew.h"
#include "prompt_bindings.h"
#import <CoreText/CoreText.h>
#import <Foundation/Foundation.h>

/* 1 when the default controller layout resolves the glyph to the same buttons: the font's glyph already shows them. */
static int homebrew_prompt_is_default(const PromptBindings *b, unsigned cp, const PromptIcon *icon) {
    PromptBindings def = *b; uint8_t modes[CONTROLLER_BUTTONS];
    controller_map_default(def.controller, modes);
    PromptIcon want;
    if (!prompt_resolve(&def, cp, &want) || want.count != icon->count) return 0;
    for (unsigned i = 0; i < icon->count; i++) if (want.input[i] != icon->input[i]) return 0;
    return 1;
}

static void homebrew_ps_label(CGContextRef ctx, CGRect box, NSString *label) {   /* black, centred, within 64 % x 46 % of box */
    CTFontRef font = CTFontCreateWithName(CFSTR("Helvetica-Bold"), box.size.height * .5, NULL);
    NSDictionary *attrs = @{(__bridge id)kCTFontAttributeName: (__bridge id)font,
                            (__bridge id)kCTForegroundColorAttributeName: (__bridge id)CGColorGetConstantColor(kCGColorBlack)};
    CTLineRef line = CTLineCreateWithAttributedString((__bridge CFAttributedStringRef)[[NSAttributedString alloc] initWithString:label attributes:attrs]);
    CGRect ink = CTLineGetBoundsWithOptions(line, kCTLineBoundsUseGlyphPathBounds);
    CGFloat scale = ink.size.width > 0 && ink.size.height > 0 ? fmin(box.size.width * .64 / ink.size.width, box.size.height * .46 / ink.size.height) : 1;
    CGContextSaveGState(ctx);
    CGContextTranslateCTM(ctx, CGRectGetMidX(box) - (ink.origin.x + ink.size.width / 2) * scale, CGRectGetMidY(box) - (ink.origin.y + ink.size.height / 2) * scale);
    CGContextScaleCTM(ctx, scale, scale); CGContextSetTextPosition(ctx, 0, 0); CTLineDraw(line, ctx);
    CGContextRestoreGState(ctx); CFRelease(line); CFRelease(font);
}

/* One PlayStation button (a physical pad button, prompt_bindings.h's order) in cell: white ink on black, as the font. */
static void homebrew_ps_button(CGContextRef ctx, CGRect cell, int input) {
    static NSString *const labels[] = {@"", @"", @"", @"", @"L3", @"R3", @"L1", @"R1", @"L2", @"R2", @"≡", @"▣", @"←", @"↑", @"→", @"↓", @"Pad"};
    const CGFloat d = fmin(cell.size.width, cell.size.height), cx = CGRectGetMidX(cell), cy = CGRectGetMidY(cell);
    CGContextSetGrayFillColor(ctx, 1, 1);
    if ((input >= 6 && input <= 9) || input == 16) {   /* L1 R1 L2 R2, the touchpad: a rounded rectangle, at most 1.6 times as wide as tall */
        const CGFloat h = d * .8, w = fmin(cell.size.width, h * 1.6);
        CGRect r = CGRectMake(cx - w / 2, cy - h / 2, w, h);
        CGPathRef path = CGPathCreateWithRoundedRect(r, h * .3, h * .3, NULL);
        CGContextAddPath(ctx, path); CGContextFillPath(ctx); CGPathRelease(path);
        homebrew_ps_label(ctx, r, labels[input]);
        return;
    }
    CGContextFillEllipseInRect(ctx, CGRectMake(cx - d / 2, cy - d / 2, d, d));   /* round whatever the box's shape */
    const CGFloat s = d * .24;
    CGContextSetGrayStrokeColor(ctx, 0, 1); CGContextSetLineWidth(ctx, d * .085);
    CGContextSetLineCap(ctx, kCGLineCapRound); CGContextSetLineJoin(ctx, kCGLineJoinRound);
    switch (input) {
        case 0:   /* cross */
            CGContextMoveToPoint(ctx, cx - s, cy - s); CGContextAddLineToPoint(ctx, cx + s, cy + s);
            CGContextMoveToPoint(ctx, cx - s, cy + s); CGContextAddLineToPoint(ctx, cx + s, cy - s); CGContextStrokePath(ctx); break;
        case 1: CGContextStrokeEllipseInRect(ctx, CGRectMake(cx - s, cy - s, 2 * s, 2 * s)); break;   /* circle */
        case 2: CGContextStrokeRect(ctx, CGRectMake(cx - s * .9, cy - s * .9, 1.8 * s, 1.8 * s)); break;   /* square */
        case 3:   /* triangle, apex up (the bitmap's y runs up; the renderer turns the rows over afterwards, as for upstream's) */
            CGContextMoveToPoint(ctx, cx, cy + s * 1.05); CGContextAddLineToPoint(ctx, cx + s * 1.05, cy - s * .75);
            CGContextAddLineToPoint(ctx, cx - s * 1.05, cy - s * .75); CGContextClosePath(ctx); CGContextStrokePath(ctx); break;
        default:
            if (input >= 0 && input < (int)(sizeof labels / sizeof *labels)) homebrew_ps_label(ctx, CGRectMake(cx - d / 2, cy - d / 2, d, d), labels[input]);
    }
}

/* -1: not ours (upstream draws it); 0: keep the game's glyph (the icon mod's artwork); 1: drawn here. */
static int homebrew_prompt_draw(const PromptBindings *b, unsigned cp, const PromptIcon *icon, uint8_t *pixels,
                                unsigned width, unsigned height, size_t stride) {
    if (icon->device != PROMPT_PLAYSTATION || runtime_homebrew_state(HOMEBREW_PS_PROMPTS) <= 0) return -1;
    if (homebrew_prompt_is_default(b, cp, icon)) return 0;
    @autoreleasepool {
        CGColorSpaceRef gray = CGColorSpaceCreateDeviceGray();
        CGContextRef ctx = CGBitmapContextCreate(pixels, width, height, 8, stride, gray, (CGBitmapInfo)kCGImageAlphaNone);
        CGColorSpaceRelease(gray);
        if (!ctx) return -1;
        CGContextSetGrayFillColor(ctx, 0, 1); CGContextFillRect(ctx, CGRectMake(0, 0, width, height));
        const CGFloat margin = fmax(1, fmin(width, height) * .04);
        const CGRect box = CGRectInset(CGRectMake(0, 0, width, height), margin, margin);
        for (unsigned i = 0; i < icon->count; i++) {   /* the same cells as upstream's: one, a pair side by side, or a d-pad cross */
            CGRect cell = box;
            if (icon->count == 2) { cell.size.width = box.size.width * .47; cell.origin.x += i * box.size.width * .53; }
            if (icon->count == 4) {
                const CGFloat w = box.size.width / 3, h = box.size.height / 2;
                cell = CGRectMake(box.origin.x + (i ? i - 1 : 1) * w, box.origin.y + (i ? 0 : h), w * .92, h * .92);
            }
            homebrew_ps_button(ctx, cell, icon->input[i]);
        }
        CGContextRelease(ctx);
    }
    return 1;
}
