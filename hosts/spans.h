// A RichText's runs (string prop 10, src/core/wire.esk), read by the native hosts.
#pragma once
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

struct UiSpan {
    bool italic, underline, strike;
    // RGBA, 0: the text's.
    int color, background;
    // Points, 0: the text's.
    int size, weight;
    // Points between letters, 0: the text's.
    double spacing;
    std::string font, link, text;
};

inline std::vector<UiSpan> ui_spans(const char *runs) {
    std::vector<UiSpan> spans;
    std::string all = runs ? runs : "";
    for (size_t at = 0; at < all.size();) {
        size_t end = all.find('\x1e', at);
        if (end == std::string::npos) break;
        std::string part[4];
        size_t from = at;
        for (int i = 0; i < 4; i++) {
            size_t to = i < 3 ? all.find('\x1f', from) : end;
            if (to == std::string::npos || to > end) return spans;
            part[i] = all.substr(from, to - from);
            from = to + 1;
        }
        int n[6] = {0, 0, 0, 0, 0, 0};
        const char *p = part[0].c_str();
        for (int &value : n) {
            char *next;
            value = (int)std::strtol(p, &next, 10);
            p = *next == ',' ? next + 1 : next;
        }
        spans.push_back({(n[0] & 1) != 0, (n[0] & 2) != 0, (n[0] & 4) != 0, n[1], n[2], n[3], n[4], n[5] / 1000.0,
                         part[1], part[2], part[3]});
        at = end + 1;
    }
    return spans;
}
