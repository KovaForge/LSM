#include "independent_capture.hpp"

#include <lz4.h>

#include <cstdlib>
#include <iostream>

using lsm::lnx::CaptureFrame;

static void check(bool passed, const char* message) {
    if (!passed) {
        std::cerr << message << '\n';
        std::exit(1);
    }
}

int main() {
    CaptureFrame frame;
    std::vector<uint8_t> pixels;
    check(frame.parse("F 42 1 1 0 4"), "one tightly packed BGRA pixel");
    check(frame.decode(std::string("\x0a\x00\x57\xff", 4), pixels) &&
          pixels == std::vector<uint8_t>{10, 0, 87, 255}, "raw pixels preserve zeroes, line breaks and alpha");

    const std::string raw(64, '\x17');
    std::string compressed(LZ4_compressBound(raw.size()), '\0');
    int size = LZ4_compress_default(raw.data(), compressed.data(), raw.size(), compressed.size());
    check(size > 0, "test fixture compresses");
    compressed.resize(size);
    check(frame.parse("F 42 4 4 1 " + std::to_string(size)) && frame.decode(compressed, pixels) &&
          pixels == std::vector<uint8_t>(64, 0x17), "raw LZ4 block decodes to BGRA frame");
    check(!frame.decode(compressed.substr(1), pixels), "truncated frame rejected");
    check(frame.parse("F 42 4 5 1 " + std::to_string(size)) && !frame.decode(compressed, pixels),
          "decompressed size must match the declared dimensions");

    for (const char* invalid : {
        "F 0 1 1 0 4", "F 42 1 1 0 3", "F 42 1 1 1 5", "F 42 -1 1 0 4",
        "F 42 4097 1 0 16388", "F 42 1 1 2 4", "F 42 1 1 0 -4", "F 42 1 1 0 4 extra"
    }) check(!frame.parse(invalid), invalid);
}
