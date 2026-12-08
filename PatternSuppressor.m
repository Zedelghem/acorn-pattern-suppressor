// Pattern Suppressor for Acorn: removes regular repeating patterns (halftone screens,
// paper/canvas texture, scan lines) from the current layer.
// Adds Filter > Pattern Suppressor > Normal / Aggressive. Build and install with build.sh.
#import <Cocoa/Cocoa.h>
#import <CoreImage/CoreImage.h>
#include "ps_core.h"

// The two bits of Acorn's ACPlugin.h this plugin uses (github.com/ccgus/AcornSDK).
@protocol PSPluginManager
- (BOOL)addFilterMenuTitle:(NSString *)menuTitle
        withSuperMenuTitle:(NSString *)superMenuTitle
                    target:(id)target
                    action:(SEL)selector
             keyEquivalent:(NSString *)keyEquivalent
 keyEquivalentModifierMask:(NSUInteger)mask
                userObject:(id)userObject;
@end
@protocol PSLayer
- (int)layerType; // 1 = bitmap layer
@end

@interface PatternSuppressorPlugin : NSObject
@end

@implementation PatternSuppressorPlugin

+ (id)plugin { return [self new]; }

- (void)willRegister:(id<PSPluginManager>)pluginManager {
    // userObject = how many times brighter than its surroundings a frequency must be to get suppressed.
    NSArray *items = @[ @[ @"Normal", @4.0 ], @[ @"Aggressive", @2.5 ] ];
    for (NSArray *item in items)
        [pluginManager addFilterMenuTitle:item[0]
                       withSuperMenuTitle:@"Pattern Suppressor"
                                   target:self
                                   action:@selector(suppress:userObject:)
                            keyEquivalent:@""
                keyEquivalentModifierMask:0
                               userObject:item[1]];
}

- (void)didRegister {}

- (NSNumber *)worksOnShapeLayers:(id)userObject { return @NO; }

- (NSNumber *)validateForLayer:(id<PSLayer>)layer { return @([layer layerType] == 1); }

- (CIImage *)suppress:(CIImage *)image userObject:(id)threshold {
    CGRect r = CGRectIntegral(image.extent);
    if (CGRectIsInfinite(r) || r.size.width < 8 || r.size.height < 8) return nil;
    size_t w = (size_t)r.size.width, h = (size_t)r.size.height;

    NSMutableData *buf = [NSMutableData dataWithLength:w * h * 16];
    if (!buf) return nil;
    float *px = buf.mutableBytes;

    // Float pixels, so 16-bit images keep their precision. sRGB both ways = lossless round trip.
    CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    [[CIContext context] render:image toBitmap:px rowBytes:w * 16 bounds:r format:kCIFormatRGBAf colorSpace:cs];

    CIImage *result = nil;
    if (ps_suppress(px, (int)w, (int)h, [threshold floatValue]) == 0) {
        // Pixels are premultiplied: keep fully transparent areas empty.
        for (size_t i = 0; i < w * h; i++)
            if (px[i * 4 + 3] == 0) px[i * 4] = px[i * 4 + 1] = px[i * 4 + 2] = 0;
        result = [[CIImage imageWithBitmapData:buf bytesPerRow:w * 16 size:CGSizeMake(w, h)
                                        format:kCIFormatRGBAf colorSpace:cs]
                  imageByApplyingTransform:CGAffineTransformMakeTranslation(r.origin.x, r.origin.y)];
    } else {
        NSBeep(); // out of memory: leave the layer untouched
    }
    CGColorSpaceRelease(cs);
    return result;
}

@end
