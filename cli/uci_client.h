#pragma once

#include <sys/types.h>
#include <string>

namespace adjourn {

struct SearchResult {
    bool ok = false;
    std::string error;
    std::string bestmove;
    int depth = 0;
    bool has_score = false;
    bool is_mate = false;
    int score_value = 0;
};

struct MemoryConfig {
    int ram_limit_mb = 512;
    long base_rss_kb = 0;
    long cli_rss_kb = 0;
    int hash_mb = 16;
    long final_rss_kb = 0;
    bool syzygy_enabled = false;
    int syzygy_files = 0;
};

struct SyzygyScan {
    bool usable = false;
    int valid_wdl = 0;
    int valid_dtz = 0;
    int invalid_files = 0;
};

class StdinReader {
   public:
    explicit StdinReader(int fd = 0);
    bool read_line(std::string& line);
    bool consume_ready_for_enter(bool& got_enter, bool& eof);
    int fd() const;

   private:
    int fd_;
    std::string buffer_;
};

long read_process_rss_kb(pid_t pid);

int derive_hash_mb(int ram_limit_mb,
                   long engine_base_rss_kb,
                   long cli_rss_kb,
                   int baseline_hash_mb = 1,
                   int safety_margin_mb = 16);

SyzygyScan scan_syzygy_directory(const std::string& path);

bool parse_info_line(const std::string& line,
                     int& depth,
                     bool& has_score,
                     bool& is_mate,
                     int& score_value,
                     bool& is_exact);

bool parse_bestmove_line(const std::string& line, std::string& bestmove);

class UciClient {
   public:
    UciClient() = default;
    ~UciClient();

    UciClient(const UciClient&) = delete;
    UciClient& operator=(const UciClient&) = delete;

    bool start(const std::string& engine_path,
               int ram_limit_mb,
               const std::string& eval_file_override,
               const std::string& syzygy_path,
               MemoryConfig& mem_out,
               std::string& error_out);

    SearchResult search(const std::string& fen, int movetime_ms, StdinReader* stop_reader);

    bool enforce_ram_limit();
    long current_engine_rss_kb() const;
    void stop();

   private:
    bool send_command(const std::string& cmd);
    bool read_engine_line(std::string& line, int timeout_ms);
    bool wait_for_token(const std::string& expected, int timeout_ms);

    pid_t pid_ = -1;
    int to_engine_fd_ = -1;
    int from_engine_fd_ = -1;
    std::string engine_buffer_;
    int ram_limit_mb_ = 512;
    int current_hash_mb_ = 16;
    bool syzygy_active_ = false;
};

}
