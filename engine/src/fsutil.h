// File names of the game, found whatever their case: on Linux a CD or a copied folder may show
// "aot.ex_" or "Aots.taf" where DOS and Windows saw AOT.EX_ and AOTS.TAF.
#pragma once

#include <cctype>
#include <filesystem>
#include <string>

inline std::string findFileNoCase(const std::string& dir, const std::string& name) {
    namespace fs = std::filesystem;
    const fs::path exact = fs::path(dir.empty() ? "." : dir) / name;
    std::error_code ec;
    if (fs::is_regular_file(exact, ec)) return exact.string();
    auto upper = [](std::string s) {
        for (char& c : s) c = char(std::toupper(static_cast<unsigned char>(c)));
        return s;
    };
    const std::string want = upper(name);
    for (const auto& e : fs::directory_iterator(dir.empty() ? "." : dir, ec))
        if (e.is_regular_file(ec) && upper(e.path().filename().string()) == want) return e.path().string();
    return exact.string();  // not found: the caller reports it with the expected name
}
