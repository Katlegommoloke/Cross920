#pragma once

#include <string>
#include <vector>

class CrossoverInstaller {
public:
    struct Status {
        bool crossover_found = false;
        bool bottle_found = false;
        bool game_found = false;
        bool proxy_available = false;
        bool installed = false;
        std::string crossover_path;
        std::string bottle_path;
        std::string games_root;
        std::string game_executable;
        std::string detail;
    };

    struct GameInfo {
        std::string name;
        std::string install_directory;
        std::string executable;
        std::string proxy_executable;
        std::string steam_app_id;
        bool cross920_supported = false;
        bool cross920_installed = false;
    };

    Status inspect() const;
    void set_manual_crossover_path(const std::string& path);
    void set_manual_game_executable(const std::string& path);
    std::vector<GameInfo> discover_games() const;
    bool launch_game(const GameInfo& game, std::string& message) const;
    bool run_windows_diagnostic(std::string& message) const;
    bool install_or_repair(std::string& message) const;
    bool install_or_repair_game(const GameInfo& game, std::string& message) const;
    bool uninstall(std::string& message) const;
    bool uninstall_game(const GameInfo& game, std::string& message) const;
    bool export_diagnostics(const std::string& destination, const std::string& runtime_report,
                            std::string& message) const;

private:
    static bool run_registry_import(const Status& status, const std::string& registry_text,
                                    std::string& error);
    std::string manual_crossover_path_;
    std::string manual_game_executable_;
};
