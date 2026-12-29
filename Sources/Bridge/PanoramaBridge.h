#import <Foundation/Foundation.h>
#import <UIKit/UIKit.h>

NS_ASSUME_NONNULL_BEGIN

@interface PanoramaResult : NSObject
@property (nonatomic, assign) NSInteger statusCode;
@property (nonatomic, strong, nullable) UIImage *rawImage;
@property (nonatomic, strong, nullable) UIImage *croppedImage;
@property (nonatomic, assign) NSInteger durationMs;
@end

@interface PanoramaBridge : NSObject
+ (PanoramaResult *)stitchImages:(NSArray<UIImage *> *)images
                        autoCrop:(BOOL)autoCrop
                  waveCorrection:(BOOL)waveCorrection;

+ (nullable UIImage *)applyPostProcess:(UIImage *)image
                            brightness:(double)brightness
                              contrast:(double)contrast
                             sharpness:(double)sharpness;
@end

NS_ASSUME_NONNULL_END
