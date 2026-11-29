#pragma once
#include <Geode/Geode.hpp>
#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>
#include "Gdr.hpp"

namespace automacro {
    using namespace geode::prelude;
    namespace fs = std::filesystem;

    constexpr char const* ECLIPSE_ID = "eclipse.eclipse-menu";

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

    inline std::string settingStr(char const* id) {
        auto mod = Mod::get();
        if (!mod || !mod->hasSetting(id)) return {};
        return mod->getSettingValue<std::string>(id);
    }

    inline std::string toLower(std::string s) {
        std::transform(s.begin(), s.end(), s.begin(),
            [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return s;
    }

    inline fs::path modSaveDir(Mod* mod) {
        return fs::path(geode::utils::string::pathToString(mod->getSaveDir()));
    }

    inline fs::path modMacroStoreDir() {
        auto dir = modSaveDir(Mod::get()) / "macros";
        std::error_code ec;
        fs::create_directories(dir, ec);
        return dir;
    }

    // Write failures to <mod save dir>/errors.log instead of showing gameplay notifications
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

    inline std::vector<fs::path> macroDirs() {
        std::vector<fs::path> dirs;
        addDir(dirs, modMacroStoreDir());

        auto extra = settingStr("extra-folder");
        if (!extra.empty()) addDir(dirs, fs::path(extra));

        auto mods = modSaveDir(Mod::get()).parent_path();
        auto geodeDir = mods.parent_path();
        if (auto m = Loader::get()->getLoadedMod(ECLIPSE_ID)) addDir(dirs, modSaveDir(m));
        addDir(dirs, mods / ECLIPSE_ID);
        addDir(dirs, geodeDir / "config" / ECLIPSE_ID);
        return dirs;
    }

    inline void collectFiles(fs::path const& dir, std::vector<fs::path>& out, int depth) {
        std::error_code ec;
        for (auto const& e : fs::directory_iterator(dir, fs::directory_options::skip_permission_denied, ec)) {
            std::error_code e2;
            if (e.is_directory(e2)) {
                if (depth > 0) collectFiles(e.path(), out, depth - 1);
            } else if (e.is_regular_file(e2) && isMacroFile(e.path())) {
                out.push_back(e.path());
            }
        }
    }

    struct Meta {
        bool scanned = false;
        bool valid = false;
        fs::file_time_type mtime{};
        int64_t levelId = 0;
        std::string levelName;
        int parseCode = -1;
    };

    inline std::map<std::string, Meta>& cache() {
        static std::map<std::string, Meta> c;
        return c;
    }

    inline std::optional<fs::path> findMacroFile(GJGameLevel* level) {
        int64_t id = level->m_levelID.value();
        std::string name = toLower(level->m_levelName);
        auto dirs = macroDirs();
        if (dirs.empty()) {
            logErrorFile("findMacro: no macro directories available for level id=" + std::to_string(id));
            return std::nullopt;
        }

        std::vector<fs::path> files;
        for (auto const& d : dirs) collectFiles(d, files, 3);
        if (files.empty()) {
            logErrorFile("findMacro: 0 macro files found for level id=" + std::to_string(id));
            return std::nullopt;
        }

        std::set<std::string> seen;
        std::optional<fs::path> best;
        fs::file_time_type bestTime{};

        for (auto const& f : files) {
            std::string key = f.string();
            if (!seen.insert(key).second) continue;

            std::error_code ec;
            auto t = fs::last_write_time(f, ec);
            if (ec) continue;

            auto& meta = cache()[key];
            if (!meta.scanned || meta.mtime != t) {
                meta = Meta{};
                meta.scanned = true;
                meta.mtime = t;
                std::string data;
                gdr::Replay r;
                if (!readFile(f, data)) {
                    meta.parseCode = 3;
                } else {
                    auto res = gdr::parse(data, r);
                    meta.parseCode = static_cast<int>(res);
                    if (res == gdr::ParseResult::Ok) {
                        meta.valid = true;
                        meta.levelId = r.levelId;
                        meta.levelName = r.levelName;
                    }
                }
            }

            if (!meta.valid) continue;

            bool match = (id > 0 && meta.levelId == id) ||
                         (!meta.levelName.empty() && toLower(meta.levelName) == name &&
                          (meta.levelId == 0 || id == 0));
            if (!match) continue;

            if (!best || t > bestTime) {
                best = f;
                bestTime = t;
            }
        }

        if (!best) {
            logErrorFile("findMacro: no matching macro for level id=" + std::to_string(id) +
                         " name=" + level->m_levelName);
            return std::nullopt;
        }
        return best;
    }

    inline bool loadMacroFile(fs::path const& path, gdr::Replay& out) {
        std::string data;
        if (!readFile(path, data)) {
            logErrorFile("loadMacro: failed to read file " + path.string());
            return false;
        }
        auto res = gdr::parse(data, out);
        if (res != gdr::ParseResult::Ok || out.inputs.empty()) {
            logErrorFile("loadMacro: invalid/unsupported macro data in " + path.string());
            return false;
        }
        return true;
    }

    // Step-by-step silent pipeline:
    // 1) Detect level -> 2) Find macro -> 3) Load macro -> 4) Playback macro
    inline void runAutoPipeline(GJGameLevel* level) {
        auto& s = state();
        s = State{};
        if (!level) {
            logErrorFile("pipeline: level pointer is null");
            return;
        }

        // Step 1: Detect level
        if (!settingBool("auto-detect-level", true)) return;
        s.levelId = level->m_levelID.value();
        s.levelName = level->m_levelName;
        s.levelDetected = true;

        // Step 2: Find macro
        if (!settingBool("auto-find-macro", true)) return;
        auto found = findMacroFile(level);
        if (!found) return;
        s.macroFound = true;

        // Step 3: Load macro silently
        if (!settingBool("auto-load-macro", true)) return;
        gdr::Replay replay;
        if (!loadMacroFile(*found, replay)) return;
        s.inputs = std::move(replay.inputs);
        s.loadedFile = found->filename().string();
        s.cursor = 0;
        s.currentFrame = 0;
        s.macroLoaded = true;

        // Step 4: Playback macro automatically
        if (settingBool("auto-playback", true)) {
            s.playing = true;
        }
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
