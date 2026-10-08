// Exercise discovery without touching the user's bottle or launching games.
#include "../bridge/macos/crossover_installer.mm"
#include <iostream>
#include <stdexcept>

namespace {
void check(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}
void executable(const fs::path& path, bool input = false) {
    fs::create_directories(path.parent_path());
    std::string bytes(256, '\0');
    bytes[0] = 'M'; bytes[1] = 'Z'; bytes[0x3c] = 64;
    bytes[64] = 'P'; bytes[65] = 'E'; bytes[68] = '\x64'; bytes[69] = '\x86';
    if (input) bytes += "dinput8.dll";
    std::ofstream stream(path, std::ios::binary);
    stream << bytes;
}
}

int main() {
    @autoreleasepool {
        const auto root = fs::path(NSTemporaryDirectory().UTF8String) /
            ("cross920-profiles-" + std::string(NSUUID.UUID.UUIDString.UTF8String));
        try {
            const auto acc = root / "Assetto Corsa Competizione";
            executable(acc / "Assetto Corsa Competizione/ACC Launcher.exe");
            executable(acc / "Assetto Corsa Competizione/acc.exe");
            const auto shipping = acc / "Assetto Corsa Competizione/AC2/Binaries/Win64/AC2-Win64-Shipping.exe";
            executable(shipping, true);
            check(preferred_game_executable(acc).filename() == "ACC Launcher.exe", "ACC launcher preference");
            check(proxy_executable_for(acc, preferred_game_executable(acc)) == shipping, "ACC input process");
            const auto ams = root / "Automobilista 2";
            executable(ams / "AMS2.exe", true); executable(ams / "AMS2AVX.exe", true);
            check(preferred_game_executable(ams).filename() == "AMS2.exe", "AMS2 launcher preference");
            check(proxy_executable_for(ams, preferred_game_executable(ams)) == ams / "AMS2.exe",
                  "AMS2 works without a Steam manifest");
            check(input_executable_names(ams / "AMS2.exe").size() == 2, "Both AMS2 overrides");
            const auto pc = root / "Project CARS 2";
            executable(pc / "pCARS2.exe", true); executable(pc / "pCARS2AVX.exe", true);
            check(preferred_game_executable(pc).filename() == "pCARS2AVX.exe", "PC2 launcher preference");
            check(input_executable_names(pc / "pCARS2AVX.exe").size() == 2, "Both PC2 overrides");
            const auto ac = root / "assettocorsa";
            executable(ac / "AssettoCorsa.exe");
            check(preferred_game_executable(ac).filename() == "AssettoCorsa.exe", "AC launcher preference");
            check(!fs::exists(proxy_executable_for(ac, preferred_game_executable(ac))),
                  "Missing AC simulator is not claimed supported");
            executable(ac / "acs.exe", true);
            check(proxy_executable_for(ac, preferred_game_executable(ac)) == ac / "acs.exe", "AC simulator target");
            const auto bottle = root / "Windows 11";
            check(wine_path_for(bottle, bottle / "drive_c/Program Files (x86)/game.exe") ==
                  "C:/Program Files (x86)/game.exe", "Wine paths preserve spaces");
            check(wine_path_for(bottle, root / "external/game.exe").rfind("Z:/", 0) == 0, "External Wine path");
            const auto controls = root / "controls.json";
            const std::string original = R"({"commandDevices":[{"instanceGuid":"{89C92001-7F1B-4E75-9C18-460DC2629200}","raceCommandButtonList":[{"buttonIndex":8}],"raceCommandAxisList":[]},{"instanceGuid":"unrelated","raceCommandAxisList":[]}],"otherSetting":42})";
            std::ofstream(controls) << original;
            std::string error;
            check(repair_acc_axes(controls, error), "ACC axis repair");
            check(read_text(controls.string() + ".cross920-backup") == original, "ACC backup preserved");
            const auto repaired = read_text(controls);
            check(repaired.find("Gas") != std::string::npos && repaired.find("buttonIndex") != std::string::npos &&
                  repaired.find("unrelated") != std::string::npos && repaired.find("otherSetting") != std::string::npos,
                  "ACC repair preserves other controls");
            check(repair_acc_axes(controls, error) && read_text(controls) == repaired, "ACC repair idempotence");
            check(read_text(controls.string() + ".cross920-backup") == original, "Original backup not replaced");
            fs::remove_all(root);
            std::cout << "Game profile tests passed\n";
            return 0;
        } catch (const std::exception& error) {
            fs::remove_all(root);
            std::cerr << error.what() << '\n';
            return 1;
        }
    }
}
