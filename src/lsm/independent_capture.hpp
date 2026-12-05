#pragma once

#include "util.hpp"

#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

namespace lsm::lnx {

enum class CaptureMode { DesktopCrop, Independent };
enum class WindowKind { Window, Dialog, Menu, Suggestion, Tooltip, Overlay };

struct CaptureFrame {
    uint32_t wid = 0;
    int w = 0, h = 0;
    size_t size = 0;
    bool compressed = false;

    bool parse(const std::string& header);
    bool decode(const std::string& data, std::vector<uint8_t>& pixels) const;
};

class CaptureConnection {
public:
    CaptureConnection() = default;
    ~CaptureConnection() { kill_proc(proc_); }
    CaptureConnection(const CaptureConnection&) = delete;
    CaptureConnection& operator=(const CaptureConnection&) = delete;

    bool connect(int port, bool video);
    bool send(const std::string& line);
    bool line(std::string& out, const std::atomic<bool>& running, int timeout, size_t max_size);
    bool payload(std::string& out, size_t size, const std::atomic<bool>& running, int timeout);

private:
    bool fill(const std::atomic<bool>& running, int64_t deadline);
    void compact();
    Proc proc_;
    std::string buffer_;
    size_t offset_ = 0;
};

int install_capture_helper(int port);

} // namespace lsm::lnx
