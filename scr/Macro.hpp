#pragma once
#include <Geode/Geode.hpp>
#include <algorithm>
#include <array>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <set>
#include <string>
#include <vector>
#include "Gdr.hpp"

namespace automacro {
    using namespace geode::prelude;
    namespace fs = std::filesystem;

    struct MacroEntry {
        fs::path path;
        std::string fileName;
        int64_t levelId = 0;
        std::string levelName;
        size_t inputCount = 0;
        bool valid = false;
    };

    struct State {
        int64_t levelId = 0;
        std::string levelName;
        std::string loadedFile;
        std::vector<Input> inputs;
        size_t cursor = 0;
        int currentFrame = 0;
        bool levelDetected = false;
        bool macroFound = false;
        bool macroLoaded = false;
        bool playing = false;
        bool gameplayActive = false;
        std::array<std::array<bool, 4>, 2> held{};
    };

    inline State& state() {
        static State s;
        return s;
    }

    inline bool settingBool(char const* id, bool defVal = true) {
        auto mod = Mod::get();
        if (!mod || !mod->hasSetting(id)) return defVal;
        return mod->getSettingValue<bool>(id);
    }

    inline std::string toLower(std::string s) {
        std::transform(s.begin(), s.end(), s.begin(),
            [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return s;
    }

    inline std::string normalizeKey(std::string s) {
        std::string out;
        out.reserve(s.size());
        for (unsigned char c : s) {
            if (std::isalnum(c)) out.push_back(static_cast<char>(std::tolower(c)));
        }
        return out;
    }

    inline fs::path modSaveDir(Mod* mod) {
        return fs::path(geode::utils::string::pathToString(mod->getSaveDir()));
    }

    inline fs::path dedicatedMacroDir() {
        auto dir = modSaveDir(Mod::get()) / "macros";
        std::error_code ec;
        fs::create_directories(dir, ec);
        return dir;
    }

    inline void logErrorFile(std::string const& msg, bool reset = false) {
        std::error_code ec;
        auto dir = modSaveDir(Mod::get());
        fs::create_directories(dir, ec);
        std::ofstream f(dir / "errors.log", reset ? std::ios::trunc : std::ios::app);
        if (f) f << msg << "\n";
    }

    inline bool readFile(fs::path const& p, std::string& out) {
        std::error_code ec;
        auto sz = fs::file_size(p, ec);
        if (ec || sz > 64ull * 1024 * 1024) return false;
        std::ifstream f(p, std::ios::binary);
        if (!f) return false;
        out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
        return true;
    }

    inline bool isMacroFile(fs::path const& p) {
        auto n = toLower(p.filename().string());
        auto ends = [&](std::string const& suf) {
            return n.size() >= suf.size() && n.compare(n.size() - suf.size(), suf.size(), suf) == 0;
        };
        return ends(".gdr2") || ends(".gdr") || ends(".gdr.json");
    }

    inline void addDir(std::vector<fs::path>& dirs, fs::path const& d) {
        std::error_code ec;
        if (d.empty() || !fs::is_directory(d, ec)) return;
        if (std::find(dirs.begin(), dirs.end(), d) == dirs.end()) dirs.push_back(d);
    }

    // Scans mod macros/, game/geode replay folders, and iOS Files/Documents folders
    inline std::vector<fs::path> macroSearchDirs() {
        std::vector<fs::path> dirs;
        addDir(dirs, dedicatedMacroDir());

        auto saveDir = modSaveDir(Mod::get());
        auto modsDir = saveDir.parent_path();     // .../geode/mods
        auto geodeDir = modsDir.parent_path();    // .../geode
        auto gameDir = geodeDir.parent_path();    // .../Documents or app data root

        addDir(dirs, geodeDir / "replays");
        addDir(dirs, geodeDir / "macros");
        addDir(dirs, gameDir / "replays");
        addDir(dirs, gameDir / "macros");
        addDir(dirs, gameDir);

        // Also check parent Documents/Library if gameDir is inside Documents
        auto parentDir = gameDir.parent_path();
        if (!parentDir.empty() && parentDir != gameDir) {
            addDir(dirs, parentDir / "Documents");
            addDir(dirs, parentDir / "Documents" / "replays");
            addDir(dirs, parentDir / "Documents" / "macros");
        }
        return dirs;
    }

    inline void collectFiles(fs::path const& dir, std::vector<fs::path>& out, int depth) {
        std::error_code ec;
        if (!fs::is_directory(dir, ec)) return;
        for (auto const& e : fs::directory_iterator(dir, fs::directory_options::skip_permission_denied, ec)) {
            std::error_code e2;
            if (e.is_directory(e2)) {
                if (depth > 0) collectFiles(e.path(), out, depth - 1);
            } else if (e.is_regular_file(e2) && isMacroFile(e.path())) {
                out.push_back(e.path());
            }
        }
    }

    inline std::vector<MacroEntry> listSavedMacros() {
        std::vector<MacroEntry> result;
        std::vector<fs::path> files;
        for (auto const& d : macroSearchDirs()) {
            collectFiles(d, files, 3);
        }
        std::set<std::string> seen;

        for (auto const& f : files) {
            std::string key = f.string();
            if (!seen.insert(key).second) continue;

            MacroEntry entry;
            entry.path = f;
            entry.fileName = f.filename().string();

            std::string raw;
            gdr::Replay rep;
            if (readFile(f, raw) && gdr::parse(raw, rep) == gdr::ParseResult::Ok) {
                entry.valid = true;
                entry.levelId = rep.levelId;
                entry.levelName = rep.levelName;
                entry.inputCount = rep.inputs.size();
            }
            result.push_back(std::move(entry));
        }

        std::sort(result.begin(), result.end(), [](MacroEntry const& a, MacroEntry const& b) {
            return toLower(a.fileName) < toLower(b.fileName);
        });
        return result;
    }

    inline bool matchMacroEntry(MacroEntry const& entry, int64_t targetId, std::string const& targetName) {
        if (!entry.valid) return false;
        if (targetId > 0 && entry.levelId == targetId) return true;

        std::string normTarget = normalizeKey(targetName);
        if (!normTarget.empty()) {
            if (!entry.levelName.empty() && normalizeKey(entry.levelName) == normTarget) {
                return true;
            }
            std::string stem = entry.path.stem().string();
            if (toLower(stem).ends_with(".gdr")) {
                stem = stem.substr(0, stem.size() - 4);
            }
            if (!stem.empty() && normalizeKey(stem) == normTarget) {
                return true;
            }
        }

        if (targetId > 0) {
            std::string idStr = std::to_string(targetId);
            if (entry.fileName.find(idStr) != std::string::npos) return true;
        }
        return false;
    }

    inline std::optional<MacroEntry> findMacroForLevel(int64_t targetId, std::string const& targetName) {
        auto entries = listSavedMacros();
        if (entries.empty()) {
            logErrorFile("findMacro: 0 macro files found in mod/game/Files folders for level id=" +
                         std::to_string(targetId) + " name=" + targetName);
            return std::nullopt;
        }

        std::optional<MacroEntry> best;
        fs::file_time_type bestTime{};
        std::error_code ec;

        for (auto const& entry : entries) {
            if (!matchMacroEntry(entry, targetId, targetName)) continue;
            auto t = fs::last_write_time(entry.path, ec);
            if (!best || (!ec && t > bestTime)) {
                best = entry;
                if (!ec) bestTime = t;
            }
        }

        if (!best) {
            logErrorFile("findMacro: no matching macro by ID or name for level id=" +
                         std::to_string(targetId) + " name=" + targetName);
            return std::nullopt;
        }
        return best;
    }

    inline bool loadMacroEntry(MacroEntry const& entry, bool startPlayback) {
        auto& s = state();
        std::string raw;
        gdr::Replay rep;
        if (!readFile(entry.path, raw) || gdr::parse(raw, rep) != gdr::ParseResult::Ok || rep.inputs.empty()) {
            logErrorFile("loadMacro: failed to parse macro file " + entry.path.string());
            return false;
        }
        s.inputs = std::move(rep.inputs);
        s.loadedFile = entry.fileName;
        s.cursor = 0;
        s.currentFrame = 0;
        s.macroFound = true;
        s.macroLoaded = true;
        s.playing = startPlayback;
        return true;
    }

    inline void runAutoPipeline(GJGameLevel* level) {
        auto& s = state();
        bool keepActive = s.gameplayActive;
        s = State{};
        s.gameplayActive = keepActive;

        if (!level) {
            logErrorFile("pipeline: level pointer is null");
            return;
        }
        if (!settingBool("auto-detect-level", true)) return;

        s.levelId = level->m_levelID.value();
        s.levelName = level->m_levelName;
        s.levelDetected = true;

        if (!settingBool("auto-find-macro", true)) return;
        auto found = findMacroForLevel(s.levelId, s.levelName);
        if (!found) return;
        s.macroFound = true;

        if (!settingBool("auto-load-macro", true)) return;
        (void)loadMacroEntry(*found, settingBool("auto-playback", true));
    }

    inline void releaseAll(GJBaseGameLayer* gl) {
        if (!gl) return;
        auto& s = state();
        for (int p = 0; p < 2; ++p) {
            for (int b = 1; b < 4; ++b) {
                if (!s.held[p][b]) continue;
                s.held[p][b] = false;
                gl->handleButton(false, b, p == 0);
            }
        }
    }

    inline void onReset(PlayLayer* pl) {
        auto& s = state();
        releaseAll(pl);
        s.currentFrame = 0;
        s.cursor = 0;
        if (s.macroLoaded && settingBool("auto-playback", true)) {
            s.playing = true;
        }
    }

    inline void onQuit() {
        state() = State{};
    }
}
