#import <UIKit/UIKit.h>

NS_ASSUME_NONNULL_BEGIN

/** Standalone, noninteractive visual renderer (iOS 13+).
 * Does not hook anything or modify its host/superview's size, radius or background.
 * All UIKit use, including property access, must occur on the main thread.
 * The caller retains its original background until ready becomes YES. ready is
 * KVO-observable; it becomes NO on invalid geometry, failure, or detachment.
 * Cold preparation is asynchronous after 120ms of stable geometry. Changes
 * notify the binding through readinessChanged.
 * Material is UIBlurEffectStyleLight, with no forced trait style or tint.
 */
API_AVAILABLE(ios(13.0))
@interface C18GlassView : UIView

/** Outer contour radius in points, clamped to half the shorter side.
 * Default CGFLOAT_MAX means a capsule, or a circle for square bounds.
 * Nonfinite assignments restore that default; negative values become zero.
 * Geometry is in points, independently of raster sampling resolution.
 */
@property(nonatomic) CGFloat glassCornerRadius;
/** Match the native continuous/circular contour. */
@property(nonatomic) BOOL glassContinuousCorners;
- (void)followTransitionBounds:(CGRect)bounds radius:(CGFloat)radius;
- (void)endTransitionGeometry;

/** YES only after the Light material and decorative layers are installed.
 * After the initial raster, a vector preview follows active resizing.
 * Never signals readiness from init.
 * An oversized or failed raster leaves this NO; the host background is untouched.
 */
@property(nonatomic, readonly) BOOL ready;
/** Called on the main thread when rendering becomes ready or is revoked. */
@property(nonatomic, copy, nullable) void (^readinessChanged)(C18GlassView *view);

@end

NS_ASSUME_NONNULL_END
