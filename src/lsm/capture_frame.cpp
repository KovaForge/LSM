#include "independent_capture.hpp"

#include <lz4.h>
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

} // namespace lsm::lnx
