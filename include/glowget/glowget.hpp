#pragma once

#include <curl/curl.h>

#include <functional>
#include <string>

namespace glowget {

inline constexpr const char* VERSION = "1.0.0";

/// Options controlling a single download.
struct Options {
    std::string url;                        ///< Source URL (required)
    std::string output_path;                ///< Empty = derive from URL.
                                            ///< Ending in / or \ = directory.
    bool resume = true;                     ///< Resume partial files
    bool follow_redirects = true;           ///< Follow 3xx redirects
    bool fail_on_http_error = true;         ///< Treat 4xx/5xx as errors
    std::string user_agent = "Mozilla/5.0";
};

/// Snapshot of download progress passed to your callback.
struct ProgressInfo {
    std::string filename;
    curl_off_t bytes_downloaded = 0;        ///< Total bytes on disk so far
    curl_off_t total_bytes = 0;             ///< 0 if server didn't report size
    double elapsed_seconds = 0.0;
    double speed_bytes_per_sec = 0.0;       ///< EMA-smoothed
    bool indeterminate = false;             ///< True when total_bytes == 0
};

/// Return true to continue, false to cancel.
using ProgressCallback = std::function<bool(const ProgressInfo&)>;

struct Result {
    bool ok = false;
    bool cancelled = false;                 ///< True if aborted by callback
    int curl_code = 0;                      ///< CURLcode (0 for non-curl errors)
    long http_status = 0;                   ///< Last HTTP response code
    std::string error_message;              ///< Empty on success
    std::string saved_path;                 ///< Where the file ended up
    curl_off_t bytes_downloaded = 0;
};

// --- Filename helpers -------------------------------------------------------

/// Extract filename from the URL's last path segment. No network I/O.
/// Returns "" if the path has no usable segment (e.g. "https://example.com/").
std::string filename_from_url(const std::string& url);

/// Resolve filename to save as: URL segment -> Content-Disposition (HEAD)
/// -> "download". May perform a HEAD request if the URL path gives nothing.
std::string resolve_filename(const std::string& url);

// --- Progress UI ------------------------------------------------------------

/// Draw a neon gradient progress bar on stdout. Stateless — derives all
/// animation from ProgressInfo::elapsed_seconds. Falls back to ASCII if
/// stdout is not a TTY.
void render_progress_bar(const ProgressInfo& info);

/// Erase the current progress line. Call after download() returns.
void clear_progress_line();

/// Format a byte count as "1.23 MB" etc.
std::string format_bytes(double bytes);

// --- Download ---------------------------------------------------------------

Result download(const std::string& url, const std::string& output_path = "");
Result download(const Options& opts);
Result download(const Options& opts, ProgressCallback on_progress);

const char* version();

} // namespace glowget