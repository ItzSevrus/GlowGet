#include "glowget/glowget.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>

#ifdef _WIN32
#include <windows.h>
#include <io.h>
#else
#include <sys/ioctl.h>
#include <unistd.h>
#endif

namespace glowget {

namespace {

// ---------- ANSI helpers ----------

bool ansi_supported() {
    static bool cached = []() {
        #ifdef _WIN32
            HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
            DWORD mode = 0;
            if (h != INVALID_HANDLE_VALUE && GetConsoleMode(h, &mode))
                if (SetConsoleMode(h, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING))
                    return true;
            return false;
        #else
            return isatty(STDOUT_FILENO) != 0;
        #endif
    }();
    return cached;
}

std::string ansi_fg(int r, int g, int b) {
    if (!ansi_supported()) return {};
    return "\x1b[38;2;" + std::to_string(r) + ";" + std::to_string(g)
           + ";" + std::to_string(b) + "m";
}

struct RGB { int r, g, b; };

RGB gradient(double t) {
    struct Stop { double t; RGB c; };
    static const Stop stops[] = {
        {0.00, {  0, 255, 157}},
        {0.33, {  0, 200, 255}},
        {0.66, {130,  80, 255}},
        {1.00, {255,   0, 200}},
    };
    t = std::clamp(t, 0.0, 1.0);
    for (int i = 0; i < 3; ++i) {
        if (t >= stops[i].t && t <= stops[i+1].t) {
            double k = (t - stops[i].t) / (stops[i+1].t - stops[i].t);
            return {
                (int)(stops[i].c.r + k * (stops[i+1].c.r - stops[i].c.r)),
                (int)(stops[i].c.g + k * (stops[i+1].c.g - stops[i].c.g)),
                (int)(stops[i].c.b + k * (stops[i+1].c.b - stops[i].c.b)),
            };
        }
    }
    return stops[3].c;
}

int terminal_width() {
#ifdef _WIN32
    CONSOLE_SCREEN_BUFFER_INFO csbi;
    if (GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE), &csbi))
        return csbi.srWindow.Right - csbi.srWindow.Left + 1;
#else
    struct winsize w;
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &w) == 0 && w.ws_col > 0)
        return w.ws_col;
#endif
    return 80;
}

std::string format_time(double s) {
    if (s < 0 || !std::isfinite(s)) return "--:--";
    int t = (int)s, h = t / 3600; t %= 3600;
    int m = t / 60;   t %= 60;
    std::ostringstream o;
    if (h) o << h << ":";
    o << std::setfill('0') << std::setw(2) << m << ":"
      << std::setfill('0') << std::setw(2) << t;
    return o.str();
}

// ---------- URL helpers ----------

std::string url_decode(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    auto hex = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '%' && i + 2 < s.size()) {
            int hi = hex(s[i+1]), lo = hex(s[i+2]);
            if (hi >= 0 && lo >= 0) {
                out.push_back((char)(hi * 16 + lo));
                i += 2;
                continue;
            }
        }
        out.push_back(s[i]);
    }
    return out;
}

std::string filename_from_head(const std::string& url) {
    CURL* curl = curl_easy_init();
    if (!curl) return {};

    std::string result;
    auto header_cb = [](char* buf, size_t size, size_t nitems, void* userp) -> size_t {
        size_t n = size * nitems;
        std::string line(buf, n);
        auto pos = line.find("filename=");
        if (pos != std::string::npos) {
            std::string rest = line.substr(pos + 9);
            while (!rest.empty() && (rest.front() == ' ' || rest.front() == '\t'))
                rest.erase(rest.begin());
            while (!rest.empty() &&
                   (rest.back() == ' ' || rest.back() == '\t' ||
                    rest.back() == '\r' || rest.back() == '\n'))
                rest.pop_back();
            if (!rest.empty() && rest.front() == '"') {
                auto endq = rest.find('"', 1);
                if (endq != std::string::npos) rest = rest.substr(1, endq - 1);
            } else {
                auto end = rest.find_first_of("; \t");
                if (end != std::string::npos) rest = rest.substr(0, end);
            }
            if (!rest.empty()) *static_cast<std::string*>(userp) = rest;
        }
        return n;
    };

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_NOBODY, 1L);
    curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, header_cb);
    curl_easy_setopt(curl, CURLOPT_HEADERDATA, &result);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "Mozilla/5.0");
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_FAILONERROR, 1L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_perform(curl);
    curl_easy_cleanup(curl);
    return result;
}

// ---------- Download context ----------

struct Context {
    std::ofstream* file = nullptr;
    std::string save_path;
    std::string filename;
    curl_off_t resume_offset = 0;
    curl_off_t downloaded = 0;
    curl_off_t total = 0;
    curl_off_t last_render_downloaded = 0;
    std::chrono::steady_clock::time_point start_time;
    std::chrono::steady_clock::time_point last_render_time;
    double speed = 0;
    bool truncate_pending = false;
    ProgressCallback on_progress;
    bool cancelled = false;
};

size_t write_data(void* buf, size_t size, size_t nmemb, void* userp) {
    auto* ctx = static_cast<Context*>(userp);
    if (ctx->truncate_pending) {
        ctx->file->close();
        ctx->file->open(ctx->save_path, std::ios::binary | std::ios::trunc);
        ctx->truncate_pending = false;
    }
    size_t n = size * nmemb;
    ctx->file->write(static_cast<char*>(buf), n);
    return n;
}

size_t header_cb(char* buf, size_t size, size_t nitems, void* userp) {
    auto* ctx = static_cast<Context*>(userp);
    size_t n = size * nitems;
    if (n >= 5 && std::strncmp(buf, "HTTP/", 5) == 0) {
        std::string line(buf, n);
        size_t sp = line.find(' ');
        if (sp != std::string::npos) {
            try {
                long code = std::stol(line.substr(sp + 1, 3));
                if (code == 200 && ctx->resume_offset > 0) {
                    ctx->truncate_pending = true;
                    ctx->resume_offset = 0;
                    ctx->downloaded = 0;
                    ctx->last_render_downloaded = 0;
                    ctx->speed = 0;
                }
            } catch (...) {}
        }
    }
    return n;
}

int xferinfo_cb(void* userp, curl_off_t dltotal, curl_off_t dlnow,
                curl_off_t /*ultotal*/, curl_off_t /*ulnow*/) {
    auto* ctx = static_cast<Context*>(userp);

    if (dltotal > 0) ctx->total = ctx->resume_offset + dltotal;

    auto now = std::chrono::steady_clock::now();
    double dt = std::chrono::duration<double>(now - ctx->last_render_time).count();
    if (dt < 0.05) return 0;

    ctx->downloaded = ctx->resume_offset + dlnow;

    double inst = (dt > 0.001) ? (ctx->downloaded - ctx->last_render_downloaded) / dt : 0;
    ctx->speed = (ctx->speed == 0) ? inst : 0.7 * ctx->speed + 0.3 * inst;
    ctx->last_render_downloaded = ctx->downloaded;
    ctx->last_render_time = now;

    if (ctx->on_progress) {
        ProgressInfo info;
        info.filename = ctx->filename;
        info.bytes_downloaded = ctx->downloaded;
        info.total_bytes = ctx->total;
        info.elapsed_seconds = std::chrono::duration<double>(now - ctx->start_time).count();
        info.speed_bytes_per_sec = ctx->speed;
        info.indeterminate = (ctx->total == 0);

        if (!ctx->on_progress(info)) {
            ctx->cancelled = true;
            return 1;
        }
    }
    return 0;
}

// ---------- Download driver ----------

Result download_impl(const Options& opts, ProgressCallback on_progress, bool allow_retry) {
    Result result;

    if (opts.url.empty()) {
        result.error_message = "URL is empty";
        return result;
    }

    std::string save_path = opts.output_path;
    if (save_path.empty()) {
        save_path = resolve_filename(opts.url);
    } else if (save_path.back() == '/' || save_path.back() == '\\') {
        save_path += resolve_filename(opts.url);
    }

    curl_off_t resume_offset = 0;
    if (opts.resume) {
        std::ifstream existing(save_path, std::ios::binary | std::ios::ate);
        if (existing.is_open()) {
            auto pos = existing.tellg();
            if (pos > 0) resume_offset = (curl_off_t)pos;
        }
    }

    CURL* curl = curl_easy_init();
    if (!curl) {
        result.error_message = "curl_easy_init failed";
        return result;
    }

    std::ofstream file;
    if (resume_offset > 0)
        file.open(save_path, std::ios::binary | std::ios::app);
    else
        file.open(save_path, std::ios::binary | std::ios::trunc);

    if (!file.is_open()) {
        curl_easy_cleanup(curl);
        result.error_message = "Failed to open " + save_path + " for writing";
        return result;
    }

    Context ctx;
    ctx.file = &file;
    ctx.save_path = save_path;
    ctx.resume_offset = resume_offset;
    ctx.downloaded = resume_offset;
    ctx.last_render_downloaded = resume_offset;
    ctx.filename = save_path;
    if (auto slash = save_path.find_last_of("/\\"); slash != std::string::npos)
        ctx.filename = save_path.substr(slash + 1);
    ctx.start_time = ctx.last_render_time = std::chrono::steady_clock::now();
    ctx.on_progress = on_progress;

    curl_easy_setopt(curl, CURLOPT_URL, opts.url.c_str());
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_data);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &ctx);
    curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, header_cb);
    curl_easy_setopt(curl, CURLOPT_HEADERDATA, &ctx);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, opts.follow_redirects ? 1L : 0L);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, opts.user_agent.c_str());
    curl_easy_setopt(curl, CURLOPT_FAILONERROR, opts.fail_on_http_error ? 1L : 0L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);

    if (resume_offset > 0)
        curl_easy_setopt(curl, CURLOPT_RESUME_FROM_LARGE, resume_offset);

    if (on_progress) {
        curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, xferinfo_cb);
        curl_easy_setopt(curl, CURLOPT_XFERINFODATA, &ctx);
        curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
    }

    CURLcode res = curl_easy_perform(curl);

    long http_code = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &http_code);

    // 416: server rejects our Range request — wipe and retry from scratch
    if (http_code == 416 && resume_offset > 0 && allow_retry && !ctx.cancelled) {
        file.close();
        std::remove(save_path.c_str());
        curl_easy_cleanup(curl);
        return download_impl(opts, std::move(on_progress), false);
    }

    result.curl_code = (int)res;
    result.http_status = http_code;
    result.saved_path = save_path;
    result.bytes_downloaded = ctx.downloaded;
    result.cancelled = ctx.cancelled;

    if (ctx.cancelled) {
        result.error_message = "Download cancelled";
    } else if (res == CURLE_OK) {
        result.ok = true;
    } else {
        result.error_message = curl_easy_strerror(res);
    }

    file.close();
    curl_easy_cleanup(curl);
    return result;
}

} // anon namespace

// ---------- Public API ----------

std::string format_bytes(double b) {
    static const char* u[] = {"B", "KB", "MB", "GB", "TB"};
    int i = 0;
    while (b >= 1024 && i < 4) { b /= 1024; ++i; }
    std::ostringstream o;
    o << std::fixed << std::setprecision(b < 10 ? 2 : 1) << b << " " << u[i];
    return o.str();
}

std::string filename_from_url(const std::string& url) {
    size_t scheme = url.find("://");
    size_t start  = (scheme == std::string::npos) ? 0 : scheme + 3;
    size_t slash  = url.find('/', start);
    if (slash == std::string::npos) return {};

    size_t end = url.find_first_of("?#", slash);
    std::string path = (end == std::string::npos)
                       ? url.substr(slash)
                       : url.substr(slash, end - slash);

    if (path.empty() || path.back() == '/') return {};
    size_t last = path.find_last_of('/');
    return url_decode(path.substr(last + 1));
}

std::string resolve_filename(const std::string& url) {
    std::string name = filename_from_url(url);
    if (name.empty()) name = filename_from_head(url);
    if (name.empty()) name = "download";
    return name;
}

void render_progress_bar(const ProgressInfo& info) {
    bool has_total = info.total_bytes > 0 && !info.indeterminate;
    double progress = has_total
        ? std::clamp((double)info.bytes_downloaded / info.total_bytes, 0.0, 1.0)
        : 0.0;
    double elapsed = info.elapsed_seconds;

    std::string fname = info.filename;
    if (fname.size() > 22) fname = fname.substr(0, 21) + "…";

    // Plain ASCII fallback (non-TTY)
    if (!ansi_supported()) {
        const int bar_w = 30;
        int filled = (int)(progress * bar_w);
        std::cout << "\r" << fname << " [";
        for (int i = 0; i < bar_w; ++i) std::cout << (i < filled ? '#' : '-');
        std::cout << "] " << std::setw(3) << (int)(progress * 100) << "%"
                  << "  " << format_bytes(info.speed_bytes_per_sec) << "/s";
        if (has_total && info.speed_bytes_per_sec > 0)
            std::cout << "  ETA "
                      << format_time((info.total_bytes - info.bytes_downloaded)
                                     / info.speed_bytes_per_sec);
        std::cout << "   " << std::flush;
        return;
    }

    // Neon ANSI path
    double pulse = 0.5 + 0.5 * std::sin(elapsed * 6.0);

    std::ostringstream stats;
    if (has_total) {
        stats << std::fixed << std::setprecision(1) << progress * 100.0 << "%"
              << "  " << format_bytes((double)info.bytes_downloaded)
              << "/"  << format_bytes((double)info.total_bytes);
    } else {
        stats << format_bytes((double)info.bytes_downloaded);
    }
    stats << "  " << format_bytes(info.speed_bytes_per_sec) << "/s";
    if (has_total && info.speed_bytes_per_sec > 0) {
        double rem = (info.total_bytes - info.bytes_downloaded) / info.speed_bytes_per_sec;
        stats << "  ETA " << format_time(rem);
    }

    static const char* spin[] = {"⠋","⠙","⠹","⠸","⠼","⠴","⠦","⠧","⠇","⠏"};
    const char* spinner = spin[(int)(elapsed * 12) % 10];

    int overhead = 1 + 1 + (int)fname.size() + 1 + 1 + (int)stats.str().size() + 1;
    int bar_w = std::clamp(terminal_width() - overhead, 12, 48);

    std::ostringstream out;
    out << "\r\x1b[2K";
    out << ansi_fg(0, 255, 200) << spinner << "\x1b[0m" << " "
        << ansi_fg(140, 200, 255) << fname << "\x1b[0m" << " ";

    int filled = (int)(progress * bar_w);
    for (int i = 0; i < bar_w; ++i) {
        double t = (double)i / bar_w;
        RGB c = gradient(t);
        if (has_total) {
            if (i < filled) {
                out << ansi_fg(c.r, c.g, c.b) << "█";
            } else if (i == filled) {
                int pr = std::min(255, (int)(c.r * (0.4 + 0.6 * pulse) + 255 * 0.6 * pulse));
                int pg = std::min(255, (int)(c.g * (0.4 + 0.6 * pulse) + 255 * 0.6 * pulse));
                int pb = std::min(255, (int)(c.b * (0.4 + 0.6 * pulse) + 255 * 0.6 * pulse));
                out << ansi_fg(pr, pg, pb) << "▓";
            } else {
                out << ansi_fg(55, 60, 80) << "░";
            }
        } else {
            double wave = std::fmod(elapsed * 1.6, 1.0);
            double d = std::fabs(t - wave);
            double bright = 0.22 + 0.78 * std::exp(-d * d * 60.0);
            out << ansi_fg((int)(c.r * bright), (int)(c.g * bright), (int)(c.b * bright)) << "▓";
        }
    }
    out << "\x1b[0m" << " "
        << ansi_fg(180, 220, 255) << stats.str() << "\x1b[0m";

    std::cout << out.str() << std::flush;
}

void clear_progress_line() {
    if (ansi_supported())
        std::cout << "\r\x1b[2K" << std::flush;
    else
        std::cout << "\r" << std::flush;
}

Result download(const std::string& url, const std::string& output_path) {
    Options opts;
    opts.url = url;
    opts.output_path = output_path;
    return download(opts);
}

Result download(const Options& opts) {
    return download(opts, ProgressCallback{});
}

Result download(const Options& opts, ProgressCallback on_progress) {
    return download_impl(opts, std::move(on_progress), true);
}

const char* version() { return VERSION; }

} // namespace glowget