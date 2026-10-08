#pragma once

#import <AppKit/AppKit.h>
#include "bridge_server.hpp"

@interface Cross920DashboardView : NSView
- (instancetype)initWithFrame:(NSRect)frame target:(id)target;
- (void)updateWithStatus:(const BridgeServer::Status&)status;
- (void)updateACCFound:(BOOL)found installed:(BOOL)installed registered:(BOOL)registered;
- (void)setActivityText:(NSString*)text success:(BOOL)success;
@end
