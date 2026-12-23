#include "glowget/glowget.hpp"

#include <csignal>
#include <cstring>
#include <iostream>
#include <string>

namespace {
volatile std::sig_atomic_t g_interrupted = 0;
void sigint_handler(int) { g_interrupted = 1; }

void print_help(const char* prog) {
    std::cout << "glowget " << glowget::version()
              << " — neon-progress downloader\n\n"
              << "Usage:\n"
              << "  " << prog << " [options] <url>\n\n"
              << "Options:\n"
              << "  -o, --output <path>    Save to <path> (file or dir ending in /)\n"
              << "  -q, --quiet            Suppress progress output\n"
              << "      --no-resume        Don't resume partial downloads\n"
              << "      --no-redirects     Don't follow HTTP redirects\n"
              << "  -h, --help             Show this help\n"
              << "  -v, --version          Show version\n";
}
} // namespace

int main(int argc, char** argv) {
    std::string url, output;
    bool quiet = false, resume = true, redirects = true;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "-h" || arg == "--help") { print_help(argv[0]); return 0; }
        if (arg == "-v" || arg == "--version") {
            std::cout << "glowget " << glowget::version() << "\n"; return 0;
        }
        if (arg == "-o" || arg == "--output") {
            if (i + 1 >= argc) {
                std::cerr << "error: " << arg << " requires an argument\n";
                return 2;
            }
            output = argv[++i];
        } else if (arg == "-q" || arg == "--quiet") {
            quiet = true;
        } else if (arg == "--no-resume") {
            resume = false;
        } else if (arg == "--no-redirects") {
            redirects = false;
        } else if (!arg.empty() && arg[0] == '-') {
            std::cerr << "error: unknown option: " << arg << "\n";
            return 2;
        } else if (url.empty()) {
            url = arg;
        } else {
            std::cerr << "error: multiple URLs given\n";
            return 2;
        }
    }

    if (url.empty()) {
        std::cerr << "error: no URL given\n\n";
        print_help(argv[0]);
        return 2;
    }

    glowget::Options opts;
    opts.url = url;
    opts.output_path = output;
    opts.resume = resume;
    opts.follow_redirects = redirects;

    std::signal(SIGINT, sigint_handler);

    auto callback = [quiet](const glowget::ProgressInfo& info) -> bool {
        if (g_interrupted) return false;
        if (!quiet) glowget::render_progress_bar(info);
        return true;
    };

    auto result = glowget::download(opts, callback);

    glowget::clear_progress_line();

    if (result.ok) {
        std::cout << "Saved: " << result.saved_path << "  ("
                  << glowget::format_bytes((double)result.bytes_downloaded) << ")\n";
        return 0;
    }
    if (result.cancelled || g_interrupted) {
        std::cout << "Interrupted — partial file kept at " << result.saved_path << "\n";
        return 130;
    }
    std::cerr << "Error: ";
    if (result.http_status >= 400)
        std::cerr << "HTTP " << result.http_status << " — ";
    std::cerr << result.error_message << "\n";
    return 1;
}