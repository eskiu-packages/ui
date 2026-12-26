// host_fonts.inc: the font files an app ships. Part of host.cpp, which #includes it (one
// translation unit).

// A font file with its family named `family` (ASCII): GDI finds a font by a family of at most 31
// characters, and two files of one family (a family's weights) would be one font to it. Empty
// when it is not a TrueType or OpenType file.
static std::vector<uint8_t> renamedFont(const std::vector<uint8_t> &file, const std::string &family) {
    auto u16 = [&](size_t at) { return at + 2 <= file.size() ? (uint32_t)file[at] << 8 | file[at + 1] : 0u; };
    auto u32 = [&](size_t at) { return u16(at) << 16 | u16(at + 2); };
    if (file.size() < 12 || (u32(0) != 0x00010000 && u32(0) != 0x4F54544F && u32(0) != 0x74727565)) return {};
    size_t tables = u16(4), entry = 0;
    for (size_t i = 0; i < tables; i++) if (u32(12 + 16 * i) == 0x6E616D65) entry = 12 + 16 * i;
    if (!entry || 12 + 16 * tables > file.size()) return {};
    // A name table of its own: the family, the style, the unique name and the full name, for
    // Windows in English.
    std::vector<uint8_t> names, text;
    auto put = [&](uint32_t v) { names.push_back((uint8_t)(v >> 8)); names.push_back((uint8_t)v); };
    const std::pair<int, std::string> records[] = {{1, family}, {2, "Regular"}, {3, family}, {4, family}, {6, family}};
    put(0);
    put(5);
    put(6 + 12 * 5);
    for (auto &record : records) {
        put(3); put(1); put(0x409); put((uint32_t)record.first);
        put((uint32_t)record.second.size() * 2);
        put((uint32_t)text.size());
        for (char c : record.second) { text.push_back(0); text.push_back((uint8_t)c); }
    }
    names.insert(names.end(), text.begin(), text.end());
    size_t length = names.size();
    while (names.size() % 4) names.push_back(0);
    uint32_t sum = 0;
    for (size_t i = 0; i < names.size(); i += 4) sum += (uint32_t)names[i] << 24 | (uint32_t)names[i + 1] << 16 | (uint32_t)names[i + 2] << 8 | names[i + 3];
    std::vector<uint8_t> out = file;
    while (out.size() % 4) out.push_back(0);
    auto set = [&](size_t at, uint32_t v) { for (int i = 0; i < 4; i++) out[at + (size_t)i] = (uint8_t)(v >> (24 - 8 * i)); };
    set(entry + 4, sum);
    set(entry + 8, (uint32_t)out.size());
    set(entry + 12, (uint32_t)length);
    out.insert(out.end(), names.begin(), names.end());
    return out;
}

// A font file the app ships, added for this process under a family of its own; its name, or ""
// when it does not load.
static std::map<std::wstring, std::wstring> fontFamilies;
static std::wstring familyOf(const std::wstring &file) {
    auto found = fontFamilies.find(file);
    if (found != fontFamilies.end()) return found->second;
    std::wstring path = PathIsRelativeW(file.c_str()) ? exeDir + L"\\assets\\" + file : file, family;
    std::vector<uint8_t> bytes;
    if (FILE *f = _wfopen(path.c_str(), L"rb")) {
        uint8_t part[65536];
        for (size_t n; (n = fread(part, 1, sizeof part, f)) > 0;) bytes.insert(bytes.end(), part, part + n);
        fclose(f);
    }
    std::string name = "Eskiu UI " + std::to_string(fontFamilies.size() + 1);
    std::vector<uint8_t> font = renamedFont(bytes, name);
    DWORD added = 0;
    if (!font.empty() && AddFontMemResourceEx(font.data(), (DWORD)font.size(), nullptr, &added) && added) family = wide(name.c_str());
    if (family.empty()) fprintf(stderr, "ui: font %s did not load\n", narrow(file.c_str()).c_str());
    return fontFamilies[file] = family;
}
