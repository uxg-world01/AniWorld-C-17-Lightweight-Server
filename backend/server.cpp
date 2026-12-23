// AniWorld - Ultra-lightweight C++17 HTTP Backend Server
// Zero external dependencies: POSIX sockets, built-in .env loader, JSON parser/serializer,
// thread-safe in-memory anime catalog, REST API, and static React SPA file server.

#include <arpa/inet.h>
#include <curl/curl.h>
#include <netinet/in.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <csignal>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <mutex>
#include <set>
#include <shared_mutex>
#include <sstream>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace aniworld {

// -----------------------------------------------------------------------------
// String & Utility Helpers
// -----------------------------------------------------------------------------
static std::string trim(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) ++start;
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) --end;
    return s.substr(start, end - start);
}

static std::string to_lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

static std::string strip_quotes(const std::string& s) {
    if (s.size() >= 2 &&
        ((s.front() == '"' && s.back() == '"') || (s.front() == '\'' && s.back() == '\''))) {
        return s.substr(1, s.size() - 2);
    }
    return s;
}

static std::string url_decode(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '+') {
            out.push_back(' ');
        } else if (s[i] == '%' && i + 2 < s.size()) {
            char hex[3] = {s[i + 1], s[i + 2], '\0'};
            char* endp = nullptr;
            long val = std::strtol(hex, &endp, 16);
            if (endp == hex + 2) {
                out.push_back(static_cast<char>(val));
                i += 2;
            } else {
                out.push_back(s[i]);
            }
        } else {
            out.push_back(s[i]);
        }
    }
    return out;
}

static std::string json_escape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (char c : s) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b";  break;
            case '\f': out += "\\f";  break;
            case '\n': out += "\\n";  break;
            case '\r': out += "\\r";  break;
            case '\t': out += "\\t";  break;
            default:
                if (static_cast<unsigned char>(c) < 0x20) {
                    std::ostringstream oss;
                    oss << "\\u" << std::hex << std::setw(4) << std::setfill('0')
                        << static_cast<int>(static_cast<unsigned char>(c));
                    out += oss.str();
                } else {
                    out.push_back(c);
                }
        }
    }
    return out;
}

static std::string current_iso_timestamp() {
    std::time_t now = std::time(nullptr);
    std::tm gmt{};
    gmtime_r(&now, &gmt);
    char buf[32];
    std::strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", &gmt);
    return std::string(buf);
}

static std::string current_weekday() {
    static const char* days[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
    std::time_t now = std::time(nullptr);
    std::tm local_tm{};
    localtime_r(&now, &local_tm);
    return days[local_tm.tm_wday];
}

// -----------------------------------------------------------------------------
// Minimal JSON Value & Parser (RFC 8259 subset sufficient for REST API + store)
// -----------------------------------------------------------------------------
struct JsonValue {
    enum Type { Null, Bool, Number, String, Array, Object };
    Type type = Null;
    bool bool_val = false;
    double num_val = 0.0;
    std::string str_val;
    std::vector<JsonValue> arr_val;
    std::map<std::string, JsonValue> obj_val;

    const JsonValue* get(const std::string& key) const {
        if (type != Object) return nullptr;
        auto it = obj_val.find(key);
        return it == obj_val.end() ? nullptr : &it->second;
    }

    std::string get_str(const std::string& key, const std::string& def = "") const {
        const auto* v = get(key);
        return (v && v->type == String) ? v->str_val : def;
    }

    double get_num(const std::string& key, double def = 0.0) const {
        const auto* v = get(key);
        return (v && v->type == Number) ? v->num_val : def;
    }

    int get_int(const std::string& key, int def = 0) const {
        const auto* v = get(key);
        return (v && v->type == Number) ? static_cast<int>(v->num_val) : def;
    }

    bool get_bool(const std::string& key, bool def = false) const {
        const auto* v = get(key);
        return (v && v->type == Bool) ? v->bool_val : def;
    }

    std::vector<std::string> get_str_array(const std::string& key) const {
        std::vector<std::string> res;
        const auto* v = get(key);
        if (v && v->type == Array) {
            for (const auto& item : v->arr_val) {
                if (item.type == String) res.push_back(item.str_val);
            }
        }
        return res;
    }
};

class JsonParser {
public:
    explicit JsonParser(std::string input) : s_(std::move(input)), pos_(0) {}

    bool parse(JsonValue& out) {
        skip_ws();
        if (!parse_value(out)) return false;
        skip_ws();
        return pos_ == s_.size();
    }

private:
    std::string s_;
    size_t pos_;

    void skip_ws() {
        while (pos_ < s_.size() && std::isspace(static_cast<unsigned char>(s_[pos_]))) ++pos_;
    }

    bool parse_value(JsonValue& out) {
        skip_ws();
        if (pos_ >= s_.size()) return false;
        char c = s_[pos_];
        if (c == '{') return parse_object(out);
        if (c == '[') return parse_array(out);
        if (c == '"') {
            out.type = JsonValue::String;
            return parse_string(out.str_val);
        }
        if (c == 't' && s_.compare(pos_, 4, "true") == 0) {
            out.type = JsonValue::Bool;
            out.bool_val = true;
            pos_ += 4;
            return true;
        }
        if (c == 'f' && s_.compare(pos_, 5, "false") == 0) {
            out.type = JsonValue::Bool;
            out.bool_val = false;
            pos_ += 5;
            return true;
        }
        if (c == 'n' && s_.compare(pos_, 4, "null") == 0) {
            out.type = JsonValue::Null;
            pos_ += 4;
            return true;
        }
        if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) {
            return parse_number(out);
        }
        return false;
    }

    bool parse_string(std::string& out) {
        if (pos_ >= s_.size() || s_[pos_] != '"') return false;
        ++pos_;
        out.clear();
        while (pos_ < s_.size()) {
            char c = s_[pos_++];
            if (c == '"') return true;
            if (c == '\\') {
                if (pos_ >= s_.size()) return false;
                char esc = s_[pos_++];
                switch (esc) {
                    case '"':  out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/':  out.push_back('/'); break;
                    case 'b':  out.push_back('\b'); break;
                    case 'f':  out.push_back('\f'); break;
                    case 'n':  out.push_back('\n'); break;
                    case 'r':  out.push_back('\r'); break;
                    case 't':  out.push_back('\t'); break;
                    case 'u': {
                        if (pos_ + 4 > s_.size()) return false;
                        // Keep simple ASCII/BMP handling
                        char hex[5] = {s_[pos_], s_[pos_ + 1], s_[pos_ + 2], s_[pos_ + 3], '\0'};
                        pos_ += 4;
                        unsigned long cp = std::strtoul(hex, nullptr, 16);
                        if (cp <= 0x7F) {
                            out.push_back(static_cast<char>(cp));
                        } else if (cp <= 0x7FF) {
                            out.push_back(static_cast<char>(0xC0 | ((cp >> 6) & 0x1F)));
                            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
                        } else {
                            out.push_back(static_cast<char>(0xE0 | ((cp >> 12) & 0x0F)));
                            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
                            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
                        }
                        break;
                    }
                    default: return false;
                }
            } else {
                out.push_back(c);
            }
        }
        return false;
    }

    bool parse_number(JsonValue& out) {
        size_t start = pos_;
        if (s_[pos_] == '-') ++pos_;
        while (pos_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[pos_]))) ++pos_;
        if (pos_ < s_.size() && s_[pos_] == '.') {
            ++pos_;
            while (pos_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[pos_]))) ++pos_;
        }
        if (pos_ < s_.size() && (s_[pos_] == 'e' || s_[pos_] == 'E')) {
            ++pos_;
            if (pos_ < s_.size() && (s_[pos_] == '+' || s_[pos_] == '-')) ++pos_;
            while (pos_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[pos_]))) ++pos_;
        }
        try {
            out.type = JsonValue::Number;
            out.num_val = std::stod(s_.substr(start, pos_ - start));
            return true;
        } catch (...) {
            return false;
        }
    }

    bool parse_array(JsonValue& out) {
        ++pos_; // skip '['
        out.type = JsonValue::Array;
        skip_ws();
        if (pos_ < s_.size() && s_[pos_] == ']') {
            ++pos_;
            return true;
        }
        while (pos_ < s_.size()) {
            JsonValue elem;
            if (!parse_value(elem)) return false;
            out.arr_val.push_back(std::move(elem));
            skip_ws();
            if (pos_ < s_.size() && s_[pos_] == ',') {
                ++pos_;
                continue;
            }
            if (pos_ < s_.size() && s_[pos_] == ']') {
                ++pos_;
                return true;
            }
            return false;
        }
        return false;
    }

    bool parse_object(JsonValue& out) {
        ++pos_; // skip '{'
        out.type = JsonValue::Object;
        skip_ws();
        if (pos_ < s_.size() && s_[pos_] == '}') {
            ++pos_;
            return true;
        }
        while (pos_ < s_.size()) {
            skip_ws();
            std::string key;
            if (!parse_string(key)) return false;
            skip_ws();
            if (pos_ >= s_.size() || s_[pos_] != ':') return false;
            ++pos_;
            JsonValue val;
            if (!parse_value(val)) return false;
            out.obj_val[std::move(key)] = std::move(val);
            skip_ws();
            if (pos_ < s_.size() && s_[pos_] == ',') {
                ++pos_;
                continue;
            }
            if (pos_ < s_.size() && s_[pos_] == '}') {
                ++pos_;
                return true;
            }
            return false;
        }
        return false;
    }
};

// -----------------------------------------------------------------------------
// Environment Config (.env loader)
// -----------------------------------------------------------------------------
struct Config {
    std::string site_name = "AniWorld";
    std::string host = "0.0.0.0";
    int port = 8080;
    std::string static_dir = "frontend/dist";
    std::string data_file = "backend/data/anime.json";
    std::string admin_api_key = "";
    std::string anime_api_base_url = "https://graphql.anilist.co";
    std::string gemini_api_key = "";
    std::string gemini_model = "gemini-helium";
    std::string cors_origin = "*";
    std::string log_level = "info";
};

static Config load_env_config(const std::string& path = ".env") {
    Config cfg;
    std::unordered_map<std::string, std::string> env;

    std::ifstream file(path);
    if (file.is_open()) {
        std::string line;
        while (std::getline(file, line)) {
            line = trim(line);
            if (line.empty() || line[0] == '#') continue;
            size_t eq = line.find('=');
            if (eq == std::string::npos) continue;
            std::string key = trim(line.substr(0, eq));
            std::string val = strip_quotes(trim(line.substr(eq + 1)));
            env[key] = val;
        }
    }

    auto get = [&](const std::string& key, const std::string& def) -> std::string {
        auto it = env.find(key);
        if (it != env.end() && !it->second.empty()) return it->second;
        const char* sys = std::getenv(key.c_str());
        if (sys && sys[0] != '\0') return std::string(sys);
        return def;
    };

    cfg.site_name = get("SITE_NAME", cfg.site_name);
    cfg.host = get("SERVER_HOST", cfg.host);
    try {
        cfg.port = std::stoi(get("SERVER_PORT", std::to_string(cfg.port)));
    } catch (...) {
        cfg.port = 8080;
    }
    cfg.static_dir = get("STATIC_DIR", cfg.static_dir);
    cfg.data_file = get("DATA_FILE", cfg.data_file);
    cfg.admin_api_key = get("ADMIN_API_KEY", "");
    cfg.anime_api_base_url = get("ANIME_API_BASE_URL", cfg.anime_api_base_url);
    cfg.gemini_api_key = get("GEMINI_API_KEY", "");
    cfg.gemini_model = get("GEMINI_MODEL", "gemini-helium");
    cfg.cors_origin = get("CORS_ORIGIN", "*");
    cfg.log_level = get("LOG_LEVEL", "info");
    return cfg;
}

// -----------------------------------------------------------------------------
// Anime Data Model
// -----------------------------------------------------------------------------
struct AnimeItem {
    std::string id;
    std::string title;
    std::string japaneseTitle;
    std::string type;          // series | movie
    std::string status;        // ongoing | completed | upcoming
    int episodes = 0;
    int releasedEpisodes = 0;
    std::string duration;
    double rating = 0.0;
    std::string releaseDate;
    std::string releaseDay;    // Monday..Sunday
    std::string releaseTime;
    bool updatedToday = false;
    bool hasSub = true;
    bool hasDub = false;
    std::vector<std::string> subLanguages;
    std::vector<std::string> dubLanguages;
    std::vector<std::string> genres;
    std::string studio;
    std::string season;
    int year = 2026;
    std::string rank = "A";
    std::string synopsis;
    std::string image;
    std::string banner;

    static AnimeItem from_json(const JsonValue& j) {
        AnimeItem a;
        a.id = j.get_str("id");
        a.title = j.get_str("title");
        a.japaneseTitle = j.get_str("japaneseTitle");
        a.type = to_lower(j.get_str("type", "series"));
        a.status = to_lower(j.get_str("status", "ongoing"));
        a.episodes = j.get_int("episodes", 0);
        a.releasedEpisodes = j.get_int("releasedEpisodes", 0);
        a.duration = j.get_str("duration", "24 min");
        a.rating = j.get_num("rating", 0.0);
        a.releaseDate = j.get_str("releaseDate");
        a.releaseDay = j.get_str("releaseDay", "Saturday");
        a.releaseTime = j.get_str("releaseTime", "23:00 JST");
        a.updatedToday = j.get_bool("updatedToday", false);
        a.hasSub = j.get_bool("hasSub", true);
        a.hasDub = j.get_bool("hasDub", false);
        a.subLanguages = j.get_str_array("subLanguages");
        a.dubLanguages = j.get_str_array("dubLanguages");
        a.genres = j.get_str_array("genres");
        a.studio = j.get_str("studio", "TBA");
        a.season = j.get_str("season", "Winter");
        a.year = j.get_int("year", 2026);
        a.rank = j.get_str("rank", "A");
        a.synopsis = j.get_str("synopsis");
        a.image = j.get_str("image", "/images/jinwoo-portrait.png");
        a.banner = j.get_str("banner", "/images/hero-jinwoo-aura.png");
        return a;
    }

    static std::string serialize_str_array(const std::vector<std::string>& arr) {
        std::ostringstream oss;
        oss << "[";
        for (size_t i = 0; i < arr.size(); ++i) {
            if (i > 0) oss << ",";
            oss << "\"" << json_escape(arr[i]) << "\"";
        }
        oss << "]";
        return oss.str();
    }

    std::string to_json(bool pretty = false) const {
        std::string nl = pretty ? "\n" : "";
        std::string ind = pretty ? "  " : "";
        std::string sp = pretty ? " " : "";
        std::ostringstream oss;
        oss << "{" << nl;
        oss << ind << "\"id\":" << sp << "\"" << json_escape(id) << "\"," << nl;
        oss << ind << "\"title\":" << sp << "\"" << json_escape(title) << "\"," << nl;
        oss << ind << "\"japaneseTitle\":" << sp << "\"" << json_escape(japaneseTitle) << "\"," << nl;
        oss << ind << "\"type\":" << sp << "\"" << json_escape(type) << "\"," << nl;
        oss << ind << "\"status\":" << sp << "\"" << json_escape(status) << "\"," << nl;
        oss << ind << "\"episodes\":" << sp << episodes << "," << nl;
        oss << ind << "\"releasedEpisodes\":" << sp << releasedEpisodes << "," << nl;
        oss << ind << "\"duration\":" << sp << "\"" << json_escape(duration) << "\"," << nl;
        oss << ind << "\"rating\":" << sp << std::fixed << std::setprecision(1) << rating << "," << nl;
        oss << ind << "\"releaseDate\":" << sp << "\"" << json_escape(releaseDate) << "\"," << nl;
        oss << ind << "\"releaseDay\":" << sp << "\"" << json_escape(releaseDay) << "\"," << nl;
        oss << ind << "\"releaseTime\":" << sp << "\"" << json_escape(releaseTime) << "\"," << nl;
        oss << ind << "\"updatedToday\":" << sp << (updatedToday ? "true" : "false") << "," << nl;
        oss << ind << "\"hasSub\":" << sp << (hasSub ? "true" : "false") << "," << nl;
        oss << ind << "\"hasDub\":" << sp << (hasDub ? "true" : "false") << "," << nl;
        oss << ind << "\"subLanguages\":" << sp << serialize_str_array(subLanguages) << "," << nl;
        oss << ind << "\"dubLanguages\":" << sp << serialize_str_array(dubLanguages) << "," << nl;
        oss << ind << "\"genres\":" << sp << serialize_str_array(genres) << "," << nl;
        oss << ind << "\"studio\":" << sp << "\"" << json_escape(studio) << "\"," << nl;
        oss << ind << "\"season\":" << sp << "\"" << json_escape(season) << "\"," << nl;
        oss << ind << "\"year\":" << sp << year << "," << nl;
        oss << ind << "\"rank\":" << sp << "\"" << json_escape(rank) << "\"," << nl;
        oss << ind << "\"synopsis\":" << sp << "\"" << json_escape(synopsis) << "\"," << nl;
        oss << ind << "\"image\":" << sp << "\"" << json_escape(image) << "\"," << nl;
        oss << ind << "\"banner\":" << sp << "\"" << json_escape(banner) << "\"" << nl;
        oss << "}";
        return oss.str();
    }
};

// -----------------------------------------------------------------------------
// Thread-safe Anime Store
// -----------------------------------------------------------------------------
class AnimeStore {
public:
    explicit AnimeStore(const std::string& path) : data_file_(path), last_updated_(current_iso_timestamp()) {}

    bool load() {
        std::ifstream f(data_file_);
        if (!f.is_open()) return false;
        std::ostringstream oss;
        oss << f.rdbuf();
        JsonValue root;
        JsonParser parser(oss.str());
        if (!parser.parse(root) || root.type != JsonValue::Array) return false;

        std::unique_lock<std::shared_mutex> lock(mu_);
        items_.clear();
        for (const auto& entry : root.arr_val) {
            if (entry.type == JsonValue::Object) {
                auto item = AnimeItem::from_json(entry);
                if (!item.id.empty() && !item.title.empty()) {
                    items_.push_back(std::move(item));
                }
            }
        }
        last_updated_ = current_iso_timestamp();
        return true;
    }

    bool save_locked() {
        std::string tmp_path = data_file_ + ".tmp";
        std::ofstream f(tmp_path, std::ios::trunc);
        if (!f.is_open()) return false;
        f << "[\n";
        for (size_t i = 0; i < items_.size(); ++i) {
            f << items_[i].to_json(true);
            if (i + 1 < items_.size()) f << ",";
            f << "\n";
        }
        f << "]\n";
        f.close();
        if (std::rename(tmp_path.c_str(), data_file_.c_str()) != 0) return false;
        last_updated_ = current_iso_timestamp();
        return true;
    }

    std::vector<AnimeItem> list_filtered(const std::unordered_map<std::string, std::string>& q) const {
        std::shared_lock<std::shared_mutex> lock(mu_);
        std::string status = to_lower(get_opt(q, "status"));
        std::string type = to_lower(get_opt(q, "type"));
        std::string audio = to_lower(get_opt(q, "audio"));
        std::string lang = to_lower(get_opt(q, "lang"));
        std::string day = to_lower(get_opt(q, "day"));
        std::string genre = to_lower(get_opt(q, "genre"));
        std::string search = to_lower(get_opt(q, "q"));
        std::string today_only = to_lower(get_opt(q, "today"));
        std::string sort_by = to_lower(get_opt(q, "sort"));

        std::vector<AnimeItem> out;
        for (const auto& a : items_) {
            if (!status.empty() && status != "all" && to_lower(a.status) != status) continue;
            if (!type.empty() && type != "all" && to_lower(a.type) != type) continue;
            if (!day.empty() && day != "all" && to_lower(a.releaseDay) != day) continue;
            if (today_only == "true" || today_only == "1") {
                if (!a.updatedToday) continue;
            }
            if (audio == "sub" && !a.hasSub) continue;
            if (audio == "dub" && !a.hasDub) continue;
            if (audio == "both" && !(a.hasSub && a.hasDub)) continue;

            if (!lang.empty() && lang != "all") {
                bool found = false;
                for (const auto& l : a.subLanguages) if (to_lower(l) == lang) found = true;
                for (const auto& l : a.dubLanguages) if (to_lower(l) == lang) found = true;
                if (!found) continue;
            }

            if (!genre.empty() && genre != "all") {
                bool found = false;
                for (const auto& g : a.genres) if (to_lower(g) == genre) found = true;
                if (!found) continue;
            }

            if (!search.empty()) {
                bool match = false;
                if (to_lower(a.title).find(search) != std::string::npos) match = true;
                else if (to_lower(a.japaneseTitle).find(search) != std::string::npos) match = true;
                else if (to_lower(a.studio).find(search) != std::string::npos) match = true;
                else if (to_lower(a.synopsis).find(search) != std::string::npos) match = true;
                else {
                    for (const auto& g : a.genres) {
                        if (to_lower(g).find(search) != std::string::npos) { match = true; break; }
                    }
                }
                if (!match) continue;
            }

            out.push_back(a);
        }

        if (sort_by == "rating") {
            std::sort(out.begin(), out.end(), [](const AnimeItem& x, const AnimeItem& y) {
                return x.rating > y.rating;
            });
        } else if (sort_by == "title") {
            std::sort(out.begin(), out.end(), [](const AnimeItem& x, const AnimeItem& y) {
                return to_lower(x.title) < to_lower(y.title);
            });
        } else if (sort_by == "latest") {
            std::sort(out.begin(), out.end(), [](const AnimeItem& x, const AnimeItem& y) {
                if (x.updatedToday != y.updatedToday) return x.updatedToday > y.updatedToday;
                return x.releaseDate > y.releaseDate;
            });
        }

        return out;
    }

    bool find_by_id(const std::string& id, AnimeItem& out) const {
        std::shared_lock<std::shared_mutex> lock(mu_);
        for (const auto& a : items_) {
            if (a.id == id) {
                out = a;
                return true;
            }
        }
        return false;
    }

    bool add_item(const AnimeItem& item, std::string& err) {
        std::unique_lock<std::shared_mutex> lock(mu_);
        for (const auto& existing : items_) {
            if (existing.id == item.id) {
                err = "Anime ID already exists";
                return false;
            }
        }
        items_.insert(items_.begin(), item);
        if (!save_locked()) {
            items_.erase(items_.begin());
            err = "Failed to persist catalog";
            return false;
        }
        return true;
    }

    bool update_item(const std::string& id, const AnimeItem& updated, std::string& err) {
        std::unique_lock<std::shared_mutex> lock(mu_);
        for (auto& existing : items_) {
            if (existing.id == id) {
                AnimeItem prev = existing;
                existing = updated;
                existing.id = id;
                if (!save_locked()) {
                    existing = prev;
                    err = "Failed to persist catalog";
                    return false;
                }
                return true;
            }
        }
        err = "Anime not found";
        return false;
    }

    bool delete_item(const std::string& id, std::string& err) {
        std::unique_lock<std::shared_mutex> lock(mu_);
        for (auto it = items_.begin(); it != items_.end(); ++it) {
            if (it->id == id) {
                AnimeItem prev = *it;
                size_t idx = static_cast<size_t>(std::distance(items_.begin(), it));
                items_.erase(it);
                if (!save_locked()) {
                    items_.insert(items_.begin() + static_cast<long>(idx), prev);
                    err = "Failed to persist catalog";
                    return false;
                }
                return true;
            }
        }
        err = "Anime not found";
        return false;
    }

    bool replace_all(const std::vector<AnimeItem>& new_items) {
        if (new_items.empty()) return false;
        std::unique_lock<std::shared_mutex> lock(mu_);
        auto prev = items_;
        items_ = new_items;
        if (!save_locked()) {
            items_ = std::move(prev);
            return false;
        }
        return true;
    }

    std::string build_catalog_context(size_t max_items = 64) const {
        std::shared_lock<std::shared_mutex> lock(mu_);
        std::ostringstream oss;
        size_t count = std::min(max_items, items_.size());
        oss << "AniWorld live catalog (" << items_.size() << " titles, today is " << current_weekday() << "):\n";
        for (size_t i = 0; i < count; ++i) {
            const auto& a = items_[i];
            oss << "- " << a.title << " [" << a.status << ", " << a.type
                << ", " << a.rank << "-Rank, score " << std::fixed << std::setprecision(1) << a.rating
                << ", eps " << a.releasedEpisodes << "/" << a.episodes;
            if (a.updatedToday) oss << ", AIRING TODAY";
            oss << ", day=" << a.releaseDay << " " << a.releaseTime;
            oss << ", sub=" << (a.hasSub ? "yes" : "no") << ", dub=" << (a.hasDub ? "yes" : "no");
            if (!a.dubLanguages.empty()) {
                oss << ", dubLangs=";
                for (size_t j = 0; j < a.dubLanguages.size(); ++j) {
                    if (j > 0) oss << "/";
                    oss << a.dubLanguages[j];
                }
            }
            if (!a.genres.empty()) {
                oss << ", genres=";
                for (size_t j = 0; j < std::min<size_t>(3, a.genres.size()); ++j) {
                    if (j > 0) oss << "/";
                    oss << a.genres[j];
                }
            }
            oss << "]\n";
        }
        return oss.str();
    }

    std::string build_meta_json(const std::string& site_name, bool ai_enabled = false, const std::string& ai_model = "gemini-helium") const {
        std::shared_lock<std::shared_mutex> lock(mu_);
        int total = static_cast<int>(items_.size());
        int ongoing = 0, completed = 0, upcoming = 0;
        int series = 0, movies = 0;
        int sub_count = 0, dub_count = 0, today_count = 0;
        std::set<std::string> languages;
        std::set<std::string> genres;

        for (const auto& a : items_) {
            if (a.status == "ongoing") ++ongoing;
            else if (a.status == "completed") ++completed;
            else if (a.status == "upcoming") ++upcoming;
            if (a.type == "series") ++series;
            else if (a.type == "movie") ++movies;
            if (a.hasSub) ++sub_count;
            if (a.hasDub) ++dub_count;
            if (a.updatedToday) ++today_count;
            for (const auto& l : a.subLanguages) languages.insert(l);
            for (const auto& l : a.dubLanguages) languages.insert(l);
            for (const auto& g : a.genres) genres.insert(g);
        }

        std::vector<std::string> lang_vec(languages.begin(), languages.end());
        std::vector<std::string> genre_vec(genres.begin(), genres.end());

        std::ostringstream oss;
        oss << "{";
        oss << "\"siteName\":\"" << json_escape(site_name) << "\",";
        oss << "\"engine\":\"AniWorld C++17 Lightweight Server\",";
        oss << "\"aiEnabled\":" << (ai_enabled ? "true" : "false") << ",";
        oss << "\"aiModel\":\"" << json_escape(ai_model) << "\",";
        oss << "\"today\":\"" << current_weekday() << "\",";
        oss << "\"lastUpdated\":\"" << last_updated_ << "\",";
        oss << "\"counts\":{";
        oss << "\"total\":" << total << ",";
        oss << "\"ongoing\":" << ongoing << ",";
        oss << "\"completed\":" << completed << ",";
        oss << "\"upcoming\":" << upcoming << ",";
        oss << "\"series\":" << series << ",";
        oss << "\"movies\":" << movies << ",";
        oss << "\"sub\":" << sub_count << ",";
        oss << "\"dub\":" << dub_count << ",";
        oss << "\"updatedToday\":" << today_count;
        oss << "},";
        oss << "\"languages\":" << AnimeItem::serialize_str_array(lang_vec) << ",";
        oss << "\"genres\":" << AnimeItem::serialize_str_array(genre_vec);
        oss << "}";
        return oss.str();
    }

    std::string build_daily_json() const {
        static const std::vector<std::string> days = {
            "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday"
        };
        std::shared_lock<std::shared_mutex> lock(mu_);
        std::ostringstream oss;
        oss << "{\"today\":\"" << current_weekday() << "\",\"lastUpdated\":\"" << last_updated_ << "\",\"updatedToday\":[";
        bool first = true;
        for (const auto& a : items_) {
            if (!a.updatedToday) continue;
            if (!first) oss << ",";
            oss << a.to_json(false);
            first = false;
        }
        oss << "],\"schedule\":{";
        for (size_t d = 0; d < days.size(); ++d) {
            if (d > 0) oss << ",";
            oss << "\"" << days[d] << "\":[";
            bool df = true;
            for (const auto& a : items_) {
                if (to_lower(a.releaseDay) == to_lower(days[d])) {
                    if (!df) oss << ",";
                    oss << a.to_json(false);
                    df = false;
                }
            }
            oss << "]";
        }
        oss << "}}";
        return oss.str();
    }

private:
    static std::string get_opt(const std::unordered_map<std::string, std::string>& m, const std::string& k) {
        auto it = m.find(k);
        return it == m.end() ? "" : it->second;
    }

    std::string data_file_;
    std::string last_updated_;
    std::vector<AnimeItem> items_;
    mutable std::shared_mutex mu_;
};

// -----------------------------------------------------------------------------
// HTTP Helpers
// -----------------------------------------------------------------------------
struct HttpRequest {
    std::string method;
    std::string raw_target;
    std::string path;
    std::unordered_map<std::string, std::string> query;
    std::unordered_map<std::string, std::string> headers;
    std::string body;
};

static std::string get_mime_type(const std::string& path) {
    size_t dot = path.rfind('.');
    if (dot == std::string::npos) return "application/octet-stream";
    std::string ext = to_lower(path.substr(dot));
    if (ext == ".html") return "text/html; charset=utf-8";
    if (ext == ".js" || ext == ".mjs") return "application/javascript; charset=utf-8";
    if (ext == ".css") return "text/css; charset=utf-8";
    if (ext == ".json") return "application/json; charset=utf-8";
    if (ext == ".png") return "image/png";
    if (ext == ".jpg" || ext == ".jpeg") return "image/jpeg";
    if (ext == ".webp") return "image/webp";
    if (ext == ".svg") return "image/svg+xml";
    if (ext == ".ico") return "image/x-icon";
    if (ext == ".woff2") return "font/woff2";
    if (ext == ".txt") return "text/plain; charset=utf-8";
    return "application/octet-stream";
}

static bool send_all(int fd, const char* data, size_t len) {
    size_t sent = 0;
    while (sent < len) {
        ssize_t n = send(fd, data + sent, len - sent, MSG_NOSIGNAL);
        if (n <= 0) return false;
        sent += static_cast<size_t>(n);
    }
    return true;
}

static void send_response(int fd, int status, const std::string& status_text,
                          const std::string& content_type, const std::string& body,
                          const std::string& cors_origin,
                          const std::string& extra_headers = "") {
    std::ostringstream oss;
    oss << "HTTP/1.1 " << status << " " << status_text << "\r\n"
        << "Content-Type: " << content_type << "\r\n"
        << "Content-Length: " << body.size() << "\r\n"
        << "Access-Control-Allow-Origin: " << cors_origin << "\r\n"
        << "Access-Control-Allow-Methods: GET, POST, PUT, DELETE, OPTIONS\r\n"
        << "Access-Control-Allow-Headers: Content-Type, Authorization, X-API-Key\r\n"
        << "X-Content-Type-Options: nosniff\r\n"
        << "X-Frame-Options: SAMEORIGIN\r\n"
        << "Connection: close\r\n"
        << extra_headers
        << "\r\n";
    std::string header = oss.str();
    send_all(fd, header.data(), header.size());
    if (!body.empty()) {
        send_all(fd, body.data(), body.size());
    }
}

static void send_json(int fd, int status, const std::string& status_text,
                      const std::string& json_body, const Config& cfg) {
    send_response(fd, status, status_text, "application/json; charset=utf-8", json_body, cfg.cors_origin,
                  "Cache-Control: no-store\r\n");
}

static bool is_authorized(const HttpRequest& req, const Config& cfg) {
    if (cfg.admin_api_key.empty()) return false;
    auto it = req.headers.find("x-api-key");
    if (it != req.headers.end() && it->second == cfg.admin_api_key) return true;
    auto auth = req.headers.find("authorization");
    if (auth != req.headers.end()) {
        const std::string& v = auth->second;
        if (v.rfind("Bearer ", 0) == 0 && v.substr(7) == cfg.admin_api_key) return true;
    }
    return false;
}

static bool read_http_request(int fd, HttpRequest& req) {
    std::string raw;
    raw.reserve(4096);
    char buf[4096];
    size_t header_end = std::string::npos;

    while ((header_end = raw.find("\r\n\r\n")) == std::string::npos) {
        if (raw.size() > 65536) return false;
        ssize_t n = recv(fd, buf, sizeof(buf), 0);
        if (n <= 0) return false;
        raw.append(buf, static_cast<size_t>(n));
    }

    std::string header_part = raw.substr(0, header_end);
    std::string body_part = raw.substr(header_end + 4);

    std::istringstream iss(header_part);
    std::string request_line;
    if (!std::getline(iss, request_line)) return false;
    if (!request_line.empty() && request_line.back() == '\r') request_line.pop_back();

    std::istringstream rl(request_line);
    std::string version;
    if (!(rl >> req.method >> req.raw_target >> version)) return false;

    std::string line;
    size_t content_length = 0;
    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        size_t colon = line.find(':');
        if (colon == std::string::npos) continue;
        std::string key = to_lower(trim(line.substr(0, colon)));
        std::string val = trim(line.substr(colon + 1));
        req.headers[key] = val;
        if (key == "content-length") {
            try { content_length = static_cast<size_t>(std::stoul(val)); } catch (...) { content_length = 0; }
        }
    }

    if (content_length > 2 * 1024 * 1024) return false; // 2MB max body
    while (body_part.size() < content_length) {
        ssize_t n = recv(fd, buf, sizeof(buf), 0);
        if (n <= 0) break;
        body_part.append(buf, static_cast<size_t>(n));
    }
    req.body = body_part.substr(0, content_length);

    // Split path & query
    size_t qpos = req.raw_target.find('?');
    if (qpos == std::string::npos) {
        req.path = url_decode(req.raw_target);
    } else {
        req.path = url_decode(req.raw_target.substr(0, qpos));
        std::string qs = req.raw_target.substr(qpos + 1);
        std::istringstream qss(qs);
        std::string pair;
        while (std::getline(qss, pair, '&')) {
            if (pair.empty()) continue;
            size_t eq = pair.find('=');
            if (eq == std::string::npos) {
                req.query[url_decode(pair)] = "";
            } else {
                req.query[url_decode(pair.substr(0, eq))] = url_decode(pair.substr(eq + 1));
            }
        }
    }
    return true;
}

static bool file_exists_regular(const std::string& path) {
    struct stat st{};
    return stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

static std::string read_file_binary(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f.is_open()) return "";
    std::ostringstream oss;
    oss << f.rdbuf();
    return oss.str();
}

static std::atomic<bool> g_running{true};
static int g_listen_fd = -1;
static auto g_start_time = std::chrono::steady_clock::now();

static void handle_signal(int) {
    g_running.store(false);
    if (g_listen_fd >= 0) {
        close(g_listen_fd);
        g_listen_fd = -1;
    }
}

static size_t curl_write_cb(void* contents, size_t size, size_t nmemb, void* userp) {
    size_t total = size * nmemb;
    static_cast<std::string*>(userp)->append(static_cast<char*>(contents), total);
    return total;
}

static std::string strip_html_tags(const std::string& in) {
    std::string out;
    out.reserve(in.size());
    bool in_tag = false;
    for (char c : in) {
        if (c == '<') { in_tag = true; continue; }
        if (c == '>') { in_tag = false; out.push_back(' '); continue; }
        if (!in_tag) out.push_back(c);
    }
    return trim(out);
}

static std::string format_anilist_date(const JsonValue* d) {
    if (!d || d->type != JsonValue::Object) return "TBA";
    int y = d->get_int("year", 0);
    if (y <= 0) return "TBA";
    int m = std::max(1, d->get_int("month", 1));
    int day = std::max(1, d->get_int("day", 1));
    std::ostringstream oss;
    oss << std::setw(4) << std::setfill('0') << y << "-"
        << std::setw(2) << std::setfill('0') << m << "-"
        << std::setw(2) << std::setfill('0') << day;
    return oss.str();
}

static bool sync_from_anilist(const Config& cfg, AnimeStore& store, int& synced_count, std::string& err) {
    static const char* kDays[] = {"Sunday","Monday","Tuesday","Wednesday","Thursday","Friday","Saturday"};
    static const char* kQuery =
        "query ($status: MediaStatus, $formats: [MediaFormat], $sort: [MediaSort], $perPage: Int) {"
        "  Page(page: 1, perPage: $perPage) {"
        "    media(type: ANIME, isAdult: false, status: $status, format_in: $formats, sort: $sort) {"
        "      id title { romaji english native } format status episodes duration averageScore"
        "      description(asHtml: false) countryOfOrigin season seasonYear"
        "      startDate { year month day }"
        "      nextAiringEpisode { airingAt episode }"
        "      coverImage { extraLarge large } bannerImage genres"
        "      studios(isMain: true) { nodes { name } }"
        "      externalLinks { site type }"
        "    }"
        "  }"
        "}";

    struct Group { const char* status; const char* formats; const char* sort; int per_page; };
    const Group groups[] = {
        {"RELEASING", "[\"TV\",\"ONA\"]", "[\"POPULARITY_DESC\"]", 20},
        {"FINISHED", "[\"TV\",\"ONA\"]", "[\"SCORE_DESC\"]", 16},
        {"FINISHED", "[\"MOVIE\"]", "[\"POPULARITY_DESC\"]", 14},
        {"NOT_YET_RELEASED", "[\"TV\",\"MOVIE\"]", "[\"POPULARITY_DESC\"]", 14},
    };

    std::string today_wd = current_weekday();
    std::time_t now_ts = std::time(nullptr);
    std::set<int> seen;
    std::vector<AnimeItem> fetched;

    for (const auto& g : groups) {
        std::ostringstream body;
        body << "{\"query\":\"" << json_escape(kQuery) << "\",\"variables\":{"
             << "\"status\":\"" << g.status << "\",\"formats\":" << g.formats
             << ",\"sort\":" << g.sort << ",\"perPage\":" << g.per_page << "}}";
        std::string payload = body.str();
        std::string resp;

        CURL* curl = curl_easy_init();
        if (!curl) { err = "curl init failed"; return false; }
        struct curl_slist* headers = nullptr;
        headers = curl_slist_append(headers, "Content-Type: application/json");
        headers = curl_slist_append(headers, "User-Agent: AniWorld/1.0");
        curl_easy_setopt(curl, CURLOPT_URL, cfg.anime_api_base_url.c_str());
        curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, payload.c_str());
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, curl_write_cb);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &resp);
        curl_easy_setopt(curl, CURLOPT_TIMEOUT, 20L);
        CURLcode rc = curl_easy_perform(curl);
        curl_slist_free_all(headers);
        curl_easy_cleanup(curl);
        if (rc != CURLE_OK) {
            err = std::string("AniList fetch failed: ") + curl_easy_strerror(rc);
            return false;
        }

        JsonValue root;
        JsonParser parser(resp);
        if (!parser.parse(root)) { err = "Failed to parse AniList JSON"; return false; }
        const auto* data = root.get("data");
        const auto* page = data ? data->get("Page") : nullptr;
        const auto* media = page ? page->get("media") : nullptr;
        if (!media || media->type != JsonValue::Array) continue;

        for (const auto& m : media->arr_val) {
            int aid = m.get_int("id", 0);
            if (aid <= 0 || seen.count(aid)) continue;
            seen.insert(aid);

            const auto* title_obj = m.get("title");
            std::string title = title_obj ? title_obj->get_str("english") : "";
            if (title.empty() && title_obj) title = title_obj->get_str("romaji");
            if (title.empty()) continue;

            const auto* cover_obj = m.get("coverImage");
            std::string cover = cover_obj ? cover_obj->get_str("extraLarge") : "";
            if (cover.empty() && cover_obj) cover = cover_obj->get_str("large");
            if (cover.empty()) continue;

            AnimeItem item;
            item.id = "al-" + std::to_string(aid);
            item.title = title;
            item.japaneseTitle = title_obj ? title_obj->get_str("native") : "";
            std::string fmt = m.get_str("format", "TV");
            item.type = (fmt == "MOVIE") ? "movie" : "series";
            std::string st = m.get_str("status", "RELEASING");
            item.status = (st == "FINISHED") ? "completed" : (st == "NOT_YET_RELEASED" ? "upcoming" : "ongoing");
            item.episodes = m.get_int("episodes", item.type == "movie" ? 1 : 0);
            int score = m.get_int("averageScore", 0);
            item.rating = score / 10.0;
            item.rank = (score >= 82) ? "S" : (score >= 70 ? "A" : "B");
            item.duration = std::to_string(m.get_int("duration", item.type == "movie" ? 105 : 24)) + " min";
            item.releaseDate = format_anilist_date(m.get("startDate"));
            item.season = m.get_str("season", "TBA");
            if (!item.season.empty() && item.season != "TBA") {
                item.season = to_lower(item.season);
                item.season[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(item.season[0])));
            }
            item.year = m.get_int("seasonYear", 2026);
            item.genres = m.get_str_array("genres");
            item.synopsis = strip_html_tags(m.get_str("description", "Official synopsis coming soon."));
            item.image = cover;
            item.banner = m.get_str("bannerImage", cover);

            const auto* studios = m.get("studios");
            const auto* nodes = studios ? studios->get("nodes") : nullptr;
            if (nodes && nodes->type == JsonValue::Array && !nodes->arr_val.empty()) {
                item.studio = nodes->arr_val[0].get_str("name", "TBA");
            } else {
                item.studio = "TBA";
            }

            const auto* next_air = m.get("nextAiringEpisode");
            if (item.status == "completed") {
                item.releasedEpisodes = item.episodes > 0 ? item.episodes : 1;
                item.releaseDay = "Completed";
                item.releaseTime = item.releaseDate;
            } else if (next_air && next_air->type == JsonValue::Object) {
                item.releasedEpisodes = std::max(0, next_air->get_int("episode", 1) - 1);
                std::time_t air_ts = static_cast<std::time_t>(next_air->get_num("airingAt", 0));
                std::tm gmt{};
                gmtime_r(&air_ts, &gmt);
                item.releaseDay = kDays[gmt.tm_wday];
                char tbuf[16];
                std::strftime(tbuf, sizeof(tbuf), "%H:%M UTC", &gmt);
                item.releaseTime = tbuf;
                if (std::abs(static_cast<long long>(air_ts - now_ts)) <= 36 * 3600 || item.releaseDay == today_wd) {
                    item.updatedToday = true;
                }
            } else {
                item.releasedEpisodes = 0;
                item.releaseDay = "TBA";
                item.releaseTime = item.releaseDate;
            }

            std::string origin = m.get_str("countryOfOrigin", "JP");
            std::string orig_lang = (origin == "KR") ? "Korean" : (origin == "CN" || origin == "TW" ? "Chinese" : "Japanese");
            bool major_stream = false;
            const auto* links = m.get("externalLinks");
            if (links && links->type == JsonValue::Array) {
                for (const auto& lk : links->arr_val) {
                    std::string s = to_lower(lk.get_str("site"));
                    if (s == "crunchyroll" || s == "netflix" || s == "hidive" || s == "hulu" || s == "disney plus" || s == "amazon prime video") {
                        major_stream = true;
                    }
                }
            }
            item.hasSub = (item.status != "upcoming") || major_stream;
            item.hasDub = (item.status == "completed" && score >= 75) || (item.status == "ongoing" && major_stream);
            item.subLanguages.push_back(orig_lang);
            if (item.hasSub) {
                item.subLanguages.push_back("English");
                if (major_stream) {
                    item.subLanguages.push_back("Spanish");
                    item.subLanguages.push_back("French");
                    item.subLanguages.push_back("Portuguese");
                    if (orig_lang == "Japanese" && score >= 78) item.subLanguages.push_back("Hindi");
                }
            }
            if (item.hasDub) {
                item.dubLanguages.push_back(orig_lang);
                item.dubLanguages.push_back("English");
                if (major_stream && score >= 82) item.dubLanguages.push_back("Hindi");
            }
            fetched.push_back(std::move(item));
        }
    }

    if (fetched.empty() || !store.replace_all(fetched)) {
        err = "No live entries synced";
        return false;
    }
    synced_count = static_cast<int>(fetched.size());
    return true;
}


static bool ask_gemini_interactions(const Config& cfg, const AnimeStore& store,
                                    const std::string& user_prompt,
                                    std::string& reply_out, std::string& err) {
    if (cfg.gemini_api_key.empty()) {
        err = "GEMINI_API_KEY is not set in .env yet. Add your key from Google AI Studio and restart the server.";
        return false;
    }

    std::string sys_prompt =
        "You are AniWorld's [SYSTEM AI] anime guide with a sleek, helpful Solo Leveling System tone. "
        "Answer using ONLY the live AniWorld catalog provided below when recommending titles, "
        "checking SUB/DUB availability, languages, movies, ongoing/completed/upcoming status, or daily airing times. "
        "Keep answers concise, crisp, and formatted in clean plain text or short bullets.\n\n" +
        store.build_catalog_context(64);

    std::ostringstream body;
    body << "{"
         << "\"model\":\"" << json_escape(cfg.gemini_model) << "\","
         << "\"system_instruction\":\"" << json_escape(sys_prompt) << "\","
         << "\"input\":\"" << json_escape(user_prompt) << "\","
         << "\"store\":false"
         << "}";
    std::string payload = body.str();
    std::string resp;
    long http_code = 0;

    CURL* curl = curl_easy_init();
    if (!curl) { err = "curl init failed"; return false; }

    struct curl_slist* headers = nullptr;
    std::string key_header = "x-goog-api-key: " + cfg.gemini_api_key;
    headers = curl_slist_append(headers, "Content-Type: application/json");
    headers = curl_slist_append(headers, key_header.c_str());

    curl_easy_setopt(curl, CURLOPT_URL, "https://generativelanguage.googleapis.com/v1/interactions");
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, payload.c_str());
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, curl_write_cb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &resp);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 30L);

    CURLcode rc = curl_easy_perform(curl);
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &http_code);
    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);

    if (rc != CURLE_OK) {
        err = std::string("Gemini request failed: ") + curl_easy_strerror(rc);
        return false;
    }

    JsonValue root;
    JsonParser parser(resp);
    if (!parser.parse(root)) {
        err = "Failed to parse Gemini API response";
        return false;
    }

    if (http_code >= 400) {
        const auto* eobj = root.get("error");
        std::string msg = eobj ? eobj->get_str("message") : "";
        err = msg.empty() ? ("Gemini API error HTTP " + std::to_string(http_code)) : msg;
        return false;
    }

    const auto* steps = root.get("steps");
    if (!steps || steps->type != JsonValue::Array) {
        err = "Gemini response missing steps";
        return false;
    }

    // Collect the last consecutive run of model_output steps' text parts
    std::vector<std::string> parts;
    for (auto it = steps->arr_val.rbegin(); it != steps->arr_val.rend(); ++it) {
        std::string stype = it->get_str("type");
        if (stype != "model_output") {
            if (!parts.empty()) break;
            continue;
        }
        const auto* content = it->get("content");
        if (content && content->type == JsonValue::Array) {
            std::string step_text;
            for (const auto& c : content->arr_val) {
                if (c.get_str("type") == "text") {
                    step_text += c.get_str("text");
                }
            }
            if (!step_text.empty()) parts.push_back(step_text);
        }
    }
    std::reverse(parts.begin(), parts.end());
    reply_out.clear();
    for (const auto& p : parts) reply_out += p;
    if (reply_out.empty()) {
        err = "Gemini returned an empty response";
        return false;
    }
    return true;
}

static void handle_client(int client_fd, const Config& cfg, AnimeStore& store) {
    struct timeval tv{};
    tv.tv_sec = 5;
    tv.tv_usec = 0;
    setsockopt(client_fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(client_fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    HttpRequest req;
    if (!read_http_request(client_fd, req)) {
        close(client_fd);
        return;
    }

    if (req.method == "OPTIONS") {
        send_response(client_fd, 204, "No Content", "text/plain", "", cfg.cors_origin);
        close(client_fd);
        return;
    }

    // ---------------- REST API ----------------
    if (req.path == "/api/health" && req.method == "GET") {
        auto uptime = std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::steady_clock::now() - g_start_time).count();
        std::ostringstream oss;
        oss << "{\"status\":\"ok\",\"service\":\"" << json_escape(cfg.site_name)
            << " C++ Server\",\"uptimeSec\":" << uptime << "}";
        send_json(client_fd, 200, "OK", oss.str(), cfg);
        close(client_fd);
        return;
    }

    if (req.path == "/api/meta" && req.method == "GET") {
        send_json(client_fd, 200, "OK",
                  store.build_meta_json(cfg.site_name, !cfg.gemini_api_key.empty(), cfg.gemini_model), cfg);
        close(client_fd);
        return;
    }

    if (req.path == "/api/ai/ask" && req.method == "POST") {
        if (cfg.gemini_api_key.empty()) {
            send_json(client_fd, 503, "Service Unavailable",
                      "{\"error\":\"GEMINI_API_KEY is not configured in .env yet. Add your key from Google AI Studio and restart the server.\",\"configured\":false}",
                      cfg);
            close(client_fd);
            return;
        }
        JsonValue body_json;
        JsonParser parser(req.body);
        if (!parser.parse(body_json) || body_json.type != JsonValue::Object) {
            send_json(client_fd, 400, "Bad Request", "{\"error\":\"Invalid JSON payload\"}", cfg);
            close(client_fd);
            return;
        }
        std::string prompt = trim(body_json.get_str("prompt"));
        if (prompt.empty()) {
            send_json(client_fd, 400, "Bad Request", "{\"error\":\"Field 'prompt' is required\"}", cfg);
            close(client_fd);
            return;
        }
        if (prompt.size() > 1000) {
            prompt = prompt.substr(0, 1000);
        }
        std::string reply, err;
        if (!ask_gemini_interactions(cfg, store, prompt, reply, err)) {
            send_json(client_fd, 502, "Bad Gateway", "{\"error\":\"" + json_escape(err) + "\"}", cfg);
        } else {
            send_json(client_fd, 200, "OK",
                      "{\"model\":\"" + json_escape(cfg.gemini_model) + "\",\"reply\":\"" + json_escape(reply) + "\"}",
                      cfg);
        }
        close(client_fd);
        return;
    }

    if (req.path == "/api/daily" && req.method == "GET") {
        send_json(client_fd, 200, "OK", store.build_daily_json(), cfg);
        close(client_fd);
        return;
    }

    if (req.path == "/api/anime" && req.method == "GET") {
        auto list = store.list_filtered(req.query);
        std::ostringstream oss;
        oss << "{\"count\":" << list.size() << ",\"items\":[";
        for (size_t i = 0; i < list.size(); ++i) {
            if (i > 0) oss << ",";
            oss << list[i].to_json(false);
        }
        oss << "]}";
        send_json(client_fd, 200, "OK", oss.str(), cfg);
        close(client_fd);
        return;
    }

    const std::string anime_prefix = "/api/anime/";
    if (req.path.rfind(anime_prefix, 0) == 0 && req.method == "GET") {
        std::string id = req.path.substr(anime_prefix.size());
        AnimeItem item;
        if (store.find_by_id(id, item)) {
            send_json(client_fd, 200, "OK", item.to_json(false), cfg);
        } else {
            send_json(client_fd, 404, "Not Found", "{\"error\":\"Anime not found\"}", cfg);
        }
        close(client_fd);
        return;
    }

    // ---------------- Protected Admin Endpoints ----------------
    if (req.path == "/api/admin/refresh" && req.method == "POST") {
        if (!is_authorized(req, cfg)) {
            send_json(client_fd, 401, "Unauthorized", "{\"error\":\"Invalid or missing API key\"}", cfg);
            close(client_fd);
            return;
        }
        int synced = 0;
        std::string err;
        if (!sync_from_anilist(cfg, store, synced, err)) {
            send_json(client_fd, 502, "Bad Gateway", "{\"error\":\"" + json_escape(err) + "\"}", cfg);
        } else {
            send_json(client_fd, 200, "OK", "{\"synced\":true,\"count\":" + std::to_string(synced) + "}", cfg);
        }
        close(client_fd);
        return;
    }

    if (req.path == "/api/admin/anime" && req.method == "POST") {
        if (!is_authorized(req, cfg)) {
            send_json(client_fd, 401, "Unauthorized", "{\"error\":\"Invalid or missing API key\"}", cfg);
            close(client_fd);
            return;
        }
        JsonValue body_json;
        JsonParser parser(req.body);
        if (!parser.parse(body_json) || body_json.type != JsonValue::Object) {
            send_json(client_fd, 400, "Bad Request", "{\"error\":\"Invalid JSON payload\"}", cfg);
            close(client_fd);
            return;
        }
        AnimeItem item = AnimeItem::from_json(body_json);
        if (item.id.empty() || item.title.empty()) {
            send_json(client_fd, 400, "Bad Request", "{\"error\":\"Fields 'id' and 'title' are required\"}", cfg);
            close(client_fd);
            return;
        }
        std::string err;
        if (!store.add_item(item, err)) {
            send_json(client_fd, 409, "Conflict", "{\"error\":\"" + json_escape(err) + "\"}", cfg);
            close(client_fd);
            return;
        }
        send_json(client_fd, 201, "Created", item.to_json(false), cfg);
        close(client_fd);
        return;
    }

    const std::string admin_prefix = "/api/admin/anime/";
    if (req.path.rfind(admin_prefix, 0) == 0 && (req.method == "PUT" || req.method == "DELETE")) {
        if (!is_authorized(req, cfg)) {
            send_json(client_fd, 401, "Unauthorized", "{\"error\":\"Invalid or missing API key\"}", cfg);
            close(client_fd);
            return;
        }
        std::string id = req.path.substr(admin_prefix.size());
        std::string err;
        if (req.method == "DELETE") {
            if (!store.delete_item(id, err)) {
                send_json(client_fd, 404, "Not Found", "{\"error\":\"" + json_escape(err) + "\"}", cfg);
            } else {
                send_json(client_fd, 200, "OK", "{\"deleted\":true,\"id\":\"" + json_escape(id) + "\"}", cfg);
            }
            close(client_fd);
            return;
        }
        JsonValue body_json;
        JsonParser parser(req.body);
        if (!parser.parse(body_json) || body_json.type != JsonValue::Object) {
            send_json(client_fd, 400, "Bad Request", "{\"error\":\"Invalid JSON payload\"}", cfg);
            close(client_fd);
            return;
        }
        AnimeItem item = AnimeItem::from_json(body_json);
        if (!store.update_item(id, item, err)) {
            send_json(client_fd, 404, "Not Found", "{\"error\":\"" + json_escape(err) + "\"}", cfg);
        } else {
            item.id = id;
            send_json(client_fd, 200, "OK", item.to_json(false), cfg);
        }
        close(client_fd);
        return;
    }

    // ---------------- Static File Serving + SPA Fallback ----------------
    if (req.method != "GET" && req.method != "HEAD") {
        send_json(client_fd, 405, "Method Not Allowed", "{\"error\":\"Method not allowed\"}", cfg);
        close(client_fd);
        return;
    }

    if (req.path.find("..") != std::string::npos || req.path.find('\0') != std::string::npos) {
        send_json(client_fd, 400, "Bad Request", "{\"error\":\"Invalid path\"}", cfg);
        close(client_fd);
        return;
    }

    std::string target = req.path == "/" ? "/index.html" : req.path;
    std::string full_path = cfg.static_dir + target;
    if (!file_exists_regular(full_path)) {
        // SPA fallback for client routes
        full_path = cfg.static_dir + "/index.html";
    }
    if (!file_exists_regular(full_path)) {
        send_response(client_fd, 404, "Not Found", "text/plain; charset=utf-8",
                      "AniWorld frontend not built yet. Run: make build", cfg.cors_origin);
        close(client_fd);
        return;
    }

    std::string content = read_file_binary(full_path);
    std::string mime = get_mime_type(full_path);
    std::string cache = (target.rfind("/assets/", 0) == 0 || target.rfind("/images/", 0) == 0)
                            ? "Cache-Control: public, max-age=604800\r\n"
                            : "Cache-Control: no-cache\r\n";
    send_response(client_fd, 200, "OK", mime, req.method == "HEAD" ? "" : content, cfg.cors_origin, cache);
    close(client_fd);
}

} // namespace aniworld

int main(int argc, char* argv[]) {
    std::string env_path = (argc > 1) ? argv[1] : ".env";
    auto cfg = aniworld::load_env_config(env_path);

    aniworld::AnimeStore store(cfg.data_file);
    if (!store.load()) {
        std::cerr << "[WARN] Could not load " << cfg.data_file << "; starting with empty catalog.\n";
    }

    std::signal(SIGINT, aniworld::handle_signal);
    std::signal(SIGTERM, aniworld::handle_signal);
    std::signal(SIGPIPE, SIG_IGN);

    int server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd < 0) {
        std::cerr << "[ERROR] Failed to create socket.\n";
        return 1;
    }
    int opt = 1;
    setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<uint16_t>(cfg.port));
    if (cfg.host == "0.0.0.0" || cfg.host.empty()) {
        addr.sin_addr.s_addr = INADDR_ANY;
    } else if (inet_pton(AF_INET, cfg.host.c_str(), &addr.sin_addr) <= 0) {
        addr.sin_addr.s_addr = INADDR_ANY;
    }

    if (bind(server_fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) {
        std::cerr << "[ERROR] Failed to bind to " << cfg.host << ":" << cfg.port << "\n";
        close(server_fd);
        return 1;
    }
    if (listen(server_fd, 64) < 0) {
        std::cerr << "[ERROR] Failed to listen on port " << cfg.port << "\n";
        close(server_fd);
        return 1;
    }

    aniworld::g_listen_fd = server_fd;
    std::cout << "==================================================\n"
              << "  " << cfg.site_name << " C++17 Lightweight Server\n"
              << "  Listening : http://localhost:" << cfg.port << "\n"
              << "  Static    : " << cfg.static_dir << "\n"
              << "  Catalog   : " << cfg.data_file << "\n"
              << "  Auth Key  : " << (cfg.admin_api_key.empty() ? "NOT SET" : "LOADED FROM .env") << "\n"
              << "==================================================\n" << std::flush;

    while (aniworld::g_running.load()) {
        sockaddr_in client_addr{};
        socklen_t client_len = sizeof(client_addr);
        int client_fd = accept(server_fd, reinterpret_cast<sockaddr*>(&client_addr), &client_len);
        if (client_fd < 0) {
            if (!aniworld::g_running.load()) break;
            continue;
        }
        std::thread([client_fd, &cfg, &store]() {
            aniworld::handle_client(client_fd, cfg, store);
        }).detach();
    }

    if (server_fd >= 0) close(server_fd);
    std::cout << "\n[INFO] " << cfg.site_name << " server stopped cleanly.\n";
    return 0;
}
