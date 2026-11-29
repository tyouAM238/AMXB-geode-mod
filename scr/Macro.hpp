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
        std::vector<Input> inputs;
        size_t cursor = 0;
        bool playing = false;
        bool toastPending = false;
        float toastSeconds = 1.5f;
        std::string toastText;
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

    // Plain-text debug log you can open in the Files app: <this mod's save dir>/debug.txt
    inline void dbg(std::string const& msg, bool reset = false) {
        std::error_code ec;
        auto dir = modSaveDir(Mod::get());
        fs::create_directories(dir, ec);
        std::ofstream f(dir / "debug.txt", reset ? std::ios::trunc : std::ios::app);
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

    // ------------------------------------------------------------------
    // Where to look for Eclipse Menu macros
    // ------------------------------------------------------------------
    inline void addDir(std::vector<fs::path>& dirs, fs::path const& d) {
        std::error_code ec;
        if (d.empty() || !fs::is_directory(d, ec)) return;
        if (std::find(dirs.begin(), dirs.end(), d) == dirs.end()) dirs.push_back(d);
    }

    inline std::vector<fs::path> macroDirs() {
        std::vector<fs::path> dirs;
        auto extra = Mod::get()->getSettingValue<std::string>("extra-folder");
        if (!extra.empty()) addDir(dirs, fs::path(extra));

        auto mods = modSaveDir(Mod::get()).parent_path();   // .../geode/mods
        auto geodeDir = mods.parent_path();                 // .../geode
        if (auto m = Loader::get()->getLoadedMod(ECLIPSE_ID)) addDir(dirs, modSaveDir(m));
        addDir(dirs, mods / ECLIPSE_ID);
        addDir(dirs, geodeDir / "config" / ECLIPSE_ID);
        return dirs;
    }

    // Collect macro files, searching sub-folders too (Eclipse's folder name is not assumed).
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
        size_t inputs = 0;
        int result = -1; // 0 ok, 1 unsupported, 2 invalid, 3 unreadable
    };

    inline std::map<std::string, Meta>& cache() {
        static std::map<std::string, Meta> c;
        return c;
    }

    struct ScanInfo {
        int dirs = 0;
        int files = 0;
        int readable = 0;
    };

    // Finds the newest macro whose stored level ID (or name for local levels) matches.
    inline std::optional<fs::path> findMacro(GJGameLevel* level, gdr::Replay& out, ScanInfo& info) {
        int64_t id = level->m_levelID.value();
        std::string name = toLower(level->m_levelName);

        auto dirs = macroDirs();
        info.dirs = static_cast<int>(dirs.size());
        dbg("scan: level id=" + std::to_string(id) + " name=" + level->m_levelName);
        for (auto const& d : dirs) dbg("  dir " + d.string());

        std::vector<fs::path> files;
        for (auto const& d : dirs) collectFiles(d, files, 3);

        std::set<std::string> seen;
        std::optional<fs::path> best;
        fs::file_time_type bestTime{};

        for (auto const& f : files) {
            std::string key = f.string();
            if (!seen.insert(key).second) continue;
            ++info.files;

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
                    meta.result = 3;
                } else {
                    auto res = gdr::parse(data, r);
                    meta.result = static_cast<int>(res);
                    if (res == gdr::ParseResult::Ok) {
                        meta.valid = true;
                        meta.levelId = r.levelId;
                        meta.levelName = r.levelName;
                        meta.inputs = r.inputs.size();
                    }
                }
            }
            dbg("  file " + key + " | result=" + std::to_string(meta.result) +
                " | levelId=" + std::to_string(meta.levelId) + " | name=" + meta.levelName +
                " | inputs=" + std::to_string(meta.inputs));
            if (!meta.valid) continue;
            ++info.readable;

            bool match = (id > 0 && meta.levelId == id) ||
                         (!meta.levelName.empty() && toLower(meta.levelName) == name &&
                          (meta.levelId == 0 || id == 0));
            if (!match) continue;
            if (!best || t > bestTime) {
                best = f;
                bestTime = t;
            }
        }

        if (!best) return std::nullopt;
        std::string data;
        if (!readFile(*best, data) || gdr::parse(data, out) != gdr::ParseResult::Ok) return std::nullopt;
        return best;
    }

    // ------------------------------------------------------------------
    // Toasts (small, non-blocking; no confirmation needed)
    // ------------------------------------------------------------------
    inline void queueToast(std::string text, float seconds = 1.5f) {
        if (!setting("show-toast")) return;
        auto& s = state();
        s.toastText = std::move(text);
        s.toastSeconds = seconds;
        s.toastPending = true;
    }

    inline void flushToast() {
        auto& s = state();
        if (!s.toastPending) return;
        s.toastPending = false;
        Notification::create(s.toastText, NotificationIcon::Success, s.toastSeconds)->show();
    }

    // ------------------------------------------------------------------
    // Flow: 1) detect level  2) find macro  3) load silently  4) auto-play
    // ------------------------------------------------------------------
    inline void onLevelEnter(GJGameLevel* level) {
        auto& s = state();
        s = State{};
        if (!level) return;

        dbg("onLevelEnter: level id=" + std::to_string(level->m_levelID.value()));
        gdr::Replay replay;
        ScanInfo info;
        auto found = findMacro(level, replay, info);
        dbg(std::string("result: ") + (found ? "FOUND" : "not found") + " dirs=" + std::to_string(info.dirs) +
            " files=" + std::to_string(info.files) + " readable=" + std::to_string(info.readable));
        if (auto path = found) {
            s.inputs = std::move(replay.inputs);
            auto fileName = path->filename().string();
            log::info("Loaded macro {} ({} inputs)", fileName, s.inputs.size());
            if (setting("auto-play")) {
                s.playing = true;
                queueToast("AMECmods: playing " + fileName);
            } else {
                queueToast("AMECmods: loaded " + fileName);
            }
        } else {
            queueToast("AMECmods: no macro for this level (folders " + std::to_string(info.dirs) +
                       ", files " + std::to_string(info.files) +
                       ", readable " + std::to_string(info.readable) + ")", 3.5f);
        }
    }

    inline void releaseAll(GJBaseGameLayer* gl) {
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
        dbg("onReset: playing=" + std::to_string(s.playing) + " inputs=" + std::to_string(s.inputs.size()) +
            " frame=" + std::to_string(pl->m_gameState.m_currentProgress));
        if (s.playing) {
            int frame = pl->m_gameState.m_currentProgress;
            auto it = std::lower_bound(s.inputs.begin(), s.inputs.end(), frame,
                [](Input const& i, int f) { return i.frame < f; });
            s.cursor = static_cast<size_t>(it - s.inputs.begin());
        }
        flushToast();
    }

    inline void onQuit() {
        state() = State{};
    }
}
