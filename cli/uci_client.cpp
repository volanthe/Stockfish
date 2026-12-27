#include "uci_client.h"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <poll.h>
#include <sstream>
#include <sys/wait.h>
#include <unistd.h>

namespace adjourn {

StdinReader::StdinReader(int fd) : fd_(fd) {}

int StdinReader::fd() const { return fd_; }

bool StdinReader::read_line(std::string& line) {
    for (;;) {
        auto pos = buffer_.find('\n');
        if (pos != std::string::npos) {
            line = buffer_.substr(0, pos);
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            buffer_.erase(0, pos + 1);
            return true;
        }
        char chunk[1024];
        ssize_t n = ::read(fd_, chunk, sizeof(chunk));
        if (n > 0) {
            buffer_.append(chunk, static_cast<size_t>(n));
            continue;
        }
        if (n < 0 && errno == EINTR)
            continue;
        if (!buffer_.empty()) {
            line = buffer_;
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            buffer_.clear();
            return true;
        }
        return false;
    }
}

bool StdinReader::consume_ready_for_enter(bool& got_enter, bool& eof) {
    got_enter = false;
    eof = false;
    char chunk[1024];
    ssize_t n = ::read(fd_, chunk, sizeof(chunk));
    if (n > 0) {
        buffer_.append(chunk, static_cast<size_t>(n));
        auto pos = buffer_.find('\n');
        if (pos != std::string::npos) {
            buffer_.erase(0, pos + 1);
            got_enter = true;
        }
        return true;
    }
    if (n == 0) {
        eof = true;
        return true;
    }
    if (errno == EINTR)
        return true;
    return false;
}

long read_process_rss_kb(pid_t pid) {
    if (pid <= 0)
        return -1;
    std::string status_path = "/proc/" + std::to_string(pid) + "/status";
    std::ifstream in(status_path);
    if (in) {
        std::string line;
        while (std::getline(in, line)) {
            if (line.rfind("VmRSS:", 0) == 0) {
                std::istringstream ss(line.substr(6));
                long kb = -1;
                if (ss >> kb)
                    return kb;
            }
        }
    }
    std::string statm_path = "/proc/" + std::to_string(pid) + "/statm";
    std::ifstream statm(statm_path);
    if (statm) {
        long size_pages = 0;
        long rss_pages = 0;
        if (statm >> size_pages >> rss_pages) {
            long page_kb = ::sysconf(_SC_PAGESIZE) / 1024L;
            if (page_kb > 0)
                return rss_pages * page_kb;
        }
    }
    return -1;
}

int derive_hash_mb(int ram_limit_mb,
                   long engine_base_rss_kb,
                   long cli_rss_kb,
                   int baseline_hash_mb,
                   int safety_margin_mb) {
    long total_limit_kb = static_cast<long>(ram_limit_mb) * 1024L;
    long non_hash_engine_kb = 0;
    if (engine_base_rss_kb > 0)
        non_hash_engine_kb = std::max(0L, engine_base_rss_kb - static_cast<long>(baseline_hash_mb) * 1024L);
    long cli_kb = std::max(0L, cli_rss_kb);
    long margin_kb = static_cast<long>(safety_margin_mb) * 1024L;
    long budget_kb = total_limit_kb - non_hash_engine_kb - cli_kb - margin_kb;
    int hash_mb = static_cast<int>(budget_kb / 1024L);
    return std::max(1, hash_mb);
}

bool parse_info_line(const std::string& line,
                     int& depth,
                     bool& has_score,
                     bool& is_mate,
                     int& score_value,
                     bool& is_exact) {
    std::istringstream ss(line);
    std::string tok;
    if (!(ss >> tok) || tok != "info")
        return false;

    int parsed_depth = 0;
    bool found_depth = false;
    bool found_score = false;
    bool parsed_mate = false;
    int parsed_score = 0;
    bool bound = false;

    while (ss >> tok) {
        if (tok == "string") {
            return false;
        } else if (tok == "depth") {
            if (ss >> parsed_depth)
                found_depth = true;
        } else if (tok == "score") {
            std::string kind;
            int val = 0;
            if (ss >> kind >> val) {
                if (kind == "cp") {
                    found_score = true;
                    parsed_mate = false;
                    parsed_score = val;
                } else if (kind == "mate") {
                    found_score = true;
                    parsed_mate = true;
                    parsed_score = val;
                }
            }
        } else if (tok == "lowerbound" || tok == "upperbound") {
            bound = true;
        }
    }

    if (!found_depth || !found_score)
        return false;

    depth = parsed_depth;
    has_score = true;
    is_mate = parsed_mate;
    score_value = parsed_score;
    is_exact = !bound;
    return true;
}

bool parse_bestmove_line(const std::string& line, std::string& bestmove) {
    std::istringstream ss(line);
    std::string tok;
    if (!(ss >> tok) || tok != "bestmove")
        return false;
    if (!(ss >> bestmove))
        return false;
    return true;
}

UciClient::~UciClient() { stop(); }

bool UciClient::send_command(const std::string& cmd) {
    if (to_engine_fd_ < 0)
        return false;
    std::string data = cmd + "\n";
    size_t sent = 0;
    while (sent < data.size()) {
        ssize_t n = ::write(to_engine_fd_, data.data() + sent, data.size() - sent);
        if (n > 0) {
            sent += static_cast<size_t>(n);
            continue;
        }
        if (n < 0 && errno == EINTR)
            continue;
        return false;
    }
    return true;
}

bool UciClient::read_engine_line(std::string& line, int timeout_ms) {
    for (;;) {
        auto pos = engine_buffer_.find('\n');
        if (pos != std::string::npos) {
            line = engine_buffer_.substr(0, pos);
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            engine_buffer_.erase(0, pos + 1);
            return true;
        }

        struct pollfd pfd;
        pfd.fd = from_engine_fd_;
        pfd.events = POLLIN;
        pfd.revents = 0;
        int pr = ::poll(&pfd, 1, timeout_ms);
        if (pr < 0) {
            if (errno == EINTR)
                continue;
            return false;
        }
        if (pr == 0)
            return false;

        char chunk[4096];
        ssize_t n = ::read(from_engine_fd_, chunk, sizeof(chunk));
        if (n > 0) {
            engine_buffer_.append(chunk, static_cast<size_t>(n));
            continue;
        }
        if (n < 0 && errno == EINTR)
            continue;
        if (!engine_buffer_.empty()) {
            line = engine_buffer_;
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            engine_buffer_.clear();
            return true;
        }
        return false;
    }
}

bool UciClient::wait_for_token(const std::string& expected, int timeout_ms) {
    std::string line;
    while (read_engine_line(line, timeout_ms)) {
        if (line == expected)
            return true;
    }
    return false;
}

bool UciClient::start(const std::string& engine_path,
                      int ram_limit_mb,
                      const std::string& eval_file_override,
                      MemoryConfig& mem_out,
                      std::string& error_out) {
    stop();
    std::signal(SIGPIPE, SIG_IGN);

    int in_pipe[2] = {-1, -1};
    int out_pipe[2] = {-1, -1};
    if (::pipe(in_pipe) != 0 || ::pipe(out_pipe) != 0) {
        if (in_pipe[0] >= 0) ::close(in_pipe[0]);
        if (in_pipe[1] >= 0) ::close(in_pipe[1]);
        if (out_pipe[0] >= 0) ::close(out_pipe[0]);
        if (out_pipe[1] >= 0) ::close(out_pipe[1]);
        error_out = "Failed to create pipes for engine process.";
        return false;
    }

    pid_t pid = ::fork();
    if (pid < 0) {
        ::close(in_pipe[0]);
        ::close(in_pipe[1]);
        ::close(out_pipe[0]);
        ::close(out_pipe[1]);
        error_out = "Failed to fork engine process.";
        return false;
    }

    if (pid == 0) {
        ::dup2(in_pipe[0], STDIN_FILENO);
        ::dup2(out_pipe[1], STDOUT_FILENO);
        ::dup2(out_pipe[1], STDERR_FILENO);
        ::close(in_pipe[0]);
        ::close(in_pipe[1]);
        ::close(out_pipe[0]);
        ::close(out_pipe[1]);
        char* argv[] = {const_cast<char*>(engine_path.c_str()), nullptr};
        ::execvp(engine_path.c_str(), argv);
        ::_exit(127);
    }

    ::close(in_pipe[0]);
    ::close(out_pipe[1]);
    pid_ = pid;
    to_engine_fd_ = in_pipe[1];
    from_engine_fd_ = out_pipe[0];
    engine_buffer_.clear();

    if (!send_command("uci") || !wait_for_token("uciok", 15000)) {
        error_out = "Engine failed to respond to uci.";
        stop();
        return false;
    }

    if (!eval_file_override.empty()) {
        if (!send_command("setoption name EvalFile value " + eval_file_override)) {
            error_out = "Failed to set EvalFile option.";
            stop();
            return false;
        }
    }

    if (!send_command("setoption name Hash value 1")
        || !send_command("isready")
        || !wait_for_token("readyok", 15000)) {
        error_out = "Engine failed to initialize with baseline Hash.";
        stop();
        return false;
    }

    long base_rss = read_process_rss_kb(pid_);
    long cli_rss = read_process_rss_kb(::getpid());
    int hash_mb = derive_hash_mb(ram_limit_mb, base_rss, cli_rss, 1, 16);

    if (!send_command("setoption name Hash value " + std::to_string(hash_mb))
        || !send_command("isready")
        || !wait_for_token("readyok", 15000)) {
        error_out = "Engine failed to apply derived Hash.";
        stop();
        return false;
    }

    long final_rss = read_process_rss_kb(pid_);
    cli_rss = read_process_rss_kb(::getpid());
    const long limit_kb = static_cast<long>(ram_limit_mb) * 1024L;

    for (int attempt = 0; attempt < 3; ++attempt) {
        if (final_rss <= 0 || final_rss + std::max(0L, cli_rss) <= limit_kb || hash_mb <= 1)
            break;
        long excess_kb = final_rss + std::max(0L, cli_rss) - limit_kb;
        int reduce_mb = static_cast<int>((excess_kb + 1023L) / 1024L) + 4;
        hash_mb = std::max(1, hash_mb - reduce_mb);
        if (!send_command("setoption name Hash value " + std::to_string(hash_mb))
            || !send_command("isready")
            || !wait_for_token("readyok", 15000)) {
            error_out = "Engine failed while adjusting Hash within RAM limit.";
            stop();
            return false;
        }
        final_rss = read_process_rss_kb(pid_);
        cli_rss = read_process_rss_kb(::getpid());
    }

    mem_out.ram_limit_mb = ram_limit_mb;
    mem_out.base_rss_kb = base_rss;
    mem_out.cli_rss_kb = cli_rss;
    mem_out.hash_mb = hash_mb;
    mem_out.final_rss_kb = final_rss;
    return true;
}

SearchResult UciClient::search(const std::string& fen, int movetime_ms, StdinReader* stop_reader) {
    SearchResult res;
    if (pid_ <= 0) {
        res.error = "Engine is not running.";
        return res;
    }

    if (!send_command("position fen " + fen)) {
        res.error = "Failed to send position to engine.";
        return res;
    }

    std::string go_cmd = movetime_ms > 0
        ? ("go movetime " + std::to_string(movetime_ms))
        : std::string("go infinite");
    if (!send_command(go_cmd)) {
        res.error = "Failed to start search.";
        return res;
    }

    bool stop_sent = (movetime_ms > 0 || stop_reader == nullptr);
    bool has_exact = false;

    for (;;) {
        while (true) {
            auto pos = engine_buffer_.find('\n');
            if (pos == std::string::npos)
                break;
            std::string line = engine_buffer_.substr(0, pos);
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            engine_buffer_.erase(0, pos + 1);

            int d = 0;
            bool hs = false;
            bool im = false;
            int sv = 0;
            bool ex = false;
            if (parse_info_line(line, d, hs, im, sv, ex)) {
                if (ex || !has_exact) {
                    res.depth = d;
                    res.has_score = hs;
                    res.is_mate = im;
                    res.score_value = sv;
                    if (ex)
                        has_exact = true;
                }
            } else {
                std::string bm;
                if (parse_bestmove_line(line, bm)) {
                    res.ok = true;
                    res.bestmove = bm;
                    return res;
                }
            }
        }

        struct pollfd pfds[2];
        nfds_t nfds = 1;
        pfds[0].fd = from_engine_fd_;
        pfds[0].events = POLLIN;
        pfds[0].revents = 0;

        if (!stop_sent && stop_reader != nullptr) {
            pfds[1].fd = stop_reader->fd();
            pfds[1].events = POLLIN;
            pfds[1].revents = 0;
            nfds = 2;
        }

        int pr = ::poll(pfds, nfds, -1);
        if (pr < 0) {
            if (errno == EINTR)
                continue;
            res.error = "Poll failed while waiting for engine.";
            return res;
        }

        if (nfds == 2 && (pfds[1].revents & (POLLIN | POLLHUP | POLLERR))) {
            bool got_enter = false;
            bool eof = false;
            stop_reader->consume_ready_for_enter(got_enter, eof);
            if (got_enter || eof) {
                send_command("stop");
                stop_sent = true;
            }
        }

        if (pfds[0].revents & (POLLIN | POLLHUP | POLLERR)) {
            char chunk[4096];
            ssize_t n = ::read(from_engine_fd_, chunk, sizeof(chunk));
            if (n > 0) {
                engine_buffer_.append(chunk, static_cast<size_t>(n));
            } else if (n == 0) {
                res.error = "Engine terminated before returning bestmove.";
                return res;
            } else if (errno != EINTR) {
                res.error = "Error reading from engine.";
                return res;
            }
        }
    }
}

long UciClient::current_engine_rss_kb() const { return read_process_rss_kb(pid_); }

void UciClient::stop() {
    if (to_engine_fd_ >= 0) {
        send_command("quit");
        ::close(to_engine_fd_);
        to_engine_fd_ = -1;
    }
    if (from_engine_fd_ >= 0) {
        ::close(from_engine_fd_);
        from_engine_fd_ = -1;
    }
    if (pid_ > 0) {
        int status = 0;
        for (int i = 0; i < 20; ++i) {
            pid_t w = ::waitpid(pid_, &status, WNOHANG);
            if (w == pid_ || w < 0) {
                pid_ = -1;
                return;
            }
            ::usleep(10000);
        }
        ::kill(pid_, SIGTERM);
        ::waitpid(pid_, &status, 0);
        pid_ = -1;
    }
}

}
