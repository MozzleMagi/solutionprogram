#pragma once
#include <filesystem>
#include <memory>
#include <string>
#include <vector>
#include <unordered_map>
#include <miniz.h>
#include <nlohmann/json.hpp>

using Json = nlohmann::ordered_json;
struct Entry { std::string path; uint64_t size; unsigned index; };
struct Item {
    std::string name, logical, category, metadata;
    int parent = -1, file = -1;
    std::vector<int> relatedParents; // Explicit additional owners, e.g. both ends of a relationship.
};
class Archive {
    mz_zip_archive zip{};
    FILE* stream = nullptr;
public:
    std::vector<Entry> entries;
    explicit Archive(const std::filesystem::path& path);
    ~Archive();
    Archive(const Archive&) = delete;
    std::string read(int index, uint64_t max = 64ull * 1024 * 1024);
    int find(std::string path) const;
};
struct Solution {
    std::unique_ptr<Archive> archive;
    std::vector<Item> items;
    std::vector<std::string> warnings;
    std::string name, version, managed;
    explicit Solution(const std::filesystem::path& path);
    std::string details(int id);
    Json flow(int id);
    int add(Item item);
    void parseCustomizations(const std::string& xml);
    void parseManifest(const std::string& xml);
    void indexFiles();
    void linkOwners();
    bool inScope(int id, int owner) const;
    bool hasChildren(int owner) const;
    std::vector<std::string> childCategories(int owner) const;
};
std::string lower(std::string s);
std::string prettyJson(const Json& j);
const Json* definition(const Json& j);
std::string jsonText(const Json& j, const std::string& key, const std::string& fallback = "");
