<div align="center">

# ⚡ glowget

**A futuristic terminal downloader with a neon gradient progress bar — usable as both a CLI app and a C++ library.**

[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](https://opensource.org/licenses/MIT)
[![C++17](https://img.shields.io/badge/C%2B%2B-17-blue.svg)](https://en.cppreference.com/w/cpp/17)
[![libcurl](https://img.shields.io/badge/libcurl-required-green.svg)](https://curl.se/libcurl/)
[![Platform](https://img.shields.io/badge/platform-Windows%20%7C%20Linux%20%7C%20macOS-lightgrey.svg)]()

[Features](#-features) · [Installation](#-installation) · [CLI Usage](#-cli-usage) · [Library Usage](#-library-usage) · [How It Works](#-how-it-works) · [Contributing](#-contributing)

</div>

---

## 📖 What is glowget?

`glowget` is a lightweight, dependency-minimal file downloader for C++ built on top of **libcurl**. It gives you two things in one package:

1. **A CLI app** — `glowget <url>` with a live, animated neon-gradient progress bar in your terminal.
2. **A C++ library** — `glowget::download()` with a pluggable progress callback, so you can embed it in your own applications with a custom UI.

The progress bar renders with 24-bit ANSI colors and Unicode block characters, showing:

- A rotating braille spinner ⠋⠙⠹⠸⠼⠴⠦⠧⠇⠏
- A per-cell gradient bar (cyan → electric blue → violet → magenta)
- A pulsing leading edge at the current progress position
- An indeterminate shimmer wave when the server doesn't report `Content-Length`
- Smoothed download speed (EMA), bytes transferred, and ETA
- Auto-fitted width based on your terminal size
- A plain ASCII `[###---]` fallback when stdout is not a TTY

---

## ✨ Features

| Feature | Description |
|---|---|
| 🎨 **Neon progress bar** | 24-bit ANSI gradient with pulsing edge and braille spinner |
| 🌊 **Indeterminate mode** | Shimmer wave when the server omits `Content-Length` |
| ⏸️ **Resume support** | Picks up partial downloads via HTTP `Range` requests |
| 🔁 **Auto-retry** | Handles servers that ignore `Range` (200 → restart) and `416` (range unsatisfiable → wipe & retry) |
| 🏷️ **Auto filename** | Derived from the URL path, or `Content-Disposition` header, or `"download"` |
| 📁 **Path or directory** | `-o file.zip` writes a file; `-o downloads/` writes into a directory |
| ⌨️ **Ctrl+C safe** | Graceful interrupt, keeps partial file, restores the terminal cursor |
| 🖥️ **Cross-platform** | Windows (VT mode enabled automatically), Linux, macOS |
| 📦 **Library + CLI** | One `glowget::download()` call from your own code, or use the binary |
| 🪶 **Minimal deps** | Just libcurl + the C++17 standard library |
| 📉 **ASCII fallback** | Works in pipes, `less`, log files — no escape codes when not a TTY |

---

## 📦 Installation

### Prerequisites

- A C++17 compiler (GCC 7+, Clang 5+, MSVC 2017+)
- **CMake** 3.15 or newer
- **libcurl** development headers

### Installing libcurl

| Platform | Command |
|---|---|
| **Debian / Ubuntu** | `sudo apt install libcurl4-openssl-dev cmake` |
| **Fedora / RHEL** | `sudo dnf install libcurl-devel cmake` |
| **Arch** | `sudo pacman -S curl cmake` |
| **macOS** | `brew install curl cmake` |
| **Windows (vcpkg)** | `vcpkg install curl` |

### Building from source

```bash
git clone https://github.com/ItzSevrus/glowget.git
cd glowget

cmake -B build
cmake --build build
```

The binary lands at `build/glowget` (or `build/glowget.exe` on Windows).

To build **only the library** (skip the CLI):

```bash
cmake -B build -DGLOWGET_BUILD_CLI=OFF
cmake --build build
```

### Installing system-wide

```bash
cmake --install build --prefix /usr/local
```

This installs:
- `/usr/local/bin/glowget` — the CLI binary
- `/usr/local/include/glowget/glowget.hpp` — public headers
- `/usr/local/lib/libglowget.a` — the static library
- `/usr/local/lib/cmake/glowget/` — CMake config for `find_package`

---

## 🚀 CLI Usage

```
glowget [options] <url>
```

### Options

| Flag | Description |
|---|---|
| `-o, --output <path>` | Save to `<path>`. A path ending in `/` or `\` is treated as a directory — the filename is derived from the URL. |
| `-q, --quiet` | Suppress the progress bar |
| `--no-resume` | Don't resume partial downloads |
| `--no-redirects` | Don't follow HTTP 3xx redirects |
| `-h, --help` | Show help text |
| `-v, --version` | Show version |

### Examples

**Auto filename from URL:**

```bash
glowget https://raw.githubusercontent.com/git/git/master/README.md
# → saves README.md in the current directory
```

**Custom filename:**

```bash
glowget https://example.com/files/report.pdf -o report-2024.pdf
```

**Save into a directory:**

```bash
glowget https://example.com/data.zip -o downloads/
# → downloads/data.zip
```

**Quiet mode (no progress bar — good for scripts):**

```bash
glowget -q https://example.com/file.bin -o /tmp/file.bin
```

### Exit codes

| Code | Meaning |
|---|---|
| `0` | Download completed successfully |
| `1` | Download failed (network error, HTTP 4xx/5xx, write error, etc.) |
| `2` | Invalid CLI arguments |
| `130` | Interrupted by Ctrl+C |

---

## 🧩 Library Usage

The library exposes a small, dependency-clean API in `namespace glowget`. You control the UI; the library handles transfer, resume, redirects, and error reporting.

### Adding to your CMake project

**Option A — vendored (subdirectory):**

```cmake
add_subdirectory(third_party/glowget)
target_link_libraries(myapp PRIVATE glowget::glowget)
```

**Option B — system install:**

```cmake
find_package(glowget REQUIRED)
target_link_libraries(myapp PRIVATE glowget::glowget)
```

### Quick start

```cpp
#include <glowget/glowget.hpp>

int main() {
    glowget::Options opts;
    opts.url = "https://example.com/file.zip";
    opts.output_path = "downloads/";   // optional

    auto result = glowget::download(opts);

    if (result.ok) {
        std::cout << "Saved to " << result.saved_path << "\n";
        return 0;
    }
    std::cerr << "Error: " << result.error_message << "\n";
    return 1;
}
```

### With progress callback

```cpp
#include <glowget/glowget.hpp>

int main() {
    glowget::Options opts;
    opts.url = "https://example.com/big.iso";

    auto result = glowget::download(opts,
        [](const glowget::ProgressInfo& info) {
            // info.bytes_downloaded, info.total_bytes,
            // info.speed_bytes_per_sec, info.elapsed_seconds,
            // info.filename, info.indeterminate

            double pct = info.total_bytes > 0
                ? 100.0 * info.bytes_downloaded / info.total_bytes
                : 0.0;

            std::printf("\r%.1f%%  %.1f MB/s",
                        pct, info.speed_bytes_per_sec / 1024.0 / 1024.0);
            std::fflush(stdout);

            return true;   // return false to cancel the download
        });

    return result.ok ? 0 : 1;
}
```

### Using the built-in neon progress bar

```cpp
#include <glowget/glowget.hpp>

int main() {
    glowget::Options opts;
    opts.url = "https://example.com/file.zip";

    auto result = glowget::download(opts,
        [](const glowget::ProgressInfo& info) {
            glowget::render_progress_bar(info);
            return true;
        });

    glowget::clear_progress_line();

    if (result.ok)
        std::cout << "Done: " << result.saved_path << "\n";
    return result.ok ? 0 : 1;
}
```

### API reference

#### `glowget::Options`

| Field | Default | Description |
|---|---|---|
| `url` | — | **Required.** Source URL |
| `output_path` | `""` | Empty → auto-name from URL. Trailing `/` or `\` → directory |
| `resume` | `true` | Resume partial files using HTTP `Range` |
| `follow_redirects` | `true` | Follow 3xx redirects |
| `fail_on_http_error` | `true` | Treat 4xx/5xx as errors |
| `user_agent` | `"Mozilla/5.0"` | Sent as `User-Agent` header |

#### `glowget::ProgressInfo`

| Field | Description |
|---|---|
| `filename` | Basename being written |
| `bytes_downloaded` | Total bytes on disk so far (includes resumed bytes) |
| `total_bytes` | Total size, or `0` if the server didn't report it |
| `elapsed_seconds` | Seconds since the download started |
| `speed_bytes_per_sec` | EMA-smoothed (0.7 old + 0.3 instant) |
| `indeterminate` | `true` when `total_bytes == 0` |

#### `glowget::Result`

| Field | Description |
|---|---|
| `ok` | `true` if the download completed successfully |
| `cancelled` | `true` if aborted via the progress callback |
| `curl_code` | libcurl `CURLcode` (0 for non-curl errors) |
| `http_status` | Last HTTP response code (0 if no response) |
| `error_message` | Human-readable error; empty on success |
| `saved_path` | Where the file was written |
| `bytes_downloaded` | Final byte count |

#### Functions

| Signature | Description |
|---|---|
| `Result download(const std::string& url, const std::string& output_path = "")` | Convenience overload |
| `Result download(const Options& opts)` | No progress callback |
| `Result download(const Options& opts, ProgressCallback cb)` | Full form |
| `std::string filename_from_url(const std::string& url)` | Last path segment, URL-decoded. No network I/O |
| `std::string resolve_filename(const std::string& url)` | URL segment → `Content-Disposition` (HEAD) → `"download"` |
| `void render_progress_bar(const ProgressInfo& info)` | Draw the neon bar on stdout |
| `void clear_progress_line()` | Erase the current bar |
| `std::string format_bytes(double bytes)` | `"1.23 MB"` etc. |
| `const char* version()` | Library version string |

---

## ⚙️ How It Works

### Architecture

```
┌──────────────────────────────────────────────┐
│                 CLI (main.cpp)               │
│   argument parsing · SIGINT → cancel flag    │
└─────────────────────┬────────────────────────┘
                      │ calls
┌─────────────────────▼────────────────────────┐
│           Library (glowget.cpp)              │
│                                              │
│  download() ──► libcurl easy handle          │
│      │            │                          │
│      │            ├─ WRITEFUNCTION ──► file  │
│      │            ├─ HEADERFUNCTION ─► 200/206 detection
│      │            └─ XFERINFOFUNCTION ─► ProgressCallback
│      │                                     │
│      ▼                                     ▼
│  Result                             ProgressInfo
│                                    (user callback)
└──────────────────────────────────────────────┘
```

### Download lifecycle

1. **Filename resolution.** If `output_path` is empty, `resolve_filename()` extracts the last URL path segment (stripping `?query` and `#fragment`, URL-decoding `%XX`). If the path has no usable segment (e.g. `https://example.com/`), a `HEAD` request is made to read `Content-Disposition`. If that also fails, it falls back to `"download"`.

2. **Resume detection.** If `resume` is enabled and the output file already exists, its size is read. That becomes the `resume_offset` and is passed to libcurl via `CURLOPT_RESUME_FROM_LARGE`, which triggers an HTTP `Range: bytes=<offset>-` request.

3. **Transfer setup.** A `CURL*` easy handle is configured with:
   - `CURLOPT_WRITEFUNCTION` → appends incoming bytes to the output stream
   - `CURLOPT_HEADERFUNCTION` → watches for `HTTP/1.x 200` when we expected `206`, to detect servers that ignore `Range`
   - `CURLOPT_XFERINFOFUNCTION` → fires the user callback (throttled to ~20 Hz)
   - `CURLOPT_NOSIGNAL` → keeps libcurl from installing its own signal handlers (important if the host process has its own)

4. **Progress rendering.** The `ProgressInfo` callback fires only when at least 50 ms have passed since the last render. Speed is smoothed with an exponential moving average:

   ```
   speed = 0.7 * old_speed + 0.3 * instant_speed
   ```

   The neon bar draws with:
   - `\x1b[38;2;R;G;Bm` — 24-bit foreground color per cell
   - `█` for filled cells, `▓` for the pulsing leading edge, `░` for empty cells
   - A Gaussian "wave" sweep when `total_bytes == 0` (indeterminate)
   - Braille spinner characters cycled by `elapsed_seconds * 12`

5. **Range fallback handling.**
   - **Server ignores `Range`** → first header line is `HTTP/1.1 200` instead of `206`. The `truncate_pending` flag is set, and on the first `write_data` call the file is reopened with `trunc`, the offset is reset to 0, and the download restarts cleanly.
   - **Server returns `416`** (range not satisfiable — usually means the partial file is stale or the file shrank) → the partial file is deleted and the download is retried once from scratch (`allow_retry = false` on the second call prevents infinite recursion).

6. **Cancellation.** If the progress callback returns `false`, libcurl aborts with `CURLE_ABORTED_BY_CALLBACK`. `Result.cancelled` is set. The partial file is kept so the next run can resume.

7. **Terminal state.** The CLI prints `\x1b[?25l` at the start and `\x1b[?25h` at the end (and on interrupt), so the cursor is always restored.

### ANSI fallback

`ansi_supported()` checks once whether stdout is a TTY:

- **Unix:** `isatty(STDOUT_FILENO)`
- **Windows:** attempts `SetConsoleMode(..., ENABLE_VIRTUAL_TERMINAL_PROCESSING)`

If unsupported, `render_progress_bar` emits a plain `[###---]` line with `\r` overwrites — safe for pipes, `less`, and CI logs.

---

## 🤝 Contributing

Contributions are **very welcome**! Whether it's a bug report, a feature idea, a documentation fix, or a pull request — all are appreciated.

### How to contribute

1. **Fork** the repository
2. **Create a branch** for your change:
   ```bash
   git checkout -b feature/my-cool-thing
   ```
3. **Make your changes** — follow the existing code style (C++17, 4-space indent, `namespace glowget`, snake_case for functions, PascalCase for types)
4. **Build and test** locally:
   ```bash
   cmake -B build && cmake --build build
   ./build/glowget --version
   ```
5. **Commit** with a clear message:
   ```bash
   git commit -m "feat: add chunked transfer encoding support"
   ```
6. **Push** and open a **Pull Request** against `main`

### Ideas for contributions

- 📡 **Multi-file downloads** with parallel bars (one bar per URL)
- 🔐 **Authentication** — Bearer tokens, Basic auth, or cookies via `CURLOPT_HTTPHEADER`
- 🎨 **Theme system** — swap the gradient stops at runtime
- 🐚 **Shell completions** — bash, zsh, fish
- 📦 **Package recipes** — Homebrew, AUR, Scoop, vcpkg
- 🧪 **Unit tests** — filename parsing, resume logic, range fallback
- 🌍 **HTTP/2 and HTTP/3** support toggles
- 📊 **JSON output mode** — `--json` for machine-readable progress

### Reporting bugs

Open an [issue](https://github.com/ItzSevrus/glowget/issues) with:

- Your OS and compiler version
- The exact `glowget` command or library call you ran
- The full output (or a screenshot of the progress bar)
- Any relevant network details (URL, server type)

---

## 📄 License

`glowget` is released under the **MIT License** — see [LICENSE](LICENSE) for the full text.

```
MIT License

Copyright (c) 2026 ItzSevrus

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

---

## 👤 Author

**ItzSevrus**

- GitHub: [@ItzSevrus](https://github.com/ItzSevrus)
- Issues: [github.com/ItzSevrus/glowget/issues](https://github.com/ItzSevrus/glowget/issues)

---

<div align="center">

**Made with ⚡ and lots of ANSI escape codes.**

If you find glowget useful, consider leaving a ⭐ on GitHub!

</div>