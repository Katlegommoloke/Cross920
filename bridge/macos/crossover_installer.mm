#import <Foundation/Foundation.h>
#include "crossover_installer.hpp"
#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <limits>
#include <sstream>
#include <string_view>
#include <vector>

#ifndef CROSS920_SOURCE_DIR
#define CROSS920_SOURCE_DIR "."
#endif

namespace {
namespace fs = std::filesystem;

constexpr const char* kConfigBackup = "cxbottle.conf.cross920-backup";
constexpr const char* kDllBackup = "dinput8.dll.cross920-backup";
constexpr const char* kDiagnosticBackup = "cross920-diag.exe.cross920-backup";
constexpr const char* kInstallMarker = "cross920.install.json";

bool exists(const std::string& path) {
    return !path.empty() && fs::exists(fs::path(path));
}

std::string first_existing(std::initializer_list<std::string> paths) {
    for (const auto& path : paths) if (exists(path)) return path;
    return {};
}

std::string find_on_volumes(const std::string& suffix) {
    std::error_code error;
    for (const auto& entry : fs::directory_iterator("/Volumes", error)) {
        const auto candidate = entry.path().string() + suffix;
        if (exists(candidate)) return candidate;
    }
    return {};
}

bool copy_file_preserving(const fs::path& from, const fs::path& to, std::string& error) {
    std::error_code code;
    fs::copy_file(from, to, fs::copy_options::overwrite_existing, code);
    if (code) {
        error = "Could not copy " + from.string() + ": " + code.message();
        return false;
    }
    return true;
}

std::string read_text(const fs::path& path) {
    std::ifstream stream(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(stream), {});
}

std::string lowercase(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char character) {
        return static_cast<char>(std::tolower(character));
    });
    return value;
}

std::string acf_value(const std::string& contents, const std::string& key) {
    const std::string needle = "\"" + key + "\"";
    const auto key_position = contents.find(needle);
    if (key_position == std::string::npos) return {};
    const auto value_start = contents.find('"', key_position + needle.size());
    if (value_start == std::string::npos) return {};
    const auto value_end = contents.find('"', value_start + 1);
    return value_end == std::string::npos ? std::string{} :
           contents.substr(value_start + 1, value_end - value_start - 1);
}

bool excluded_game_directory(const std::string& name) {
    const auto value = lowercase(name);
    return value.find("steamworks") != std::string::npos ||
           value.find("controller config") != std::string::npos ||
           value == "_commonredist";
}

std::string normalized_name(const std::string& value) {
    std::string result;
    for (const unsigned char character : lowercase(value)) {
        if (std::isalnum(character)) result.push_back(static_cast<char>(character));
    }
    return result;
}

fs::path preferred_game_executable(const fs::path& directory) {
    const auto folder = lowercase(directory.filename().string());
    std::vector<fs::path> preferred;
    if (folder == "assettocorsa") {
        preferred = {directory / "AssettoCorsa.exe", directory / "acs.exe"};
    } else if (folder == "assetto corsa competizione") {
        preferred = {directory / "Assetto Corsa Competizione/ACC Launcher.exe",
                     directory / "ACC Launcher.exe", directory / "acc.exe",
                     directory / "Assetto Corsa Competizione/acc.exe"};
    } else if (folder == "automobilista 2") {
        preferred = {directory / "AMS2.exe", directory / "AMS2AVX.exe"};
    } else if (folder == "project cars 2") {
        preferred = {directory / "pCARS2AVX.exe", directory / "pCARS2.exe"};
    } else if (folder == "beamng.drive") {
        preferred = {directory / "BeamNG.drive.exe", directory / "Bin64/BeamNG.drive.x64.exe"};
    }
    for (const auto& candidate : preferred) if (fs::exists(candidate)) return candidate;

    fs::path best;
    int best_score = std::numeric_limits<int>::min();
    std::error_code error;
    fs::recursive_directory_iterator iterator(directory, fs::directory_options::skip_permission_denied, error);
    const fs::recursive_directory_iterator end;
    const auto wanted_name = normalized_name(directory.filename().string());
    for (; iterator != end; iterator.increment(error)) {
        if (error) { error.clear(); continue; }
        if (iterator.depth() > 4) { iterator.disable_recursion_pending(); continue; }
        if (iterator->is_directory(error) && excluded_game_directory(iterator->path().filename().string())) {
            iterator.disable_recursion_pending();
            continue;
        }
        if (!iterator->is_regular_file(error) || lowercase(iterator->path().extension().string()) != ".exe") continue;
        const auto filename = lowercase(iterator->path().filename().string());
        if (filename.find("unins") != std::string::npos || filename.find("redist") != std::string::npos ||
            filename.find("setup") != std::string::npos || filename.find("crash") != std::string::npos ||
            filename.find("report") != std::string::npos || filename.find("server") != std::string::npos ||
            filename.find("helper") != std::string::npos || filename.find("editor") != std::string::npos) continue;
        int score = 100 - iterator.depth() * 10;
        const auto stem = normalized_name(iterator->path().stem().string());
        if (stem == wanted_name) score += 100;
        if (filename.find("launcher") != std::string::npos) score += 30;
        if (filename.find("shipping") != std::string::npos) score += 20;
        if (score > best_score) { best_score = score; best = iterator->path(); }
    }
    return best;
}

bool is_64_bit_pe(const fs::path& executable) {
    std::ifstream stream(executable, std::ios::binary);
    std::array<unsigned char, 64> header{};
    if (!stream.read(reinterpret_cast<char*>(header.data()), header.size()) ||
        header[0] != 'M' || header[1] != 'Z') return false;
    const std::uint32_t pe_offset = static_cast<std::uint32_t>(header[0x3c]) |
        (static_cast<std::uint32_t>(header[0x3d]) << 8) |
        (static_cast<std::uint32_t>(header[0x3e]) << 16) |
        (static_cast<std::uint32_t>(header[0x3f]) << 24);
    stream.clear();
    stream.seekg(pe_offset);
    std::array<unsigned char, 6> signature{};
    if (!stream.read(reinterpret_cast<char*>(signature.data()), signature.size())) return false;
    return signature[0] == 'P' && signature[1] == 'E' && signature[2] == 0 &&
           signature[3] == 0 && signature[4] == 0x64 && signature[5] == 0x86;
}

bool imports_directinput8(const fs::path& executable) {
    if (!is_64_bit_pe(executable)) return false;
    std::ifstream stream(executable, std::ios::binary);
    if (!stream) return false;
    constexpr std::string_view needle = "dinput8.dll";
    std::array<char, 65536> buffer{};
    std::string overlap;
    while (stream) {
        stream.read(buffer.data(), buffer.size());
        const auto count = stream.gcount();
        if (count <= 0) break;
        std::string chunk = overlap + std::string(buffer.data(), static_cast<std::size_t>(count));
        std::transform(chunk.begin(), chunk.end(), chunk.begin(), [](unsigned char character) {
            return static_cast<char>(std::tolower(character));
        });
        if (chunk.find(needle) != std::string::npos) return true;
        const auto keep = std::min(chunk.size(), needle.size() - 1);
        overlap = chunk.substr(chunk.size() - keep);
    }
    return false;
}

fs::path find_directinput_executable(const fs::path& directory, const fs::path& preferred) {
    if (!preferred.empty() && imports_directinput8(preferred)) return preferred;
    fs::path best;
    int best_score = std::numeric_limits<int>::min();
    std::error_code error;
    fs::recursive_directory_iterator iterator(
        directory, fs::directory_options::skip_permission_denied, error);
    const fs::recursive_directory_iterator end;
    for (; iterator != end; iterator.increment(error)) {
        if (error) { error.clear(); continue; }
        if (iterator.depth() > 5) { iterator.disable_recursion_pending(); continue; }
        if (!iterator->is_regular_file(error) ||
            lowercase(iterator->path().extension().string()) != ".exe") continue;
        const auto filename = lowercase(iterator->path().filename().string());
        if (filename.rfind("._", 0) == 0 || filename.find("unins") != std::string::npos ||
            filename.find("setup") != std::string::npos || filename.find("crash") != std::string::npos ||
            filename.find("report") != std::string::npos || filename.find("server") != std::string::npos ||
            filename.find("helper") != std::string::npos || filename.find("redist") != std::string::npos) continue;
        if (!imports_directinput8(iterator->path())) continue;
        int score = 100 - iterator.depth() * 10;
        if (filename.find("shipping") != std::string::npos) score += 25;
        if (filename.find("avx") != std::string::npos) score += 10;
        if (score > best_score) { best_score = score; best = iterator->path(); }
    }
    return best;
}

bool write_text(const fs::path& path, const std::string& text, std::string& error) {
    const fs::path temporary = path.string() + ".cross920-tmp";
    {
        std::ofstream stream(temporary, std::ios::binary | std::ios::trunc);
        if (!stream || !(stream << text)) {
            error = "Could not write " + temporary.string();
            return false;
        }
    }
    std::error_code code;
    fs::rename(temporary, path, code);
    if (code) {
        fs::remove(temporary);
        error = "Could not update " + path.string() + ": " + code.message();
        return false;
    }
    return true;
}

std::string bundled_artifact(NSString* name, NSString* extension, const char* filename) {
    @autoreleasepool {
        NSString* resource = [[NSBundle mainBundle] pathForResource:name ofType:extension];
        if (resource) return resource.UTF8String;
    }
    return first_existing({
        std::string(CROSS920_SOURCE_DIR) + "/artifacts/" + filename,
        std::string(CROSS920_SOURCE_DIR) + "/build-windows/" + filename,
    });
}

std::string proxy_artifact() { return bundled_artifact(@"dinput8", @"dll", "dinput8.dll"); }
std::string diagnostic_artifact() {
    return bundled_artifact(@"cross920-diag", @"exe", "cross920-diag.exe");
}

std::string replace_or_add_environment(std::string contents) {
    const std::string setting = "\"SDL_JOYSTICK_WHEEL_DEVICES\" = \"0x046d/0xc262\"";
    const std::string key = "\"SDL_JOYSTICK_WHEEL_DEVICES\"";
    const auto existing = contents.find(key);
    if (existing != std::string::npos) {
        const auto end = contents.find('\n', existing);
        contents.replace(existing, end == std::string::npos ? contents.size() - existing : end - existing, setting);
        return contents;
    }
    const auto section = contents.find("[EnvironmentVariables]");
    if (section == std::string::npos) return contents + "\n[EnvironmentVariables]\n" + setting + "\n";
    const auto line_end = contents.find('\n', section);
    contents.insert(line_end == std::string::npos ? contents.size() : line_end + 1, setting + "\n");
    return contents;
}

std::string install_registry(const std::string& executable_name, bool configure_ac_launcher) {
    std::string registry = "REGEDIT4\r\n\r\n"
        "[HKEY_LOCAL_MACHINE\\System\\CurrentControlSet\\Services\\WineBus]\r\n"
        "\"Enable SDL\"=dword:00000001\r\n\r\n"
        "[HKEY_CURRENT_USER\\Software\\Wine\\AppDefaults\\" + executable_name +
        "\\DllOverrides]\r\n\"dinput8\"=\"native,builtin\"\r\n";
    if (configure_ac_launcher) {
        registry += "\r\n[HKEY_CURRENT_USER\\Software\\Wine\\AppDefaults\\AssettoCorsa.exe"
                    "\\DllOverrides]\r\n\"mscoree\"=\"native,builtin\"\r\n";
    }
    return registry;
}

std::string uninstall_registry(const std::string& executable_name, bool configure_ac_launcher) {
    std::string registry = "REGEDIT4\r\n\r\n"
        "[HKEY_CURRENT_USER\\Software\\Wine\\AppDefaults\\" + executable_name +
        "\\DllOverrides]\r\n\"dinput8\"=-\r\n";
    if (configure_ac_launcher) {
        registry += "\r\n[HKEY_CURRENT_USER\\Software\\Wine\\AppDefaults\\AssettoCorsa.exe"
                    "\\DllOverrides]\r\n\"mscoree\"=-\r\n";
    }
    return registry;
}

fs::path proxy_executable_for(const fs::path& directory, const fs::path& preferred) {
    const auto folder = lowercase(directory.filename().string());
    if (folder == "assettocorsa") return directory / "acs.exe";
    if (folder == "assetto corsa competizione") {
        const auto direct = directory / "AC2/Binaries/Win64/AC2-Win64-Shipping.exe";
        return fs::exists(direct) ? direct :
            directory / "Assetto Corsa Competizione/AC2/Binaries/Win64/AC2-Win64-Shipping.exe";
    }
    // Controller compatibility is independent of Steam registration. Always
    // target the 64-bit input process, not just the launcher.
    return find_directinput_executable(directory, preferred);
}

std::vector<std::string> input_executable_names(const fs::path& target) {
    std::vector<std::string> names{target.filename().string()};
    const auto folder = lowercase(target.parent_path().filename().string());
    const std::vector<std::string> variants = folder == "automobilista 2" ?
        std::vector<std::string>{"AMS2.exe", "AMS2AVX.exe"} : folder == "project cars 2" ?
        std::vector<std::string>{"pCARS2.exe", "pCARS2AVX.exe"} : std::vector<std::string>{};
    for (const auto& name : variants) {
        if (name != names.front() && imports_directinput8(target.parent_path() / name)) {
            names.push_back(name);
        }
    }
    return names;
}

std::string wine_path_for(const fs::path& bottle, const fs::path& path) {
    const auto relative = path.lexically_relative(bottle / "drive_c");
    if (!relative.empty() && *relative.begin() != "..") return "C:/" + relative.generic_string();
    return "Z:" + path.generic_string();
}

fs::path acc_controls_path(const std::string& bottle, const fs::path& target) {
    if (lowercase(target.filename().string()) != "ac2-win64-shipping.exe") return {};
    return fs::path(bottle) / "drive_c/users/crossover/Documents/Assetto Corsa Competizione/Config/controls.json";
}

bool repair_acc_axes(const fs::path& path, std::string& error) {
    if (path.empty() || !fs::exists(path)) return true;
    @autoreleasepool {
        const auto contents = read_text(path);
        NSData* data = [NSData dataWithBytes:contents.data() length:contents.size()];
        NSError* json_error = nil;
        id document = [NSJSONSerialization JSONObjectWithData:data
            options:NSJSONReadingMutableContainers error:&json_error];
        if (![document isKindOfClass:[NSMutableDictionary class]]) {
            error = "ACC controls could not be read: " + std::string(json_error ? json_error.localizedDescription.UTF8String : "invalid JSON");
            return false;
        }
        id devices = document[@"commandDevices"];
        if (![devices isKindOfClass:[NSArray class]]) return true;
        bool changed = false;
        for (id device in devices) {
            if (![device isKindOfClass:[NSMutableDictionary class]]) continue;
            id guid = device[@"instanceGuid"];
            if (![guid isKindOfClass:[NSString class]] ||
                [guid caseInsensitiveCompare:@"{89C92001-7F1B-4E75-9C18-460DC2629200}"] != NSOrderedSame) continue;
            device[@"raceCommandAxisList"] = [@[
                @{@"axisIndex": @0, @"axisCode": @"Steer", @"minRange": @(-1), @"maxRange": @1, @"isCombined": @NO},
                @{@"axisIndex": @2, @"axisCode": @"Gas", @"minRange": @(-1), @"maxRange": @1, @"isCombined": @NO},
                @{@"axisIndex": @5, @"axisCode": @"Brake", @"minRange": @(-1), @"maxRange": @1, @"isCombined": @NO},
                @{@"axisIndex": @6, @"axisCode": @"Clutch", @"minRange": @(-1), @"maxRange": @1, @"isCombined": @NO}
            ] mutableCopy];
            changed = true;
        }
        if (!changed) return true;
        const fs::path backup = path.string() + ".cross920-backup";
        if (!fs::exists(backup) && !copy_file_preserving(path, backup, error)) return false;
        NSData* output = [NSJSONSerialization dataWithJSONObject:document options:NSJSONWritingPrettyPrinted error:&json_error];
        if (!output) { error = json_error.localizedDescription.UTF8String; return false; }
        return write_text(path, std::string(static_cast<const char*>(output.bytes), output.length), error);
    }
}

bool has_other_install_marker(const fs::path& games_root, const fs::path& current_marker) {
    std::error_code error;
    fs::recursive_directory_iterator iterator(
        games_root, fs::directory_options::skip_permission_denied, error);
    const fs::recursive_directory_iterator end;
    for (; iterator != end; iterator.increment(error)) {
        if (error) { error.clear(); continue; }
        if (iterator.depth() > 8) { iterator.disable_recursion_pending(); continue; }
        if (iterator->is_regular_file(error) && iterator->path().filename() == kInstallMarker &&
            iterator->path() != current_marker) return true;
    }
    return false;
}
}  // namespace

CrossoverInstaller::Status CrossoverInstaller::inspect() const {
    Status status;
    status.crossover_path = first_existing({
        manual_crossover_path_,
        "/Applications/CrossOver.app",
        "/Applications/Crossover.app",
        find_on_volumes("/CrossOver.app"),
    });
    status.crossover_found = exists(status.crossover_path);

    const char* user_home = std::getenv("HOME");
    const std::string home = user_home ? user_home : "";
    status.bottle_path = first_existing({
        home + "/Library/Application Support/CrossOver/Bottles/Windows 11",
        find_on_volumes("/Crossover/Bottles/Windows 11"),
        find_on_volumes("/CrossOver/Bottles/Windows 11"),
    });
    status.bottle_found = exists(status.bottle_path + "/cxbottle.conf");

    if (exists(manual_game_executable_)) {
        status.game_executable = manual_game_executable_;
        fs::path ancestor = fs::path(manual_game_executable_).parent_path();
        while (!ancestor.empty() && ancestor != ancestor.root_path()) {
            if (exists((ancestor / "cxbottle.conf").string())) {
                status.bottle_path = ancestor.string();
                status.bottle_found = true;
                break;
            }
            ancestor = ancestor.parent_path();
        }
    } else {
        const std::string relative_game =
            "/drive_c/Program Files (x86)/Steam/steamapps/common/assettocorsa/acs.exe";
        status.game_executable = status.bottle_path + relative_game;
    }
    status.games_root = status.bottle_path +
        "/drive_c/Program Files (x86)/Steam/steamapps/common";
    status.game_found = exists(status.game_executable);
    status.proxy_available = exists(proxy_artifact());
    status.installed = status.game_found && exists(fs::path(status.game_executable).parent_path().string() + "/" + kInstallMarker);
    status.detail = status.installed ? "Cross920 is installed for Assetto Corsa" :
                    status.game_found ? "Assetto Corsa is ready for installation" :
                    "Assetto Corsa was not found in the Windows 11 bottle";
    return status;
}

void CrossoverInstaller::set_manual_crossover_path(const std::string& path) {
    manual_crossover_path_ = path;
}

void CrossoverInstaller::set_manual_game_executable(const std::string& path) {
    manual_game_executable_ = path;
}

std::vector<CrossoverInstaller::GameInfo> CrossoverInstaller::discover_games() const {
    const Status status = inspect();
    std::vector<GameInfo> games;
    if (!status.bottle_found || !exists(status.games_root)) return games;

    struct Manifest {
        std::string name;
        std::string directory;
        std::string app_id;
    };
    std::vector<Manifest> manifests;
    const fs::path steamapps = fs::path(status.games_root).parent_path();
    std::error_code error;
    for (const auto& entry : fs::directory_iterator(steamapps, error)) {
        const auto filename = lowercase(entry.path().filename().string());
        if (!entry.is_regular_file(error) || filename.rfind("appmanifest_", 0) != 0 ||
            entry.path().extension() != ".acf") continue;
        const auto contents = read_text(entry.path());
        Manifest manifest{acf_value(contents, "name"), acf_value(contents, "installdir"),
                          acf_value(contents, "appid")};
        if (!manifest.directory.empty()) manifests.push_back(std::move(manifest));
    }

    error.clear();
    for (const auto& entry : fs::directory_iterator(status.games_root, error)) {
        if (!entry.is_directory(error)) continue;
        const std::string folder_name = entry.path().filename().string();
        if (excluded_game_directory(folder_name)) continue;

        GameInfo game;
        game.name = folder_name;
        game.install_directory = entry.path().string();
        const auto folder_key = lowercase(folder_name);
        for (const auto& manifest : manifests) {
            if (lowercase(manifest.directory) == folder_key) {
                if (!manifest.name.empty()) game.name = manifest.name;
                game.steam_app_id = manifest.app_id;
                break;
            }
        }
        const auto executable = preferred_game_executable(entry.path());
        if (!executable.empty()) game.executable = executable.string();
        if (game.steam_app_id.empty() && game.executable.empty()) continue;
        const auto proxy_executable = proxy_executable_for(entry.path(), executable);
        game.proxy_executable = proxy_executable.string();
        game.cross920_supported = !proxy_executable.empty() && fs::exists(proxy_executable);
        game.cross920_installed = game.cross920_supported &&
            fs::exists(proxy_executable.parent_path() / kInstallMarker);
        games.push_back(std::move(game));
    }
    std::sort(games.begin(), games.end(), [](const GameInfo& left, const GameInfo& right) {
        return lowercase(left.name) < lowercase(right.name);
    });
    return games;
}

bool CrossoverInstaller::launch_game(const GameInfo& game, std::string& message) const {
    const Status status = inspect();
    if (!status.crossover_found || !status.bottle_found) {
        message = "CrossOver or the Windows 11 bottle was not found.";
        return false;
    }
    const fs::path wine_path = fs::path(status.crossover_path) /
        "Contents/SharedSupport/CrossOver/bin/wine";
    const fs::path steam_path = fs::path(status.bottle_path) /
        "drive_c/Program Files (x86)/Steam/steam.exe";
    const auto folder = lowercase(fs::path(game.install_directory).filename().string());
    const bool explicit_launcher = folder == "assettocorsa" ||
        folder == "assetto corsa competizione" || folder == "automobilista 2" || folder == "project cars 2";
    const bool use_steam = !explicit_launcher && !game.steam_app_id.empty() && fs::exists(steam_path);
    if (!use_steam && !exists(game.executable)) {
        message = "No launchable executable was found for " + game.name + ".";
        return false;
    }

    @autoreleasepool {
        NSTask* task = [[NSTask alloc] init];
        task.executableURL = [NSURL fileURLWithPath:
            [NSString stringWithUTF8String:wine_path.string().c_str()]];
        NSMutableArray<NSString*>* arguments = [NSMutableArray arrayWithObjects:
            @"--bottle", [NSString stringWithUTF8String:status.bottle_path.c_str()],
            @"--wait", @"--workdir",
            [NSString stringWithUTF8String:wine_path_for(status.bottle_path,
                use_steam ? steam_path.parent_path() : fs::path(game.executable).parent_path()).c_str()],
            @"--cx-app",
            [NSString stringWithUTF8String:wine_path_for(status.bottle_path,
                use_steam ? steam_path : fs::path(game.executable)).c_str()], nil];
        if (use_steam) {
            [arguments addObject:@"-applaunch"];
            [arguments addObject:[NSString stringWithUTF8String:game.steam_app_id.c_str()]];
        }
        task.arguments = arguments;
        task.standardOutput = [NSFileHandle fileHandleWithNullDevice];
        task.standardError = [NSFileHandle fileHandleWithNullDevice];
        NSError* launch_error = nil;
        if (![task launchAndReturnError:&launch_error]) {
            message = launch_error.localizedDescription.UTF8String;
            return false;
        }
    }
    message = "Launching " + game.name + (use_steam ? " through Steam." : " through CrossOver.");
    return true;
}

bool CrossoverInstaller::run_windows_diagnostic(std::string& message) const {
    const Status status = inspect();
    const auto proxy = proxy_artifact();
    const auto diagnostic = diagnostic_artifact();
    if (!status.crossover_found || !status.bottle_found || !exists(proxy) || !exists(diagnostic)) {
        message = "CrossOver, the Windows 11 bottle, or the bundled diagnostic files were not found.";
        return false;
    }

    NSString* folder_name = [NSString stringWithFormat:@"cross920-diagnostic-%@", NSUUID.UUID.UUIDString];
    const fs::path temporary = fs::path(NSTemporaryDirectory().UTF8String) / folder_name.UTF8String;
    std::error_code code;
    fs::create_directories(temporary, code);
    std::string error;
    const fs::path temporary_proxy = temporary / "dinput8.dll";
    const fs::path temporary_diagnostic = temporary / "cross920-diag.exe";
    const fs::path proxy_log = temporary / "cross920_proxy.log";
    if (code || !copy_file_preserving(proxy, temporary_proxy, error) ||
        !copy_file_preserving(diagnostic, temporary_diagnostic, error)) {
        fs::remove_all(temporary, code);
        message = code ? code.message() : error;
        return false;
    }
    std::ofstream(proxy_log).close();

    int termination_status = -1;
    std::string console_output;
    @autoreleasepool {
        const fs::path wine_path = fs::path(status.crossover_path) /
            "Contents/SharedSupport/CrossOver/bin/wine";
        NSTask* task = [[NSTask alloc] init];
        task.executableURL = [NSURL fileURLWithPath:
            [NSString stringWithUTF8String:wine_path.string().c_str()]];
        task.arguments = @[@"--bottle", [NSString stringWithUTF8String:status.bottle_path.c_str()],
                           @"--dll", @"dinput8=n,b", @"--no-gui", @"--wait",
                           [NSString stringWithUTF8String:temporary_diagnostic.string().c_str()]];
        NSPipe* pipe = [NSPipe pipe];
        task.standardOutput = pipe;
        task.standardError = pipe;
        NSError* launch_error = nil;
        if (![task launchAndReturnError:&launch_error]) {
            fs::remove_all(temporary, code);
            message = launch_error.localizedDescription.UTF8String;
            return false;
        }
        [task waitUntilExit];
        const NSData* output = [pipe.fileHandleForReading readDataToEndOfFile];
        console_output.assign(static_cast<const char*>(output.bytes), output.length);
        termination_status = task.terminationStatus;
    }
    const std::string trace = read_text(proxy_log);
    fs::remove_all(temporary, code);
    const bool authenticated = trace.find("bridge hello succeeded") != std::string::npos;
    const bool enumerated = trace.find("GetCapabilities") != std::string::npos;
    const bool input_received = trace.find("Synthetic input snapshot succeeded") != std::string::npos;
    if (termination_status == 0 && authenticated && enumerated && input_received) {
        message = "CrossOver detected one usable G920 DirectInput device.\n\n" + trace;
        return true;
    }
    message = "The Windows controller test did not complete successfully.\n\n" + trace + console_output;
    return false;
}

bool CrossoverInstaller::run_registry_import(const Status& status, const std::string& registry_text,
                                             std::string& error) {
    if (!status.crossover_found || !status.bottle_found) {
        error = "CrossOver or the Windows 11 bottle was not found";
        return false;
    }
    @autoreleasepool {
        NSString* temporary = [NSTemporaryDirectory() stringByAppendingPathComponent:
            [NSString stringWithFormat:@"cross920-%@.reg", NSUUID.UUID.UUIDString]];
        NSError* write_error = nil;
        NSString* text = [NSString stringWithUTF8String:registry_text.c_str()];
        if (![text writeToFile:temporary atomically:YES encoding:NSUTF8StringEncoding error:&write_error]) {
            error = write_error.localizedDescription.UTF8String;
            return false;
        }
        NSString* wine = [NSString stringWithUTF8String:(status.crossover_path +
            "/Contents/SharedSupport/CrossOver/bin/wine").c_str()];
        NSTask* task = [[NSTask alloc] init];
        task.executableURL = [NSURL fileURLWithPath:wine];
        task.arguments = @[@"--bottle", [NSString stringWithUTF8String:status.bottle_path.c_str()],
                           @"regedit", @"/S", temporary];
        NSPipe* pipe = [NSPipe pipe];
        task.standardError = pipe;
        NSError* launch_error = nil;
        const bool launched = [task launchAndReturnError:&launch_error];
        if (launched) [task waitUntilExit];
        [[NSFileManager defaultManager] removeItemAtPath:temporary error:nil];
        if (!launched || task.terminationStatus != 0) {
            NSData* data = [pipe.fileHandleForReading readDataToEndOfFile];
            NSString* output = [[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding];
            error = launch_error ? launch_error.localizedDescription.UTF8String :
                    (output.length ? output.UTF8String : "CrossOver registry import failed");
            return false;
        }
    }
    return true;
}

bool CrossoverInstaller::install_or_repair(std::string& message) const {
    const auto games = discover_games();
    const auto game = std::find_if(games.begin(), games.end(), [](const GameInfo& candidate) {
        return lowercase(fs::path(candidate.proxy_executable).filename().string()) == "acs.exe";
    });
    if (game == games.end()) {
        message = "Assetto Corsa was not found in the Windows 11 bottle.";
        return false;
    }
    return install_or_repair_game(*game, message);
}

bool CrossoverInstaller::install_or_repair_game(const GameInfo& game, std::string& message) const {
    const Status status = inspect();
    const fs::path proxy_target = game.proxy_executable;
    const auto target_name = lowercase(proxy_target.filename().string());
    const bool supported_target = game.cross920_supported && imports_directinput8(proxy_target);
    if (!status.bottle_found || !game.cross920_supported || !supported_target ||
        !exists(proxy_target.string()) || !status.proxy_available) {
        message = target_name == "acs.exe" && !exists(proxy_target.string()) ?
            "Assetto Corsa's 64-bit simulator acs.exe is missing. Restore the game files using Steam's Verify integrity action; AssettoCorsa.exe is only the launcher." :
            !status.proxy_available ? "Build dinput8.dll before installing" :
            "The supported game executable was not found in the Windows 11 bottle.";
        return false;
    }
    const fs::path config = fs::path(status.bottle_path) / "cxbottle.conf";
    const fs::path config_backup = fs::path(status.bottle_path) / kConfigBackup;
    const fs::path game_directory = proxy_target.parent_path();
    const fs::path installed_dll = game_directory / "dinput8.dll";
    const fs::path dll_backup = game_directory / kDllBackup;
    const fs::path installed_diagnostic = game_directory / "cross920-diag.exe";
    const fs::path diagnostic_backup = game_directory / kDiagnosticBackup;
    const fs::path marker_path = game_directory / kInstallMarker;
    const bool already_owned = exists(marker_path.string());
    std::string error;

    struct Snapshot {
        fs::path target;
        fs::path saved;
        bool existed = false;
    };
    NSString* transaction_name = [NSString stringWithFormat:@"cross920-install-%@", NSUUID.UUID.UUIDString];
    const fs::path transaction_directory = fs::path(NSTemporaryDirectory().UTF8String) /
                                           transaction_name.UTF8String;
    std::error_code transaction_error;
    fs::create_directories(transaction_directory, transaction_error);
    if (transaction_error) {
        message = "Could not create an installer rollback area: " + transaction_error.message();
        return false;
    }
    std::vector<fs::path> changed_paths{
        config, config_backup, installed_dll, dll_backup, installed_diagnostic,
        diagnostic_backup, marker_path};
    const auto controls = acc_controls_path(status.bottle_path, proxy_target);
    if (!controls.empty() && fs::exists(controls)) {
        changed_paths.push_back(controls);
        changed_paths.push_back(controls.string() + ".cross920-backup");
    }
    std::vector<Snapshot> snapshots;
    snapshots.reserve(changed_paths.size());
    for (std::size_t index = 0; index < changed_paths.size(); ++index) {
        Snapshot snapshot{changed_paths[index], transaction_directory / std::to_string(index),
                          exists(changed_paths[index].string())};
        if (snapshot.existed && !copy_file_preserving(snapshot.target, snapshot.saved, error)) {
            fs::remove_all(transaction_directory, transaction_error);
            message = "Could not prepare a reversible install: " + error;
            return false;
        }
        snapshots.push_back(std::move(snapshot));
    }
    const auto fail_and_restore = [&](const std::string& failure) {
        std::string rollback_error;
        for (auto item = snapshots.rbegin(); item != snapshots.rend(); ++item) {
            std::error_code code;
            if (item->existed) {
                fs::copy_file(item->saved, item->target, fs::copy_options::overwrite_existing, code);
            } else {
                fs::remove(item->target, code);
            }
            if (code && rollback_error.empty()) rollback_error = code.message();
        }
        std::error_code cleanup_error;
        fs::remove_all(transaction_directory, cleanup_error);
        message = failure;
        if (!rollback_error.empty()) message += " Rollback also needs attention: " + rollback_error;
        else message += " All file changes from this attempt were rolled back.";
        return false;
    };

    if (!exists(config_backup.string()) && !copy_file_preserving(config, config_backup, error)) {
        return fail_and_restore(error);
    }
    if (!write_text(config, replace_or_add_environment(read_text(config)), error)) {
        return fail_and_restore(error);
    }
    if (!already_owned && exists(installed_dll.string()) && !exists(dll_backup.string()) &&
        !copy_file_preserving(installed_dll, dll_backup, error)) {
        return fail_and_restore(error);
    }
    if (!copy_file_preserving(proxy_artifact(), installed_dll, error)) {
        return fail_and_restore(error);
    }
    if (!already_owned && exists(installed_diagnostic.string()) && !exists(diagnostic_backup.string()) &&
        !copy_file_preserving(installed_diagnostic, diagnostic_backup, error)) {
        return fail_and_restore(error);
    }
    if (exists(diagnostic_artifact()) &&
        !copy_file_preserving(diagnostic_artifact(), installed_diagnostic, error)) {
        return fail_and_restore(error);
    }
    std::ostringstream marker;
    marker << "{\n  \"version\": \"" << CROSS920_VERSION << "\",\n"
           << "  \"installedProxy\": \"" << installed_dll.string() << "\"\n}\n";
    if (!write_text(marker_path, marker.str(), error)) {
        return fail_and_restore(error);
    }
    if (!repair_acc_axes(controls, error)) return fail_and_restore(error);
    const bool configure_ac_launcher = target_name == "acs.exe";
    std::string registry;
    for (const auto& executable : input_executable_names(proxy_target)) {
        const auto section = install_registry(executable, configure_ac_launcher);
        registry += registry.empty() ? section : section.substr(std::string("REGEDIT4\r\n\r\n").size());
    }
    if (!run_registry_import(status, registry, error)) {
        return fail_and_restore(error);
    }
    fs::remove_all(transaction_directory, transaction_error);
    message = "Cross920 was installed for " + game.name +
              ". The wheel bridge and SDL wheel hint are configured" +
              std::string(configure_ac_launcher ?
                  ", along with the native .NET loader for the legacy launcher" : "") +
              ". All replaced files were backed up.";
    return true;
}

bool CrossoverInstaller::uninstall(std::string& message) const {
    const auto games = discover_games();
    const auto game = std::find_if(games.begin(), games.end(), [](const GameInfo& candidate) {
        return lowercase(fs::path(candidate.proxy_executable).filename().string()) == "acs.exe";
    });
    if (game == games.end()) {
        message = "Assetto Corsa was not found in the Windows 11 bottle.";
        return false;
    }
    return uninstall_game(*game, message);
}

bool CrossoverInstaller::uninstall_game(const GameInfo& game, std::string& message) const {
    const Status status = inspect();
    const fs::path proxy_target = game.proxy_executable;
    const auto target_name = lowercase(proxy_target.filename().string());
    const bool supported_target = imports_directinput8(proxy_target) ||
        exists((proxy_target.parent_path() / kInstallMarker).string());
    if (!status.bottle_found || !supported_target || !exists(proxy_target.string())) {
        message = "The supported game executable was not found in the Windows 11 bottle.";
        return false;
    }
    const fs::path game_directory = proxy_target.parent_path();
    const fs::path installed_dll = game_directory / "dinput8.dll";
    const fs::path dll_backup = game_directory / kDllBackup;
    const fs::path installed_diagnostic = game_directory / "cross920-diag.exe";
    const fs::path diagnostic_backup = game_directory / kDiagnosticBackup;
    const fs::path config = fs::path(status.bottle_path) / "cxbottle.conf";
    const fs::path config_backup = fs::path(status.bottle_path) / kConfigBackup;
    const bool marker_exists = exists((game_directory / kInstallMarker).string());
    if (!marker_exists && !exists(dll_backup.string()) && !exists(config_backup.string()) &&
        !exists(diagnostic_backup.string())) {
        message = "Cross920 is not installed for this Assetto Corsa copy.";
        return false;
    }
    std::string registry_error;
    const bool configure_ac_launcher = target_name == "acs.exe";
    std::string registry;
    for (const auto& executable : input_executable_names(proxy_target)) {
        const auto section = uninstall_registry(executable, configure_ac_launcher);
        registry += registry.empty() ? section : section.substr(std::string("REGEDIT4\r\n\r\n").size());
    }
    if (!run_registry_import(status, registry, registry_error)) {
        message = "Nothing was removed because the registry override could not be cleared: " + registry_error;
        return false;
    }
    std::error_code code;
    if (exists(dll_backup.string())) {
        fs::copy_file(dll_backup, installed_dll, fs::copy_options::overwrite_existing, code);
        if (code) { message = "Could not restore the original dinput8.dll: " + code.message(); return false; }
        fs::remove(dll_backup, code);
    } else if (marker_exists) {
        fs::remove(installed_dll, code);
    }
    code.clear();
    if (exists(diagnostic_backup.string())) {
        fs::copy_file(diagnostic_backup, installed_diagnostic, fs::copy_options::overwrite_existing, code);
        if (code) { message = "Could not restore the original diagnostic utility: " + code.message(); return false; }
        fs::remove(diagnostic_backup, code);
    } else if (marker_exists) {
        fs::remove(installed_diagnostic, code);
    }
    const fs::path marker_path = game_directory / kInstallMarker;
    const auto controls = acc_controls_path(status.bottle_path, proxy_target);
    if (!controls.empty() && exists(controls.string() + ".cross920-backup")) {
        fs::copy_file(controls.string() + ".cross920-backup", controls,
                      fs::copy_options::overwrite_existing, code);
        if (code) { message = "Could not restore ACC controls: " + code.message(); return false; }
        fs::remove(controls.string() + ".cross920-backup", code);
    }
    fs::remove(marker_path, code);
    code.clear();
    if (!has_other_install_marker(status.games_root, marker_path) && exists(config_backup.string())) {
        fs::copy_file(config_backup, config, fs::copy_options::overwrite_existing, code);
        if (code) { message = "Could not restore cxbottle.conf: " + code.message(); return false; }
        fs::remove(config_backup, code);
    }
    message = "Cross920 was removed from " + game.name +
              " and available backups were restored.";
    return true;
}

bool CrossoverInstaller::export_diagnostics(const std::string& destination,
                                            const std::string& runtime_report,
                                            std::string& message) const {
    const Status status = inspect();
    std::ostringstream report;
    report << "Cross920 " << CROSS920_VERSION << " diagnostics\n\n"
           << runtime_report << "\n"
           << "CrossOver: " << (status.crossover_found ? status.crossover_path : "not found") << "\n"
           << "Bottle: " << (status.bottle_found ? status.bottle_path : "not found") << "\n"
           << "Assetto Corsa: " << (status.game_found ? status.game_executable : "not found") << "\n"
           << "Proxy artifact: " << (status.proxy_available ? proxy_artifact() : "not found") << "\n"
           << "Installed: " << (status.installed ? "yes" : "no") << "\n";
    std::string error;
    if (!write_text(destination, report.str(), error)) { message = error; return false; }
    message = "Diagnostics exported to " + destination;
    return true;
}
