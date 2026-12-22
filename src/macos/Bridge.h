#pragma once
#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN
@interface SDItem : NSObject
@property(copy) NSString *label;
@property(copy) NSString *address;
@property NSInteger kind;
@property NSInteger latency;
@end

@interface SDResult : NSObject
@property(copy) NSArray<SDItem *> *items;
@property(copy) NSString *message;
@end

@interface SDWork : NSObject
@property(readonly) BOOL finished;
@property(readonly) long long received;
@property(readonly) double elapsed;
@property(readonly) NSInteger activeIndex;
@property(readonly) NSInteger completed;
@property(readonly) NSString *statusText;
@property(readonly) NSArray<NSString *> *events;
@property(readonly) SDResult *result;
- (void)cancel;
@end

FOUNDATION_EXPORT NSArray<NSString *> *SDCategories(void);
FOUNDATION_EXPORT NSArray<SDItem *> *SDClassic(void);
FOUNDATION_EXPORT SDResult *SDImport(NSString *text);
FOUNDATION_EXPORT SDWork *SDFetch(NSInteger group);
FOUNDATION_EXPORT SDWork *SDProbe(NSArray<SDItem *> *items, BOOL compatibility);
FOUNDATION_EXPORT NSString *SDValidate(NSString *rate, NSString *minutes, NSString *cap);
FOUNDATION_EXPORT SDWork *SDStart(NSArray<SDItem *> *items, NSInteger mode, NSInteger interval,
                                  NSString *rate, NSString *minutes, NSString *cap);
FOUNDATION_EXPORT void SDChange(SDWork *work, NSString *rate, NSString *minutes, NSString *cap);
NS_ASSUME_NONNULL_END
