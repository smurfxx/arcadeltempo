#include "archive.h"

#include <SDL.h>

#include <cctype>

#include "unpack.h"

const ArchiveList kRoomArchives = {"AOT1", "AOT2", "AOT3", "AOT4", "AOT5", "AOT6", "AOT7", "AOT8"};
const ArchiveList kRoom3DArchives = {"AOT31", "AOT32", "AOT33", "AOT34"};

// The game ships a fixed set of archives; listing them avoids directory scans
// (not available for Android assets).
static const char* kArchiveNames[] = {"AOTS", "AOT0", "AOT1", "AOT2",  "AOT3",  "AOT4",  "AOT5", "AOT6",
                                      "AOT7", "AOT8", "AOT31", "AOT32", "AOT33", "AOT34", "SMP"};

TafArchive::~TafArchive() {
    if (rw_) SDL_RWclose(rw_);
}

bool TafArchive::open(const std::string& path) {
    rw_ = SDL_RWFromFile(path.c_str(), "rb");
    if (!rw_) return false;
    uint8_t buf[4];
    if (SDL_RWread(rw_, buf, 4, 1) != 1) return false;
    const uint32_t indexSize = rd32(buf);
    Bytes index(indexSize);
    if (indexSize && SDL_RWread(rw_, index.data(), indexSize, 1) != 1) return false;
    const uint32_t base = 4 + indexSize;
    for (uint32_t i = 0; i + 24 <= indexSize; i += 24) {
        const uint8_t* e = &index[i];
        std::string name;
        for (int k = 0; k < 8 && e[k]; k++) name += char(std::toupper(e[k]));
        while (!name.empty() && name.back() == ' ') name.pop_back();
        index_[name] = entries_.size();
        entries_.push_back({name, base + rd32(e + 16), rd32(e + 20)});
    }
    return true;
}

bool TafArchive::read(const std::string& name, Bytes& out) const {
    auto it = index_.find(name);
    if (it == index_.end()) return false;
    const TafEntry& e = entries_[it->second];
    Bytes raw(e.size);
    if (SDL_RWseek(rw_, e.offset, RW_SEEK_SET) < 0) return false;
    if (e.size && SDL_RWread(rw_, raw.data(), e.size, 1) != 1) return false;
    if (isPacked(raw)) return unpack(raw, out);
    out = std::move(raw);
    return true;
}

bool Resources::open(const std::string& root, std::string& err) {
    std::string dir = root;
    if (!dir.empty() && dir.back() != '/' && dir.back() != '\\') dir += '/';
    for (const char* n : kArchiveNames) {
        auto a = std::make_unique<TafArchive>();
        if (a->open(dir + n + ".TAF")) arcs_[n] = std::move(a);
    }
    if (!arcs_.count("AOTS") || !arcs_.count("AOT0")) {
        err = "AOTS.TAF / AOT0.TAF non trovati in '" + root + "'";
        return false;
    }
    return true;
}

const TafArchive* Resources::archive(const std::string& name) const {
    auto it = arcs_.find(name);
    return it == arcs_.end() ? nullptr : it->second.get();
}

bool Resources::get(const std::string& archive, const std::string& name, Bytes& out) const {
    const TafArchive* a = this->archive(archive);
    return a && a->read(name, out);
}

bool Resources::find(const std::string& name, const ArchiveList& archives, Bytes& out) const {
    for (const auto& a : archives)
        if (get(a, name, out)) return true;
    return false;
}

Bytes Resources::blob(const std::string& name, const ArchiveList& archives) const {
    Bytes all, part;
    if (find(name, archives, part)) all = part;
    for (int i = 1; i < 20; i++) {
        if (!find(name + std::to_string(i), archives, part)) break;
        all.insert(all.end(), part.begin(), part.end());
    }
    return all;
}
