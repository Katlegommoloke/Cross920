#import "dashboard_view.hpp"
#import <QuartzCore/QuartzCore.h>
#include <algorithm>
#include <cmath>

namespace {
NSColor* color(CGFloat red, CGFloat green, CGFloat blue, CGFloat alpha = 1.0) {
    return [NSColor colorWithSRGBRed:red green:green blue:blue alpha:alpha];
}

NSTextField* label(NSString* text, CGFloat size, NSFontWeight weight, NSColor* text_color) {
    NSTextField* field = [NSTextField labelWithString:text];
    field.font = [NSFont systemFontOfSize:size weight:weight];
    field.textColor = text_color;
    field.lineBreakMode = NSLineBreakByTruncatingTail;
    return field;
}

void draw_card(NSRect rect) {
    NSBezierPath* shadow = [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(rect, -1, -1)
                                                           xRadius:18 yRadius:18];
    [color(0.02, 0.04, 0.07, 0.50) setFill];
    [shadow fill];
    NSBezierPath* card = [NSBezierPath bezierPathWithRoundedRect:rect xRadius:17 yRadius:17];
    [color(0.09, 0.12, 0.17, 0.94) setFill];
    [card fill];
    [color(0.34, 0.45, 0.62, 0.22) setStroke];
    card.lineWidth = 1.0;
    [card stroke];
}

NSString* pov_text(std::int32_t pov) {
    switch (pov) {
        case 0: return @"↑ Up";
        case 4500: return @"↗ Up-right";
        case 9000: return @"→ Right";
        case 13500: return @"↘ Down-right";
        case 18000: return @"↓ Down";
        case 22500: return @"↙ Down-left";
        case 27000: return @"← Left";
        case 31500: return @"↖ Up-left";
        default: return @"• Centered";
    }
}
}  // namespace

@interface Cross920MeterView : NSView
@property(nonatomic, copy) NSString* title;
@property(nonatomic, copy) NSString* valueText;
@property(nonatomic) double value;
@property(nonatomic) BOOL centered;
@property(nonatomic, strong) NSColor* accent;
@end

@implementation Cross920MeterView
- (BOOL)isFlipped { return YES; }
- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSDictionary* title_attributes = @{
        NSFontAttributeName: [NSFont systemFontOfSize:12 weight:NSFontWeightSemibold],
        NSForegroundColorAttributeName: color(0.72, 0.78, 0.88)
    };
    NSDictionary* value_attributes = @{
        NSFontAttributeName: [NSFont monospacedDigitSystemFontOfSize:12 weight:NSFontWeightMedium],
        NSForegroundColorAttributeName: color(0.94, 0.97, 1.0)
    };
    [self.title drawAtPoint:NSMakePoint(0, 0) withAttributes:title_attributes];
    NSSize value_size = [self.valueText sizeWithAttributes:value_attributes];
    [self.valueText drawAtPoint:NSMakePoint(NSWidth(self.bounds) - value_size.width, 0)
                 withAttributes:value_attributes];

    const NSRect track = NSMakeRect(0, 23, NSWidth(self.bounds), 9);
    NSBezierPath* track_path = [NSBezierPath bezierPathWithRoundedRect:track xRadius:4.5 yRadius:4.5];
    [color(0.02, 0.04, 0.07, 0.85) setFill];
    [track_path fill];
    const double clamped = std::clamp(self.value, 0.0, 1.0);
    NSRect fill = track;
    if (self.centered) {
        const CGFloat center = NSMidX(track);
        const CGFloat end = NSMinX(track) + clamped * NSWidth(track);
        fill.origin.x = std::min(center, end);
        fill.size.width = std::max<CGFloat>(1.0, std::abs(end - center));
        NSBezierPath* center_line = [NSBezierPath bezierPath];
        [center_line moveToPoint:NSMakePoint(center, NSMinY(track) - 2)];
        [center_line lineToPoint:NSMakePoint(center, NSMaxY(track) + 2)];
        [color(0.85, 0.90, 0.98, 0.60) setStroke];
        center_line.lineWidth = 1;
        [center_line stroke];
    } else {
        fill.size.width = std::max<CGFloat>(1.0, clamped * NSWidth(track));
    }
    NSBezierPath* fill_path = [NSBezierPath bezierPathWithRoundedRect:fill xRadius:4.5 yRadius:4.5];
    [self.accent setFill];
    [fill_path fill];
}
@end

@interface Cross920ButtonGridView : NSView
@property(nonatomic) std::uint32_t buttonMask;
@property(nonatomic) std::int32_t pov;
@end

@implementation Cross920ButtonGridView
- (BOOL)isFlipped { return YES; }
- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSDictionary* heading = @{
        NSFontAttributeName: [NSFont systemFontOfSize:13 weight:NSFontWeightSemibold],
        NSForegroundColorAttributeName: color(0.90, 0.94, 1.0)
    };
    NSDictionary* number = @{
        NSFontAttributeName: [NSFont monospacedDigitSystemFontOfSize:9 weight:NSFontWeightSemibold],
        NSForegroundColorAttributeName: color(0.88, 0.93, 1.0)
    };
    [@"Buttons 1–32" drawAtPoint:NSMakePoint(0, 0) withAttributes:heading];
    const CGFloat gap = 7;
    const CGFloat diameter = std::min<CGFloat>(24, (NSWidth(self.bounds) - 7 * gap) / 8);
    for (unsigned index = 0; index < 32; ++index) {
        const unsigned row = index / 8;
        const unsigned column = index % 8;
        const NSRect circle = NSMakeRect(column * (diameter + gap), 28 + row * (diameter + gap),
                                         diameter, diameter);
        const bool active = (self.buttonMask & (1U << index)) != 0;
        NSBezierPath* path = [NSBezierPath bezierPathWithOvalInRect:circle];
        [(active ? color(0.18, 0.82, 0.96) : color(0.15, 0.19, 0.26)) setFill];
        [path fill];
        [(active ? color(0.55, 0.94, 1.0) : color(0.35, 0.43, 0.56)) setStroke];
        [path stroke];
        NSString* text = [NSString stringWithFormat:@"%u", index + 1];
        NSSize size = [text sizeWithAttributes:number];
        [text drawAtPoint:NSMakePoint(NSMidX(circle) - size.width / 2,
                                      NSMidY(circle) - size.height / 2)
           withAttributes:number];
    }
    NSString* dpad = [NSString stringWithFormat:@"D-pad  %@", pov_text(self.pov)];
    [dpad drawAtPoint:NSMakePoint(0, NSHeight(self.bounds) - 20) withAttributes:heading];
}
@end

@interface Cross920DashboardView ()
@end

@implementation Cross920DashboardView {
    __weak id _target;
    NSTextField* _titleLabel;
    NSTextField* _subtitleLabel;
    NSTextField* _wheelPill;
    NSTextField* _gamePill;
    NSTextField* _accPill;
    NSTextField* _inputHeading;
    NSTextField* _controlsHeading;
    NSTextField* _activityLabel;
    Cross920MeterView* _steering;
    Cross920MeterView* _accelerator;
    Cross920MeterView* _brake;
    Cross920MeterView* _clutch;
    Cross920ButtonGridView* _buttonGrid;
    NSTextField* _gainLabel;
    NSTextField* _rotationLabel;
    NSSegmentedControl* _gainControl;
    NSSegmentedControl* _rotationControl;
    NSArray<NSButton*>* _actionButtons;
}

- (BOOL)isFlipped { return NO; }

- (NSTextField*)pill:(NSString*)text {
    NSTextField* field = label(text, 12, NSFontWeightSemibold, color(0.83, 0.88, 0.95));
    field.alignment = NSTextAlignmentCenter;
    field.wantsLayer = YES;
    field.layer.cornerRadius = 11;
    field.layer.backgroundColor = color(0.13, 0.17, 0.23).CGColor;
    return field;
}

- (NSButton*)actionButton:(NSString*)title symbol:(NSString*)symbol action:(SEL)action {
    NSButton* button = [NSButton buttonWithTitle:title target:_target action:action];
    button.bezelStyle = NSBezelStyleRounded;
    button.controlSize = NSControlSizeLarge;
    button.font = [NSFont systemFontOfSize:12 weight:NSFontWeightSemibold];
    button.image = [NSImage imageWithSystemSymbolName:symbol accessibilityDescription:title];
    button.imagePosition = NSImageLeft;
    button.contentTintColor = color(0.79, 0.90, 1.0);
    return button;
}

- (NSSegmentedControl*)segments:(NSArray<NSString*>*)labels action:(SEL)action {
    NSSegmentedControl* control = [NSSegmentedControl segmentedControlWithLabels:labels
        trackingMode:NSSegmentSwitchTrackingSelectOne target:_target action:action];
    control.segmentStyle = NSSegmentStyleRounded;
    control.controlSize = NSControlSizeLarge;
    return control;
}

- (instancetype)initWithFrame:(NSRect)frame target:(id)target {
    self = [super initWithFrame:frame];
    if (!self) return nil;
    _target = target;
    self.wantsLayer = YES;

    _titleLabel = label(@"Cross920", 30, NSFontWeightBold, color(0.94, 0.98, 1.0));
    _subtitleLabel = label(@"Logitech G920 control bridge for CrossOver", 13,
                           NSFontWeightRegular, color(0.55, 0.65, 0.78));
    _wheelPill = [self pill:@"● Wheel checking"];
    _gamePill = [self pill:@"● Game disconnected"];
    _accPill = [self pill:@"● ACC checking"];
    _inputHeading = label(@"LIVE INPUTS", 11, NSFontWeightBold, color(0.36, 0.70, 0.94));
    _controlsHeading = label(@"SETUP & TESTING", 11, NSFontWeightBold, color(0.36, 0.70, 0.94));
    _activityLabel = label(@"Ready", 12, NSFontWeightMedium, color(0.54, 0.65, 0.78));

    _steering = [[Cross920MeterView alloc] initWithFrame:NSZeroRect];
    _steering.title = @"Steering"; _steering.centered = YES; _steering.accent = color(0.17, 0.80, 0.96);
    _steering.accessibilityElement = YES;
    _steering.accessibilityRole = NSAccessibilityStaticTextRole;
    _steering.accessibilityLabel = @"Steering";
    _accelerator = [[Cross920MeterView alloc] initWithFrame:NSZeroRect];
    _accelerator.title = @"Accelerator"; _accelerator.accent = color(0.25, 0.86, 0.52);
    _accelerator.accessibilityElement = YES;
    _accelerator.accessibilityRole = NSAccessibilityStaticTextRole;
    _accelerator.accessibilityLabel = @"Accelerator";
    _brake = [[Cross920MeterView alloc] initWithFrame:NSZeroRect];
    _brake.title = @"Brake"; _brake.accent = color(1.0, 0.45, 0.35);
    _brake.accessibilityElement = YES;
    _brake.accessibilityRole = NSAccessibilityStaticTextRole;
    _brake.accessibilityLabel = @"Brake";
    _clutch = [[Cross920MeterView alloc] initWithFrame:NSZeroRect];
    _clutch.title = @"Clutch"; _clutch.accent = color(0.77, 0.52, 1.0);
    _clutch.accessibilityElement = YES;
    _clutch.accessibilityRole = NSAccessibilityStaticTextRole;
    _clutch.accessibilityLabel = @"Clutch";
    _buttonGrid = [[Cross920ButtonGridView alloc] initWithFrame:NSZeroRect];
    _buttonGrid.pov = -1;
    _buttonGrid.accessibilityElement = YES;
    _buttonGrid.accessibilityRole = NSAccessibilityStaticTextRole;
    _buttonGrid.accessibilityLabel = @"Wheel buttons and D-pad";

    _gainLabel = label(@"Force gain", 13, NSFontWeightSemibold, color(0.78, 0.84, 0.92));
    _rotationLabel = label(@"Rotation", 13, NSFontWeightSemibold, color(0.78, 0.84, 0.92));
    _gainControl = [self segments:@[@"25%", @"50%", @"75%", @"100%"]
                                  action:@selector(dashboardGainChanged:)];
    _gainControl.selectedSegment = 1;
    _rotationControl = [self segments:@[@"180°", @"360°", @"540°", @"720°", @"900°"]
                                      action:@selector(dashboardRotationChanged:)];
    _rotationControl.selectedSegment = 4;

    _actionButtons = @[
        [self actionButton:@"Reconnect" symbol:@"arrow.clockwise" action:@selector(reconnectWheel:)],
        [self actionButton:@"Input Test" symbol:@"dot.radiowaves.left.and.right" action:@selector(runLiveInputTest:)],
        [self actionButton:@"CrossOver Test" symbol:@"checkmark.shield" action:@selector(runControllerDiagnostic:)],
        [self actionButton:@"Repair ACC" symbol:@"wrench.and.screwdriver" action:@selector(installOrRepairAcc:)],
        [self actionButton:@"Safe Force Test" symbol:@"waveform.path" action:@selector(safeForceTest:)],
        [self actionButton:@"Stop Forces" symbol:@"stop.circle.fill" action:@selector(stopAll:)]
    ];
    _actionButtons.lastObject.contentTintColor = color(1.0, 0.40, 0.35);

    NSArray<NSView*>* views = @[_titleLabel, _subtitleLabel, _wheelPill, _gamePill, _accPill,
        _inputHeading, _controlsHeading, _activityLabel, _steering, _accelerator, _brake,
        _clutch, _buttonGrid, _gainLabel, _rotationLabel, _gainControl, _rotationControl];
    for (NSView* view in views) [self addSubview:view];
    for (NSButton* button in _actionButtons) [self addSubview:button];
    return self;
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSGradient* gradient = [[NSGradient alloc] initWithStartingColor:color(0.055, 0.075, 0.11)
                                                       endingColor:color(0.015, 0.025, 0.045)];
    [gradient drawInRect:self.bounds angle:90];
    const CGFloat width = NSWidth(self.bounds);
    const CGFloat height = NSHeight(self.bounds);
    const CGFloat left_width = std::floor((width - 76) * 0.64);
    const CGFloat cards_y = 318;
    draw_card(NSMakeRect(28, cards_y, left_width, height - cards_y - 158));
    draw_card(NSMakeRect(48 + left_width, cards_y, width - left_width - 76, height - cards_y - 158));
    draw_card(NSMakeRect(28, 28, width - 56, 260));
}

- (void)layout {
    [super layout];
    const CGFloat width = NSWidth(self.bounds);
    const CGFloat height = NSHeight(self.bounds);
    const CGFloat left_width = std::floor((width - 76) * 0.64);
    const CGFloat right_x = 48 + left_width;
    const CGFloat cards_y = 318;
    const CGFloat cards_height = height - cards_y - 158;

    _titleLabel.frame = NSMakeRect(32, height - 67, 300, 38);
    _subtitleLabel.frame = NSMakeRect(34, height - 91, width - 68, 20);
    const CGFloat pill_y = height - 137;
    _wheelPill.frame = NSMakeRect(32, pill_y, 230, 28);
    _gamePill.frame = NSMakeRect(272, pill_y, 190, 28);
    _accPill.frame = NSMakeRect(472, pill_y, width - 504, 28);

    _inputHeading.frame = NSMakeRect(48, cards_y + cards_height - 31, 200, 18);
    const CGFloat meter_width = left_width - 40;
    const CGFloat meter_start = cards_y + cards_height - 77;
    _steering.frame = NSMakeRect(48, meter_start, meter_width, 36);
    _accelerator.frame = NSMakeRect(48, meter_start - 44, meter_width, 36);
    _brake.frame = NSMakeRect(48, meter_start - 88, meter_width, 36);
    _clutch.frame = NSMakeRect(48, meter_start - 132, meter_width, 36);
    _buttonGrid.frame = NSMakeRect(right_x + 20, cards_y + 20,
                                   width - right_x - 48, cards_height - 40);

    _controlsHeading.frame = NSMakeRect(48, 253, 200, 18);
    _gainLabel.frame = NSMakeRect(48, 205, 90, 24);
    _gainControl.frame = NSMakeRect(143, 201, 330, 30);
    _rotationLabel.frame = NSMakeRect(500, 205, 75, 24);
    _rotationControl.frame = NSMakeRect(578, 201, width - 626, 30);
    const CGFloat button_y = 116;
    const CGFloat gap = 10;
    const CGFloat button_width = (width - 96 - (_actionButtons.count - 1) * gap) /
                                 _actionButtons.count;
    for (NSUInteger index = 0; index < _actionButtons.count; ++index) {
        _actionButtons[index].frame = NSMakeRect(48 + index * (button_width + gap), button_y,
                                                 button_width, 42);
    }
    _activityLabel.frame = NSMakeRect(48, 55, width - 96, 32);
}

- (void)updateWithStatus:(const BridgeServer::Status&)status {
    NSColor* green = color(0.31, 0.90, 0.58);
    NSColor* muted = color(0.55, 0.65, 0.78);
    _wheelPill.stringValue = status.wheel_connected
        ? [NSString stringWithFormat:@"● G920 connected  ·  %u°  ·  %u%%",
             status.aperture_degrees, status.gain_percent]
        : @"● Wheel disconnected";
    _wheelPill.textColor = status.wheel_connected ? green : color(1.0, 0.42, 0.36);
    _gamePill.stringValue = status.client_connected
        ? [NSString stringWithFormat:@"● %@ connected",
             [NSString stringWithUTF8String:status.client_name.c_str()]]
        : @"● Game disconnected";
    _gamePill.textColor = status.client_connected ? green : muted;

    const double steering = status.input.steering / 65535.0;
    const double angle = (steering - 0.5) * status.aperture_degrees;
    _steering.value = steering;
    _steering.valueText = status.input_connected
        ? [NSString stringWithFormat:@"%+.1f°", angle] : @"—";
    _steering.accessibilityValue = _steering.valueText;
    _accelerator.value = status.input.accelerator / 65535.0;
    _accelerator.valueText = status.input_connected
        ? [NSString stringWithFormat:@"%.0f%%", _accelerator.value * 100.0] : @"—";
    _accelerator.accessibilityValue = _accelerator.valueText;
    _brake.value = status.input.brake / 65535.0;
    _brake.valueText = status.input_connected
        ? [NSString stringWithFormat:@"%.0f%%", _brake.value * 100.0] : @"—";
    _brake.accessibilityValue = _brake.valueText;
    _clutch.value = status.input.clutch / 65535.0;
    _clutch.valueText = status.input_connected
        ? [NSString stringWithFormat:@"%.0f%%", _clutch.value * 100.0] : @"—";
    _clutch.accessibilityValue = _clutch.valueText;
    for (Cross920MeterView* meter in @[_steering, _accelerator, _brake, _clutch]) {
        meter.alphaValue = status.input_connected ? 1.0 : 0.45;
        meter.needsDisplay = YES;
    }
    _buttonGrid.buttonMask = status.input.buttons;
    _buttonGrid.pov = status.input.pov;
    _buttonGrid.accessibilityValue = [NSString stringWithFormat:@"Buttons 0x%08X, %@",
        status.input.buttons, pov_text(status.input.pov)];
    _buttonGrid.alphaValue = status.input_connected ? 1.0 : 0.45;
    _buttonGrid.needsDisplay = YES;

    const NSInteger gain_values[] = {25, 50, 75, 100};
    for (NSInteger index = 0; index < 4; ++index) {
        if (gain_values[index] == status.gain_percent) _gainControl.selectedSegment = index;
    }
    const NSInteger rotation_values[] = {180, 360, 540, 720, 900};
    for (NSInteger index = 0; index < 5; ++index) {
        if (rotation_values[index] == status.aperture_degrees) _rotationControl.selectedSegment = index;
    }
    if (!status.last_error.empty()) {
        [self setActivityText:[NSString stringWithFormat:@"Last issue: %@",
            [NSString stringWithUTF8String:status.last_error.c_str()]] success:NO];
    }
}

- (void)updateACCFound:(BOOL)found installed:(BOOL)installed registered:(BOOL)registered {
    if (!found) {
        _accPill.stringValue = @"● ACC not found";
        _accPill.textColor = color(1.0, 0.65, 0.32);
    } else if (installed) {
        _accPill.stringValue = registered ? @"● ACC bridge installed" : @"● ACC bridge installed  ·  external launch";
        _accPill.textColor = color(0.31, 0.90, 0.58);
    } else {
        _accPill.stringValue = @"● ACC ready for bridge setup";
        _accPill.textColor = color(1.0, 0.65, 0.32);
    }
}

- (void)setActivityText:(NSString*)text success:(BOOL)success {
    _activityLabel.stringValue = text ? text : @"";
    _activityLabel.textColor = success ? color(0.31, 0.90, 0.58) : color(1.0, 0.55, 0.40);
}
@end
