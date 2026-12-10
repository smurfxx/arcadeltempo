// TAF archives and resource lookup.
#pragma once

#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "bytes.h"

struct SDL_RWops;

struct TafEntry {
    std::string name;  // upper case, e.g. "11ARO"
    uint32_t offset;   // absolute
    uint32_t size;
};

class TafArchive {
public:
    ~TafArchive();
    bool open(const std::string& path);
    bool has(const std::string& name) const { return index_.count(name) != 0; }
    // Reads an entry and unpacks it if it is FA57F00D compressed.
    bool read(const std::string& name, Bytes& out) const;
    const std::vector<TafEntry>& entries() const { return entries_; }

private:
    SDL_RWops* rw_ = nullptr;
    std::vector<TafEntry> entries_;
    std::unordered_map<std::string, size_t> index_;
};

using ArchiveList = std::vector<std::string>;
extern const ArchiveList kRoomArchives;    // AOT1..AOT8: backgrounds, objects, animations
extern const ArchiveList kRoom3DArchives;  // AOT31..AOT34: room 3D data

class Resources {
public:
    // root: the game folder (the one with AOTS.TAF).
    bool open(const std::string& root, std::string& err);
    bool get(const std::string& archive, const std::string& name, Bytes& out) const;
    bool find(const std::string& name, const ArchiveList& archives, Bytes& out) const;
    // NAME, NAME1, NAME2... concatenated (large entries are split in parts).
    Bytes blob(const std::string& name, const ArchiveList& archives) const;
    const TafArchive* archive(const std::string& name) const;

private:
    std::map<std::string, std::unique_ptr<TafArchive>> arcs_;
};
