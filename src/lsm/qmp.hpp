#pragma once
// QMP over QEMU's unix sockets (POSIX port of wsm-core's QmpUnixClient / QmpSession).
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace wsm::lnx {

// One connection per call: connect, greeting, qmp_capabilities, command.
class QmpClient {
public:
    explicit QmpClient(std::string socket_path) : path_(std::move(socket_path)) {}
    bool execute(const std::string& json_cmd, std::string& response, uint32_t timeout_ms = 3000) const;
    bool alive() const;   // query-status answers
    // Screen as RGB (3 bytes per pixel), through a PPM screendump into tmp_ppm.
    bool screendump(const std::string& tmp_ppm, std::vector<uint8_t>& rgb, int& w, int& h) const;
    bool click(int abs_x_32k, int abs_y_32k, const std::string& button = "left") const;
    bool key(const std::string& qcode) const { return combo({qcode}, 30); }
    bool combo(const std::vector<std::string>& qcodes, uint32_t hold_ms = 30) const;
    bool key_events(bool down, const std::vector<std::string>& qcodes) const;
    // Types printable ASCII (plus \n and \t) as US-layout key presses.
    bool type_text(const std::string& text, uint32_t hold_ms = 20, uint32_t gap_ms = 45) const;

private:
    std::string path_;
};

// One connection held open for many commands. QEMU serves one client per QMP socket, so a
// session needs a socket of its own; without it, calls fall back to a QmpClient on `fallback`.
class QmpSession {
public:
    QmpSession(std::string own_socket, std::string fallback_socket);
    ~QmpSession();
    QmpSession(const QmpSession&) = delete;
    QmpSession& operator=(const QmpSession&) = delete;
    bool execute(const std::string& json_cmd, std::string& response, uint32_t timeout_ms = 3000);
    void close();

private:
    bool connect_locked(uint32_t timeout_ms);
    bool read_line_locked(std::string& line);
    std::string own_, fallback_;
    int sock_ = -1;
    std::string buf_;
    int64_t retry_after_ms_ = 0;
    std::mutex mu_;
};

std::string key_event_cmd(const std::vector<std::pair<std::string, bool>>& events);
bool read_ppm(const std::string& path, std::vector<uint8_t>& rgb, int& w, int& h);

} // namespace wsm::lnx
