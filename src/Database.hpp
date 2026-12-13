#pragma once
#include "Analysis.hpp"
#include <filesystem>

namespace lens {
class Database {
public:
    std::vector<Entry> entries;
    bool load(std::filesystem::path const& file);
    bool save(std::filesystem::path const& file) const;
    Entry* find(std::string const& key);
    void upsert(Entry entry);
};
}
