#pragma once
#include <Geode/Geode.hpp>
#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <vector>
#include "Gdr.hpp"

namespace automacro {
    using namespace geode::prelude;
    namespace fs = std::filesystem;

    enum class Mode { Idle, Playing, Recording };

    struct State {
        std::vector<Input> inputs;
        size_t cursor = 0;
        Mode mode = Mode::Idle;
        bool injecting = false;
        bool toastPending = false;
        std::string toastText;
        std::string key;
        std::array<std::array<bool, 4>, 2> held{};
    };

    inline State& state() {
        static State s;
        return s;
    }

    inline bool setting(char const* id) {
        return Mod::get()->getSettingValue<bool>(id);
    }

    inline std::string toLower(std::string s) {
        std::transform(s.begin(), s.end(), s.begin(),
            [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return s;
    }

    inline fs::path modSaveDir(Mod* mod) {
        return fs::path(geode::utils::string::pathToString(mod->getSaveDir()));
    }

    inline fs::path macroDir() {
        auto dir = modSaveDir(Mod::get()) / "macros";
        std::error_code ec;
        fs::create_directories(dir, ec);
        return dir;
    }

    // Online levels use their ID; local/editor levels use a sanitized name.
    inline std::string levelKey(GJGameLevel* level) {
        int id = level->m_levelID.value();
        if (id > 0) return std::to_string(id);
        std::string name = level->m_levelName;
        for (auto& c : name) {
            if (!std::isalnum(static_cast<unsigned char>(c))) c = '_';
        }
        return "local_" + name;
    }

    // ------------------------------------------------------------------
    // Native macros: <key>.macro, <key>_*.macro, <key>-*.macro (newest wins)
    // ------------------------------------------------------------------
    inline std::optional<fs::path> findMacro(std::string const& key) {
        std::error_code ec;
        std::optional<fs::path> best;
        fs::file_time_type bestTime{};
        for (auto const& entry : fs::directory_iterator(macroDir(), ec)) {
            std::error_code e2;
            if (!entry.is_regular_file(e2)) continue;
            auto const& p = entry.path();
            if (p.extension() != ".macro") continue;
            auto stem = p.stem().string();
            bool match = stem == key ||
                         stem.rfind(key + "_", 0) == 0 ||
                         stem.rfind(key + "-", 0) == 0;
            if (!match) continue;
            auto t = fs::last_write_time(p, e2);
            if (e2) continue;
            if (!best || t > bestTime) {
                best = p;
                bestTime = t;
            }
        }
        return best;
    }

    // Format:  line 1: "AUTOMACRO1 <levelKey>"   then "<frame> <button> <down 0/1> <player2 0/1>"
    inline bool loadMacro(fs::path const& path, std::vector<Input>& out) {
        std::ifstream f(path);
        if (!f) return false;
        std::string line;
        if (!std::getline(f, line) || line.rfind("AUTOMACRO1", 0) != 0) return false;
        out.clear();
        while (std::getline(f, line)) {
            if (line.empty() || line[0] == '#') continue;
            std::istringstream ss(line);
            Input in{};
            int down = 0, p2 = 0;
            if (!(ss >> in.frame >> in.button >> down >> p2)) continue;
            if (in.frame < 0 || in.button < 0 || in.button > 3) continue;
            in.down = down != 0;
            in.player2 = p2 != 0;
            out.push_back(in);
        }
        std::stable_sort(out.begin(), out.end(),
            [](Input const& a, Input const& b) { return a.frame < b.frame; });
        return !out.empty();
    }

    inline bool saveMacro(fs::path const& path, std::string const& key, std::vector<Input> const& in) {
        std::ofstream f(path, std::ios::trunc);
        if (!f) return false;
        f << "AUTOMACRO1 " << key << "\n";
        for (auto const& i : in) {
            f << i.frame << ' ' << i.button << ' ' << (i.down ? 1 : 0) << ' ' << (i.player2 ? 1 : 0) << "\n";
        }
        return true;
    }

    // ------------------------------------------------------------------
    // xdBot macros (.gdr / .gdr.json), matched by the level ID stored inside the file
    // ------------------------------------------------------------------
    constexpr char const* XDBOT_ID = "zilko.xdbot";

    inline bool xdBotLoaded() {
        return Loader::get()->isModLoaded(XDBOT_ID);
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

    inline bool isGdrFile(fs::path const& p) {
        auto n = toLower(p.filename().string());
        auto ends = [&](std::string const& suf) {
            return n.size() >= suf.size() && n.compare(n.size() - suf.size(), suf.size(), suf) == 0;
        };
        return ends(".gdr") || ends(".gdr.json") || ends(".gdr2");
    }

    // Folders searched for bot macros: user-defined folder, Eclipse Menu and/or xdBot save dirs.
    inline std::vector<fs::path> botDirs() {
        std::vector<fs::path> dirs;
        std::error_code ec;
        auto add = [&](fs::path const& d) {
            if (d.empty() || !fs::is_directory(d, ec)) return;
            if (std::find(dirs.begin(), dirs.end(), d) == dirs.end()) dirs.push_back(d);
        };
        auto addMod = [&](char const* id, bool enabled) {
            if (!enabled) return;
            std::vector<fs::path> bases;
            if (auto m = Loader::get()->getLoadedMod(id)) bases.push_back(modSaveDir(m));
            bases.push_back(modSaveDir(Mod::get()).parent_path() / id);
            for (auto const& b : bases) {
                add(b / "replays");
                add(b / "macros");
                add(b);
            }
        };
        auto extra = Mod::get()->getSettingValue<std::string>("extra-folder");
        if (!extra.empty()) add(fs::path(extra));
        addMod("eclipse.eclipse-menu", setting("use-eclipse"));
        addMod(XDBOT_ID, setting("use-xdbot"));
        return dirs;
    }

    struct XdMeta {
        bool scanned = false;
        bool valid = false;
        fs::file_time_type mtime{};
        int64_t levelId = 0;
        std::string levelName;
    };

    inline std::map<std::string, XdMeta>& xdCache() {
        static std::map<std::string, XdMeta> cache;
        return cache;
    }

    inline std::optional<fs::path> findXdBotMacro(GJGameLevel* level, gdr::Replay& out) {
        int64_t id = level->m_levelID.value();
        std::string name = toLower(level->m_levelName);
        std::optional<fs::path> best;
        fs::file_time_type bestTime{};

        for (auto const& dir : botDirs()) {
            std::error_code ec;
            for (auto const& entry : fs::directory_iterator(dir, ec)) {
                std::error_code e2;
                if (!entry.is_regular_file(e2) || !isGdrFile(entry.path())) continue;
                auto t = fs::last_write_time(entry.path(), e2);
                if (e2) continue;

                auto& meta = xdCache()[entry.path().string()];
                if (!meta.scanned || meta.mtime != t) {
                    meta = XdMeta{};
                    meta.scanned = true;
                    meta.mtime = t;
                    std::string data;
                    gdr::Replay r;
                    if (readFile(entry.path(), data) && gdr::parse(data, r) == gdr::ParseResult::Ok) {
                        meta.valid = true;
                        meta.levelId = r.levelId;
                        meta.levelName = r.levelName;
                    }
                }
                if (!meta.valid) continue;

                bool match = id > 0
                    ? meta.levelId == id
                    : (meta.levelId == 0 && toLower(meta.levelName) == name);
                if (!match) continue;
                if (!best || t > bestTime) {
                    best = entry.path();
                    bestTime = t;
                }
            }
        }

        if (!best) return std::nullopt;
        std::string data;
        if (!readFile(*best, data) || gdr::parse(data, out) != gdr::ParseResult::Ok) return std::nullopt;
        return best;
    }

    // ------------------------------------------------------------------
    // Toasts
    // ------------------------------------------------------------------
    inline void queueToast(std::string text) {
        if (!setting("show-toast")) return;
        auto& s = state();
        s.toastText = std::move(text);
        s.toastPending = true;
    }

    inline void flushToast() {
        auto& s = state();
        if (!s.toastPending) return;
        s.toastPending = false;
        Notification::create(s.toastText, NotificationIcon::Success, 1.5f)->show();
    }

    // ------------------------------------------------------------------
    // Flow: 1) detect level  2) find macro  3) load silently  4) auto-play
    // ------------------------------------------------------------------
    inline void onLevelEnter(GJGameLevel* level) {
        auto& s = state();
        s = State{};
        if (!level) return;
        s.key = levelKey(level);

        std::string source;

        // 1) native macros
        if (auto path = findMacro(s.key)) {
            if (loadMacro(*path, s.inputs)) source = path->filename().string();
        }

        // 2) xdBot macros
        if (source.empty() && (setting("use-eclipse") || setting("use-xdbot"))) {
            gdr::Replay replay;
            if (auto path = findXdBotMacro(level, replay)) {
                s.inputs = std::move(replay.inputs);
                source = "Bot - " + path->filename().string();
                log::info("Bot macro {} ({} inputs, {} fps)", path->string(), s.inputs.size(), replay.framerate);
            }
        }

        if (!source.empty()) {
            if (setting("auto-play")) {
                s.mode = Mode::Playing;
                queueToast("Macro loaded & playing: " + source);
            } else {
                queueToast("Macro loaded: " + source);
            }
            return;
        }

        // No macro: own recorder (off by default; never together with xdBot, which records instead).
        if (setting("auto-record") && !xdBotLoaded() && !Loader::get()->isModLoaded("eclipse.eclipse-menu")) {
            s.mode = Mode::Recording;
            s.inputs.clear();
        }
    }

    inline void releaseAll(GJBaseGameLayer* gl) {
        auto& s = state();
        for (int p = 0; p < 2; ++p) {
            for (int b = 1; b < 4; ++b) {
                if (!s.held[p][b]) continue;
                s.held[p][b] = false;
                s.injecting = true;
                gl->handleButton(false, b, p == 0);
                s.injecting = false;
            }
        }
    }

    inline void onReset(PlayLayer* pl) {
        auto& s = state();
        releaseAll(pl);
        int frame = pl->m_gameState.m_currentProgress;
        if (s.mode == Mode::Playing) {
            auto it = std::lower_bound(s.inputs.begin(), s.inputs.end(), frame,
                [](Input const& i, int f) { return i.frame < f; });
            s.cursor = static_cast<size_t>(it - s.inputs.begin());
        } else if (s.mode == Mode::Recording) {
            if (pl->m_isPracticeMode || pl->m_isTestMode) {
                s.mode = Mode::Idle; // don't record practice runs
            }
            s.inputs.clear();
        }
        flushToast();
    }

    inline void onComplete(PlayLayer* pl) {
        auto& s = state();
        if (s.mode == Mode::Recording && !s.inputs.empty() && !pl->m_isPracticeMode) {
            auto path = macroDir() / (s.key + "_auto.macro");
            if (saveMacro(path, s.key, s.inputs)) {
                Notification::create("Run saved as macro for this level", NotificationIcon::Success, 1.5f)->show();
            }
        }
        s.mode = Mode::Idle;
    }

    inline void onQuit() {
        state() = State{};
    }
}
