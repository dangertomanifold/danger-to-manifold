std::vector<uint8_t> Base64(const char* text) {
    std::vector<uint8_t> out; uint32_t bits = 0; int n = 0;
    for (; *text && *text != '='; text++) {
        const char c = *text; const int v = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : 63;
        bits = bits << 6 | uint32_t(v), n += 6;
        if (n >= 8) n -= 8, out.push_back(uint8_t(bits >> n & 255));
    }
    return out;
}
