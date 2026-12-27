#include "arc/sanitize.hh"

#include "simd/kernels.hh"

namespace arc {

namespace {

bool is_invalid_filename_char(unsigned char c) {
    switch (c) {
    case '/':
    case '\\':
    case ':':
    case '*':
    case '?':
    case '"':
    case '<':
    case '>':
    case '|':
        return true;
    default:
        return c <= 0x1F;
    }
}

bool is_ascii_space(unsigned char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v';
}

std::string_view trim_matches(std::string_view s, bool (*pred)(unsigned char)) {
    while (!s.empty() && pred(static_cast<unsigned char>(s.front()))) s.remove_prefix(1);
    while (!s.empty() && pred(static_cast<unsigned char>(s.back()))) s.remove_suffix(1);
    return s;
}

} // namespace

std::string sanitize_filename(std::string_view name) {
    std::string sanitized(name.size(), '\0');
    {
        char* o = sanitized.data();
        std::size_t i = 0;
        if (const auto fn = detail::kernels().sanitize; fn && name.size() >= 128) i = fn(name.data(), name.size(), o);
        for (; i < name.size(); ++i) {
            const unsigned char c = static_cast<unsigned char>(name[i]);
            o[i] = is_invalid_filename_char(c) ? '_' : name[i];
        }
    }

    std::string_view trimmed = trim_matches(sanitized, is_ascii_space);
    trimmed = trim_matches(trimmed, [](unsigned char c) { return c == '.'; });
    trimmed = trim_matches(trimmed, [](unsigned char c) { return c == ' '; });

    if (trimmed.empty()) {
        return "unnamed";
    }
    // Cut in place: no second allocation.
    const std::size_t begin = static_cast<std::size_t>(trimmed.data() - sanitized.data());
    const std::size_t length = trimmed.size();
    sanitized.erase(0, begin);
    sanitized.resize(length);
    return sanitized;
}

} // namespace arc
