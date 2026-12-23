// lsm ax (patch #2): the guest shell hands cua-driver exactly the arguments typed on the host.
#include "util.hpp"

#include <cstdio>
#include <string>
#include <vector>

int main() {
    const std::vector<std::string> args = {"call", "type_text", R"({"text":"it's $HOME `id` \"q\" *; & | \\ é"})",
                                           "", "two\nlines", "$(id)", "'", "''"};
    std::string want;
    for (const auto& a : args) want += "[" + a + "]";

    // sh -c is what sshd does with the command line it gets. zsh reads single quotes the same way.
    FILE* p = popen(lsm::lnx::remote_command("printf", [&] {
                        std::vector<std::string> v = {"[%s]"};
                        v.insert(v.end(), args.begin(), args.end());
                        return v;
                    }()).c_str(), "r");
    if (!p) return 1;
    std::string got;
    char buf[256];
    for (size_t n; (n = fread(buf, 1, sizeof buf, p)) > 0;) got.append(buf, n);
    if (pclose(p) != 0 || got != want) {
        std::fprintf(stderr, "FAIL\n  got:  %s\n  want: %s\n", got.c_str(), want.c_str());
        return 1;
    }
    return 0;
}
