// A selection's positions between the app, which counts bytes of UTF-8, and the platform, which
// counts UTF-16 units. Included by the Apple and Windows hosts.
#pragma once
#include <cstddef>

// The bytes that the first `units` of `text` take in UTF-8 (`at(i)`: unit i, of `size`).
template <typename At>
static int ui_bytes_of_units(At at, size_t size, size_t units) {
    int bytes = 0;
    for (size_t i = 0; i < units && i < size; i++) {
        unsigned c = at(i);
        // Half a pair is two of its four bytes.
        bytes += c < 0x80 ? 1 : c < 0x800 || (c >= 0xD800 && c < 0xE000) ? 2 : 3;
    }
    return bytes;
}

// The units of `text` that its first `bytes` bytes are.
template <typename At>
static size_t ui_units_of_bytes(At at, size_t size, int bytes) {
    size_t i = 0;
    while (i < size && (bytes -= ui_bytes_of_units([&](size_t j) { return at(i + j); }, size - i, 1)) >= 0) i++;
    return i;
}
