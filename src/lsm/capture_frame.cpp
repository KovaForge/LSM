#include "independent_capture.hpp"

#include <lz4.h>
#include <cstring>
#include <sstream>

namespace lsm::lnx {
namespace {
constexpr int kMaxDimension = 4096;
}

bool CaptureFrame::parse(const std::string& header) {
    std::istringstream input(header);
    char type;
    int codec;
    std::string tail;
    if (!(input >> type >> wid >> w >> h >> codec >> size) || input >> tail ||
        type != 'F' || !wid || w < 1 || h < 1 || w > kMaxDimension || h > kMaxDimension ||
        codec < 0 || codec > 1 || !size) return false;
    compressed = codec != 0;
    const auto raw = size_t(w) * h * 4;
    return compressed ? size < raw : size == raw;
}

bool CaptureFrame::decode(const std::string& data, std::vector<uint8_t>& pixels) const {
    if (data.size() != size) return false;
    if (!compressed) {
        pixels.assign(data.begin(), data.end());
        return true;
    }
    const int raw = w * h * 4;
    pixels.resize(raw);
    return LZ4_decompress_safe(data.data(), reinterpret_cast<char*>(pixels.data()), static_cast<int>(size), raw) == raw;
}

bool RegionFrame::parse(const std::string& header) {
    std::istringstream input(header);
    char type;
    std::string tail;
    if (!(input >> type >> wid >> w >> h >> count) || input >> tail || type != 'R' || !wid ||
        w < 1 || h < 1 || w > kMaxDimension || h > kMaxDimension || count < 0 || count > 16) return false;
    return true;
}

bool CaptureRegion::parse(const std::string& line, int frame_w, int frame_h) {
    std::istringstream input(line);
    int codec;
    std::string tail;
    if (!(input >> x >> y >> w >> h >> codec >> size) || input >> tail || x < 0 || y < 0 || w < 1 || h < 1 ||
        x > frame_w - w || y > frame_h - h || codec < 0 || codec > 1 || !size) return false;
    compressed = codec != 0;
    const auto raw = size_t(w) * h * 4;
    return compressed ? size < raw : size == raw;
}

bool CaptureRegion::decode(const std::string& data, uint8_t* out) const {
    if (data.size() != size) return false;
    const int raw = w * h * 4;
    if (!compressed) {
        std::memcpy(out, data.data(), size);
        return true;
    }
    return LZ4_decompress_safe(data.data(), reinterpret_cast<char*>(out), static_cast<int>(size), raw) == raw;
}

} // namespace lsm::lnx
