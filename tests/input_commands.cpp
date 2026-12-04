// input_commands(): queued input becomes input-send-event commands. QEMU applies one command as a
// single report, so a key or button must never appear twice in one command (a press and release
// would cancel out), and runs of pointer moves collapse to the last one.
#include "qmp.hpp"

#include <cstdio>
#include <random>
#include <set>
#include <string>
#include <vector>

using lsm::lnx::input_commands;

namespace {

int failures = 0;

void check(bool ok, const std::string& what) {
    if (!ok) { std::fprintf(stderr, "FAIL: %s\n", what.c_str()); ++failures; }
}

// The same strings Streamer queues (streamer.cpp: key_ev, btn_ev, queue_abs).
std::string key(const std::string& q, bool down) {
    return std::string("E{\"type\":\"key\",\"data\":{\"down\":") + (down ? "true" : "false") +
           ",\"key\":{\"type\":\"qcode\",\"data\":\"" + q + "\"}}}";
}
std::string btn(const std::string& b, bool down) {
    return std::string("E{\"type\":\"btn\",\"data\":{\"down\":") + (down ? "true" : "false") + ",\"button\":\"" + b + "\"}}";
}
std::string move(int x, int y) {
    return "M{\"type\":\"abs\",\"data\":{\"axis\":\"x\",\"value\":" + std::to_string(x) +
           "}},{\"type\":\"abs\",\"data\":{\"axis\":\"y\",\"value\":" + std::to_string(y) + "}}";
}

std::string body(const std::string& e) { return e.substr(1); }
std::string join(const std::vector<std::string>& es) {
    std::string s;
    for (auto& e : es) s += (s.empty() ? "" : ",") + body(e);
    return s;
}

void expect(const std::vector<std::string>& in, const std::vector<std::vector<std::string>>& want, const std::string& name) {
    auto got = input_commands(in);
    std::vector<std::string> w;
    for (auto& c : want) w.push_back(join(c));
    check(got == w, name);
    if (got != w) {
        for (auto& c : got) std::fprintf(stderr, "  got:  [%s]\n", c.c_str());
        for (auto& c : w) std::fprintf(stderr, "  want: [%s]\n", c.c_str());
    }
}

// The key or button an event's JSON targets, or "" for a pointer move.
std::string target(const std::string& json) {
    if (auto p = json.find("\"button\":\""); p != std::string::npos) return json.substr(p, json.find('"', p + 10) - p);
    if (auto p = json.find("\"qcode\",\"data\":\""); p != std::string::npos) return json.substr(p, json.find('"', p + 16) - p);
    return {};
}

// Splits a command's event list back into events (each starts with {"type":).
std::vector<std::string> events_of(const std::string& cmd) {
    std::vector<std::string> out;
    size_t at = 0;
    while (at < cmd.size()) {
        size_t next = cmd.find(",{\"type\":", at + 1);
        out.push_back(cmd.substr(at, next == std::string::npos ? std::string::npos : next - at));
        if (next == std::string::npos) break;
        at = next + 1;
    }
    return out;
}

} // namespace

int main() {
    expect({}, {}, "nothing queued, no command");
    expect({key("a", true), key("a", false)}, {{key("a", true)}, {key("a", false)}},
           "a tap is two commands");
    expect({key("shift", true), key("a", true), key("a", false), key("shift", false)},
           {{key("shift", true), key("a", true)}, {key("a", false), key("shift", false)}},
           "shift+a: downs together, ups together");
    expect({key("a", true), key("b", true), key("a", false), key("b", false)},
           {{key("a", true), key("b", true)}, {key("a", false), key("b", false)}},
           "overlapping keys");
    expect({move(1, 1), move(2, 2), move(3, 3)}, {{move(3, 3)}}, "moves collapse to the last");
    expect({move(1, 1), btn("left", true), move(2, 2), move(3, 3), btn("left", false)},
           {{move(1, 1), btn("left", true), move(3, 3)}, {btn("left", false)}},
           "a drag keeps the move before each button event");
    expect({btn("left", true), btn("left", false), btn("left", true), btn("left", false)},
           {{btn("left", true)}, {btn("left", false)}, {btn("left", true)}, {btn("left", false)}},
           "a double click is four commands");
    expect({btn("wheel-up", true), btn("wheel-up", false)}, {{btn("wheel-up", true)}, {btn("wheel-up", false)}},
           "a wheel step");
    expect({key("a", true), btn("left", true)}, {{key("a", true), btn("left", true)}},
           "a key and a button share a command");
    // qcodes that are prefixes of each other are different keys.
    expect({key("shift", true), key("shift_r", true)}, {{key("shift", true), key("shift_r", true)}},
           "shift and shift_r are different keys");

    // Fuzz: random input against the invariants, with the strings Streamer makes.
    std::mt19937 rng(1234);
    const std::vector<std::string> keys{"a", "b", "shift", "shift_r", "ctrl", "ret", "spc", "1"};
    const std::vector<std::string> buttons{"left", "right", "middle", "wheel-up", "wheel-down"};
    for (int round = 0; round < 20000; ++round) {
        std::vector<std::string> in;
        const int n = static_cast<int>(rng() % 40);
        for (int i = 0; i < n; ++i) {
            switch (rng() % 3) {
                case 0: in.push_back(key(keys[rng() % keys.size()], rng() % 2)); break;
                case 1: in.push_back(btn(buttons[rng() % buttons.size()], rng() % 2)); break;
                default: in.push_back(move(static_cast<int>(rng() % 32768), static_cast<int>(rng() % 32768)));
            }
        }
        // What must come out, in order: every event, minus a move followed by another move.
        std::vector<std::string> want;
        for (size_t i = 0; i < in.size(); ++i)
            if (!(in[i][0] == 'M' && i + 1 < in.size() && in[i + 1][0] == 'M')) want.push_back(body(in[i]));
        std::vector<std::string> got;
        bool unique = true, nonempty = true;
        for (const std::string& cmd : input_commands(in)) {
            nonempty &= !cmd.empty();
            std::set<std::string> seen;
            for (const std::string& ev : events_of(cmd)) {
                got.push_back(ev);
                if (std::string t = target(ev); !t.empty()) unique &= seen.insert(t).second;
            }
        }
        // A move is two events (x and y) in one queued string: compare the joined text.
        std::string w, gj;
        for (auto& e : want) w += (w.empty() ? "" : ",") + e;
        for (auto& e : got) gj += (gj.empty() ? "" : ",") + e;
        check(w == gj, "fuzz round " + std::to_string(round) + ": events lost, added or reordered");
        check(unique, "fuzz round " + std::to_string(round) + ": a key or button twice in one command");
        check(nonempty, "fuzz round " + std::to_string(round) + ": an empty command");
        if (failures > 5) break;
    }

    if (failures) { std::fprintf(stderr, "%d failure(s)\n", failures); return 1; }
    std::puts("input_commands: all checks passed (10 cases, 20000 fuzz rounds)");
    return 0;
}
