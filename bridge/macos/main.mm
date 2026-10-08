#import <AppKit/AppKit.h>
#include "bridge_server.hpp"
#include "crossover_installer.hpp"
#import "dashboard_view.hpp"
#include "utilities.hpp"
#include <algorithm>
#include <memory>
#include <sstream>
#include <iostream>

@interface BridgeAppDelegate : NSObject <NSApplicationDelegate>
@end

@implementation BridgeAppDelegate {
    NSStatusItem* _statusItem;
    NSMenu* _menu;
    NSMenuItem* _wheelItem;
    NSMenuItem* _inputItem;
    NSMenuItem* _buttonItem;
    NSMenuItem* _clientItem;
    NSMenuItem* _installItem;
    NSMenuItem* _gamesRootItem;
    NSMenu* _gamesMenu;
    NSMenuItem* _errorItem;
    NSWindow* _dashboardWindow;
    Cross920DashboardView* _dashboardView;
    NSTimer* _timer;
    std::unique_ptr<BridgeServer> _server;
    std::unique_ptr<CrossoverInstaller> _installer;
    std::vector<CrossoverInstaller::GameInfo> _games;
}

- (NSMenuItem*)item:(NSString*)title action:(SEL)action {
    NSMenuItem* item = [[NSMenuItem alloc] initWithTitle:title action:action keyEquivalent:@""];
    item.target = self;
    return item;
}

- (void)applicationDidFinishLaunching:(NSNotification*)notification {
    (void)notification;
    [NSApp setActivationPolicy:NSApplicationActivationPolicyAccessory];
    _server = std::make_unique<BridgeServer>();
    _installer = std::make_unique<CrossoverInstaller>();
    _server->start();

    const NSRect dashboard_frame = NSMakeRect(0, 0, 960, 720);
    _dashboardWindow = [[NSWindow alloc] initWithContentRect:dashboard_frame
        styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                  NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable
        backing:NSBackingStoreBuffered defer:NO];
    _dashboardWindow.title = @"Cross920";
    _dashboardWindow.titleVisibility = NSWindowTitleHidden;
    _dashboardWindow.titlebarAppearsTransparent = YES;
    _dashboardWindow.movableByWindowBackground = YES;
    _dashboardWindow.backgroundColor = NSColor.clearColor;
    _dashboardWindow.appearance = [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
    _dashboardWindow.minSize = NSMakeSize(860, 700);
    _dashboardWindow.releasedWhenClosed = NO;
    _dashboardView = [[Cross920DashboardView alloc] initWithFrame:dashboard_frame target:self];
    _dashboardView.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
    _dashboardWindow.contentView = _dashboardView;
    [_dashboardWindow setFrameAutosaveName:@"Cross920Dashboard"];
    [_dashboardWindow center];

    _statusItem = [[NSStatusBar systemStatusBar] statusItemWithLength:NSVariableStatusItemLength];
    _statusItem.button.title = @"Cross920";
    _menu = [[NSMenu alloc] initWithTitle:@"Cross920"];

    [_menu addItem:[self item:@"Open Cross920 Dashboard…" action:@selector(showDashboard:)]];
    [_menu addItem:[NSMenuItem separatorItem]];

    _wheelItem = [self item:@"Wheel: checking…" action:nil]; _wheelItem.enabled = NO; [_menu addItem:_wheelItem];
    _inputItem = [self item:@"Inputs: checking…" action:nil]; _inputItem.enabled = NO; [_menu addItem:_inputItem];
    _buttonItem = [self item:@"Buttons: checking…" action:nil]; _buttonItem.enabled = NO; [_menu addItem:_buttonItem];
    _clientItem = [self item:@"Game: not connected" action:nil]; _clientItem.enabled = NO; [_menu addItem:_clientItem];
    _installItem = [self item:@"Assetto Corsa: checking…" action:nil]; _installItem.enabled = NO; [_menu addItem:_installItem];
    _errorItem = [self item:@"" action:nil]; _errorItem.enabled = NO; _errorItem.hidden = YES; [_menu addItem:_errorItem];
    [_menu addItem:[NSMenuItem separatorItem]];

    [_menu addItem:[self item:@"Reconnect Wheel" action:@selector(reconnectWheel:)]];
    [_menu addItem:[self item:@"Safe Force Test…" action:@selector(safeForceTest:)]];
    [_menu addItem:[self item:@"Stop All Forces" action:@selector(stopAll:)]];

    NSMenu* gainMenu = [[NSMenu alloc] initWithTitle:@"Gameplay Gain"];
    for (NSNumber* value in @[@25, @50, @75, @100]) {
        NSMenuItem* item = [self item:[NSString stringWithFormat:@"%@%%", value] action:@selector(setGain:)];
        item.tag = value.integerValue; [gainMenu addItem:item];
    }
    NSMenuItem* gainRoot = [self item:@"Gameplay Gain (50%)" action:nil]; gainRoot.submenu = gainMenu; [_menu addItem:gainRoot];

    NSMenu* rotationMenu = [[NSMenu alloc] initWithTitle:@"Steering Rotation"];
    for (NSNumber* value in @[@180, @360, @540, @720, @900]) {
        NSMenuItem* item = [self item:[NSString stringWithFormat:@"%@°", value] action:@selector(setRotation:)];
        item.tag = value.integerValue; [rotationMenu addItem:item];
    }
    NSMenuItem* rotationRoot = [self item:@"Steering Rotation" action:nil]; rotationRoot.submenu = rotationMenu; [_menu addItem:rotationRoot];
    [_menu addItem:[NSMenuItem separatorItem]];
    _gamesMenu = [[NSMenu alloc] initWithTitle:@"Games"];
    _gamesRootItem = [self item:@"Games: scanning…" action:nil];
    _gamesRootItem.submenu = _gamesMenu;
    [_menu addItem:_gamesRootItem];
    [_menu addItem:[self item:@"Install / Repair Assetto Corsa" action:@selector(installOrRepair:)]];
    [_menu addItem:[self item:@"Install / Repair Assetto Corsa Competizione" action:@selector(installOrRepairAcc:)]];
    [_menu addItem:[self item:@"Choose Assetto Corsa…" action:@selector(chooseGame:)]];
    [_menu addItem:[self item:@"Choose CrossOver…" action:@selector(chooseCrossover:)]];
    [_menu addItem:[self item:@"Uninstall from Assetto Corsa…" action:@selector(uninstall:)]];
    [_menu addItem:[self item:@"Uninstall from Assetto Corsa Competizione…" action:@selector(uninstallAcc:)]];
    [_menu addItem:[self item:@"Export Diagnostics…" action:@selector(exportDiagnostics:)]];
    [_menu addItem:[self item:@"Test Wheel Inside CrossOver…" action:@selector(runControllerDiagnostic:)]];
    [_menu addItem:[self item:@"Show Logs…" action:@selector(showLogs:)]];
    [_menu addItem:[NSMenuItem separatorItem]];
    [_menu addItem:[self item:@"Quit Cross920" action:@selector(quitApp:)]];
    _statusItem.menu = _menu;
    [self rebuildGamesMenu];

    _timer = [NSTimer timerWithTimeInterval:0.10 target:self selector:@selector(refreshStatus:)
                                   userInfo:nil repeats:YES];
    [[NSRunLoop mainRunLoop] addTimer:_timer forMode:NSRunLoopCommonModes];
    [self refreshStatus:nil];
    [self showDashboard:nil];
}

- (void)showDashboard:(id)sender {
    (void)sender;
    [_dashboardWindow makeKeyAndOrderFront:nil];
    [NSApp activateIgnoringOtherApps:YES];
}

- (void)rebuildGamesMenu {
    [_gamesMenu removeAllItems];
    _games = _installer->discover_games();
    _gamesRootItem.title = [NSString stringWithFormat:@"Games (%lu found)",
                            static_cast<unsigned long>(_games.size())];
    if (_games.empty()) {
        NSMenuItem* empty = [self item:@"No Steam games found" action:nil];
        empty.enabled = NO;
        [_gamesMenu addItem:empty];
    } else {
        for (std::size_t index = 0; index < _games.size(); ++index) {
            const auto& game = _games[index];
            NSString* name = [NSString stringWithUTF8String:game.name.c_str()];
            NSString* title = game.cross920_supported
                ? [NSString stringWithFormat:@"Launch %@ · Cross920", name]
                : [NSString stringWithFormat:@"Launch %@", name];
            NSMenuItem* item = [self item:title action:@selector(launchGame:)];
            item.tag = static_cast<NSInteger>(index);
            [_gamesMenu addItem:item];
        }
    }
    [_gamesMenu addItem:[NSMenuItem separatorItem]];
    [_gamesMenu addItem:[self item:@"Refresh Game List" action:@selector(refreshGames:)]];
}

- (void)refreshGames:(id)sender {
    (void)sender;
    [self rebuildGamesMenu];
}

- (void)launchGame:(NSMenuItem*)sender {
    const auto index = static_cast<std::size_t>(sender.tag);
    if (index >= _games.size()) return;
    const auto game = _games[index];
    if (game.cross920_supported) {
        if (!game.cross920_installed) {
            NSAlert* setup = [[NSAlert alloc] init];
            setup.messageText = @"Set up Cross920 before launching?";
            setup.informativeText = [NSString stringWithFormat:@"%@ has not been prepared yet. Cross920 will install its wheel bridge beside the executable that reads controllers, then start the game.", [NSString stringWithUTF8String:game.name.c_str()]];
            [setup addButtonWithTitle:@"Install and Launch"];
            [setup addButtonWithTitle:@"Cancel"];
            if ([setup runModal] != NSAlertFirstButtonReturn) return;
        }

        // Reapply the bundled proxy on every supported launch. This makes app
        // updates self-repairing while the installer's original-file backup
        // remains untouched and reversible.
        std::string install_message;
        if (!_installer->install_or_repair_game(game, install_message)) {
            [self showResult:@"Game setup could not finish" message:install_message];
            [self refreshStatus:nil];
            return;
        }
        [self refreshStatus:nil];
    }
    std::string message;
    const bool launched = _installer->launch_game(game, message);
    [self showResult:launched ? @"Game launch requested" : @"Game could not launch" message:message];
}

- (void)runControllerDiagnostic:(id)sender {
    (void)sender;
    if (_server->status().client_connected) {
        [self showResult:@"Close the running game first"
                 message:"The controller test needs temporary exclusive access to the Cross920 bridge."];
        return;
    }
    [_dashboardView setActivityText:@"Running the controller test inside CrossOver…" success:YES];
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        std::string message;
        const bool ok = _installer->run_windows_diagnostic(message);
        dispatch_async(dispatch_get_main_queue(), ^{
            [self showResult:ok ? @"CrossOver sees the G920" : @"CrossOver wheel test failed"
                         message:message];
        });
    });
}

- (void)runLiveInputTest:(id)sender {
    (void)sender;
    const auto initial = _server->status();
    if (!initial.input_connected) {
        [self showResult:@"Wheel inputs are unavailable"
                 message:"Reconnect the G920 before starting the live input test."];
        return;
    }
    [_dashboardView setActivityText:@"Input test running for 10 seconds — turn the wheel, press every pedal and button, and move the D-pad."
                            success:YES];
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        std::uint16_t steering_min = 65535, steering_max = 0;
        std::uint16_t gas_max = 0, brake_max = 0, clutch_max = 0;
        std::uint32_t buttons_seen = 0;
        bool pov_seen = false;
        bool remained_connected = true;
        for (unsigned sample = 0; sample < 200; ++sample) {
            const auto current = _server->status();
            if (!current.input_connected) { remained_connected = false; break; }
            steering_min = std::min(steering_min, current.input.steering);
            steering_max = std::max(steering_max, current.input.steering);
            gas_max = std::max(gas_max, current.input.accelerator);
            brake_max = std::max(brake_max, current.input.brake);
            clutch_max = std::max(clutch_max, current.input.clutch);
            buttons_seen |= current.input.buttons;
            pov_seen = pov_seen || current.input.pov >= 0;
            [NSThread sleepForTimeInterval:0.05];
        }
        const bool steering_moved = steering_max > steering_min + 1000;
        const bool any_movement = steering_moved || gas_max > 1000 || brake_max > 1000 ||
                                  clutch_max > 1000 || buttons_seen != 0 || pov_seen;
        std::ostringstream report;
        report << (remained_connected ? "G920 remained connected.\n" : "G920 disconnected during the test.\n")
               << "Steering: " << (steering_moved ? "movement captured" : "no movement captured")
               << " (" << steering_min << "–" << steering_max << ")\n"
               << "Accelerator peak: " << ((unsigned(gas_max) * 100U) / 65535U) << "%\n"
               << "Brake peak: " << ((unsigned(brake_max) * 100U) / 65535U) << "%\n"
               << "Clutch peak: " << ((unsigned(clutch_max) * 100U) / 65535U) << "%\n"
               << "Buttons seen: 0x" << std::hex << buttons_seen << std::dec << "\n"
               << "D-pad: " << (pov_seen ? "movement captured" : "no movement captured");
        const std::string report_text = report.str();
        dispatch_async(dispatch_get_main_queue(), ^{
            [self showResult:any_movement ? @"Input movement captured" : @"No input movement captured"
                         message:report_text];
        });
    });
}

- (void)applicationWillTerminate:(NSNotification*)notification {
    (void)notification;
    [_timer invalidate];
    if (_server) { _server->stop(); _server.reset(); }
}

- (void)refreshStatus:(NSTimer*)timer {
    (void)timer;
    if (!_server) return;
    const auto status = _server->status();
    _wheelItem.title = status.wheel_connected
        ? [NSString stringWithFormat:@"Wheel: Logitech G920 · %u° · %u%% · %u slots",
              status.aperture_degrees, status.gain_percent, status.effect_slots]
        : @"Wheel: not connected";
    _inputItem.title = status.input_connected
        ? [NSString stringWithFormat:@"Inputs: steer %u · gas %u · brake %u · clutch %u",
              status.input.steering, status.input.accelerator, status.input.brake, status.input.clutch]
        : @"Inputs: not available";
    _buttonItem.title = status.input_connected
        ? [NSString stringWithFormat:@"Buttons: 0x%08X · POV: %d",
              status.input.buttons, status.input.pov]
        : @"Buttons: not available";
    _clientItem.title = status.client_connected
        ? [NSString stringWithFormat:@"Game: %@", [NSString stringWithUTF8String:status.client_name.c_str()]]
        : @"Game: not connected";
    const CrossoverInstaller::GameInfo* acc = nullptr;
    for (const auto& game : _games) {
        if (game.proxy_executable.find("AC2-Win64-Shipping.exe") != std::string::npos) {
            acc = &game;
            break;
        }
    }
    if (!acc) {
        _installItem.title = @"ACC: not found";
    } else if (acc->cross920_installed) {
        _installItem.title = @"ACC: Cross920 installed";
    } else {
        _installItem.title = @"ACC: ready to install";
    }
    [_dashboardView updateWithStatus:status];
    [_dashboardView updateACCFound:acc != nullptr
                         installed:acc ? acc->cross920_installed : NO
                        registered:acc ? !acc->steam_app_id.empty() : NO];
    _errorItem.hidden = status.last_error.empty();
    if (!status.last_error.empty()) _errorItem.title = [NSString stringWithFormat:@"Last error: %@",
        [NSString stringWithUTF8String:status.last_error.c_str()]];
    _statusItem.button.title = status.wheel_connected ? @"Cross920 ●" : @"Cross920";
}

- (void)showResult:(NSString*)title message:(const std::string&)message {
    NSString* dashboard_message = [NSString stringWithUTF8String:message.c_str()];
    NSString* lower_title = title.lowercaseString;
    const BOOL success = [lower_title rangeOfString:@"failed"].location == NSNotFound &&
                         [lower_title rangeOfString:@"could not"].location == NSNotFound &&
                         [lower_title rangeOfString:@"attention"].location == NSNotFound;
    [_dashboardView setActivityText:dashboard_message success:success];
    NSAlert* alert = [[NSAlert alloc] init]; alert.messageText = title;
    alert.informativeText = dashboard_message;
    [alert addButtonWithTitle:@"OK"]; [alert runModal];
}

- (void)reconnectWheel:(id)sender {
    (void)sender;
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        const bool connected = _server->reconnect_wheel();
        const auto status = _server->status();
        const std::string detail = connected
            ? "The Logitech G920 HID++ force-feedback interface is connected."
            : status.last_error.empty() ? "Cross920 could not open the G920 force-feedback interface."
                                        : status.last_error;
        dispatch_async(dispatch_get_main_queue(), ^{
            [self refreshStatus:nil];
            [self showResult:connected ? @"G920 connected" : @"G920 connection failed" message:detail];
        });
    });
}

- (void)safeForceTest:(id)sender {
    (void)sender;
    NSAlert* alert = [[NSAlert alloc] init];
    alert.messageText = @"Secure the wheel before testing";
    alert.informativeText = @"Cross920 will apply a very low (about 1.5%) two-second sine force, then stop and reset the motor.";
    [alert addButtonWithTitle:@"Wheel Is Secure — Test"]; [alert addButtonWithTitle:@"Cancel"];
    if ([alert runModal] != NSAlertFirstButtonReturn) return;
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        const bool ok = _server->safe_test();
        dispatch_async(dispatch_get_main_queue(), ^{
            [self showResult:ok ? @"Safe force test complete" : @"Safe force test failed"
                         message:ok ? "The low-force test completed and all forces were cleared."
                                    : "The wheel did not accept the test. Check the connection and export diagnostics."];
        });
    });
}

- (void)stopAll:(id)sender {
    (void)sender;
    if (_server) _server->emergency_stop();
    [_dashboardView setActivityText:@"All force-feedback effects were stopped." success:YES];
}
- (void)setGain:(NSMenuItem*)sender { if (_server) _server->set_gain_percent((std::uint8_t)sender.tag); [self refreshStatus:nil]; }
- (void)setRotation:(NSMenuItem*)sender { if (_server) _server->set_aperture((std::uint16_t)sender.tag); [self refreshStatus:nil]; }

- (void)dashboardGainChanged:(NSSegmentedControl*)sender {
    const std::uint8_t values[] = {25, 50, 75, 100};
    if (sender.selectedSegment >= 0 && sender.selectedSegment < 4 && _server) {
        const auto value = values[sender.selectedSegment];
        const bool ok = _server->set_gain_percent(value);
        [_dashboardView setActivityText:[NSString stringWithFormat:@"Force gain set to %u%%.", value]
                                success:ok];
        [self refreshStatus:nil];
    }
}

- (void)dashboardRotationChanged:(NSSegmentedControl*)sender {
    const std::uint16_t values[] = {180, 360, 540, 720, 900};
    if (sender.selectedSegment >= 0 && sender.selectedSegment < 5 && _server) {
        const auto value = values[sender.selectedSegment];
        const bool ok = _server->set_aperture(value);
        [_dashboardView setActivityText:[NSString stringWithFormat:@"Steering rotation set to %u°.", value]
                                success:ok];
        [self refreshStatus:nil];
    }
}

- (void)installOrRepair:(id)sender {
    (void)sender; std::string message; const bool ok = _installer->install_or_repair(message);
    [self showResult:ok ? @"Assetto Corsa is ready" : @"Installation could not finish" message:message];
    [self refreshStatus:nil];
}

- (void)installOrRepairAcc:(id)sender {
    (void)sender;
    [self rebuildGamesMenu];
    for (const auto& game : _games) {
        if (game.proxy_executable.find("AC2-Win64-Shipping.exe") == std::string::npos) continue;
        std::string message;
        const bool ok = _installer->install_or_repair_game(game, message);
        [self showResult:ok ? @"Assetto Corsa Competizione is ready" : @"Installation could not finish"
                     message:message];
        [self rebuildGamesMenu];
        return;
    }
    [self showResult:@"Assetto Corsa Competizione was not found"
             message:"Cross920 could not find ACC in the Windows 11 Steam library."];
}

- (void)chooseGame:(id)sender {
    (void)sender; NSOpenPanel* panel = [NSOpenPanel openPanel]; panel.canChooseFiles = YES; panel.canChooseDirectories = NO;
    panel.message = @"Choose Assetto Corsa's 64-bit acs.exe inside the Windows 11 bottle.";
    if ([panel runModal] == NSModalResponseOK) {
        _installer->set_manual_game_executable(panel.URL.path.UTF8String); [self refreshStatus:nil];
    }
}

- (void)chooseCrossover:(id)sender {
    (void)sender; NSOpenPanel* panel = [NSOpenPanel openPanel]; panel.canChooseFiles = YES; panel.canChooseDirectories = NO;
    panel.message = @"Choose CrossOver.app.";
    if ([panel runModal] == NSModalResponseOK) {
        _installer->set_manual_crossover_path(panel.URL.path.UTF8String); [self refreshStatus:nil];
    }
}

- (void)uninstall:(id)sender {
    (void)sender; NSAlert* confirm = [[NSAlert alloc] init]; confirm.messageText = @"Uninstall Cross920 from Assetto Corsa?";
    confirm.informativeText = @"The proxy and settings will be removed and saved backups restored.";
    [confirm addButtonWithTitle:@"Uninstall"]; [confirm addButtonWithTitle:@"Cancel"];
    if ([confirm runModal] != NSAlertFirstButtonReturn) return;
    std::string message; const bool ok = _installer->uninstall(message);
    [self showResult:ok ? @"Cross920 uninstalled" : @"Uninstall needs attention" message:message]; [self refreshStatus:nil];
}

- (void)uninstallAcc:(id)sender {
    (void)sender;
    [self rebuildGamesMenu];
    for (const auto& game : _games) {
        if (game.proxy_executable.find("AC2-Win64-Shipping.exe") == std::string::npos) continue;
        NSAlert* confirm = [[NSAlert alloc] init];
        confirm.messageText = @"Uninstall Cross920 from Assetto Corsa Competizione?";
        confirm.informativeText = @"The ACC proxy and scoped setting will be removed and saved backups restored.";
        [confirm addButtonWithTitle:@"Uninstall"];
        [confirm addButtonWithTitle:@"Cancel"];
        if ([confirm runModal] != NSAlertFirstButtonReturn) return;
        std::string message;
        const bool ok = _installer->uninstall_game(game, message);
        [self showResult:ok ? @"Cross920 uninstalled from ACC" : @"Uninstall needs attention"
                     message:message];
        [self rebuildGamesMenu];
        return;
    }
    [self showResult:@"Assetto Corsa Competizione was not found"
             message:"Cross920 could not find ACC in the Windows 11 Steam library."];
}

- (void)exportDiagnostics:(id)sender {
    (void)sender; NSSavePanel* panel = [NSSavePanel savePanel]; panel.nameFieldStringValue = @"Cross920-Diagnostics.txt";
    if ([panel runModal] != NSModalResponseOK) return;
    const auto status = _server->status(); std::ostringstream report;
    report << "Server listening: " << status.listening << "\nWheel connected: " << status.wheel_connected
           << "\nInput connected: " << status.input_connected << "\nGame connected: " << status.client_connected
           << "\nPackets: " << status.packets_received << "\nFeature slots: " << unsigned(status.effect_slots)
           << "\nHID++ protocol: " << unsigned(status.protocol_major) << "." << unsigned(status.protocol_minor)
           << "\nG920 feature index: " << unsigned(status.feature_index)
           << "\nG920 feature version: " << unsigned(status.feature_version)
           << "\nAperture: " << status.aperture_degrees << "\nGain: " << unsigned(status.gain_percent)
           << "\nLast error: " << status.last_error << "\n\nRecent logs:\n" << Logger::recent_text();
    std::string message; const bool ok = _installer->export_diagnostics(panel.URL.path.UTF8String, report.str(), message);
    [self showResult:ok ? @"Diagnostics exported" : @"Export failed" message:message];
}

- (void)showLogs:(id)sender {
    (void)sender;
    [self showResult:@"Cross920 logs" message:Logger::recent_text()];
}

- (void)quitApp:(id)sender { (void)sender; [NSApp terminate:nil]; }
@end

int main(int argc, const char* argv[]) {
    @autoreleasepool {
        // Installer commands do not open the wheel or start motor effects.
        if (argc >= 2) {
            CrossoverInstaller installer;
            const std::string command = argv[1];
            if (command == "--list-games") {
                for (const auto& game : installer.discover_games()) {
                    std::cout << game.name << "\n  Launch: " << game.executable
                              << "\n  Input: " << game.proxy_executable
                              << "\n  Supported: " << game.cross920_supported << '\n';
                }
                return 0;
            }
            if ((command == "--repair-game" || command == "--launch-game") && argc == 3) {
                for (const auto& game : installer.discover_games()) {
                    if (game.name != argv[2]) continue;
                    std::string message;
                    const bool ok = command == "--repair-game" ?
                        installer.install_or_repair_game(game, message) : installer.launch_game(game, message);
                    std::cout << message << '\n';
                    return ok ? 0 : 1;
                }
                std::cerr << "Game not found: " << argv[2] << '\n';
                return 1;
            }
            std::cerr << "Usage: Cross920 [--list-games | --repair-game NAME | --launch-game NAME]\n";
            return 2;
        }
        NSApplication* application = [NSApplication sharedApplication];
        BridgeAppDelegate* delegate = [[BridgeAppDelegate alloc] init];
        application.delegate = delegate; [application run];
    }
    return 0;
}
