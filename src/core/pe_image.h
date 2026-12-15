#pragma once
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>
#include <windows.h>

struct Section {
    std::string name;
    uint32_t va = 0;            // RVA
    uint32_t vsize = 0;
    uint32_t rawOffset = 0;     // file offset of section data
    uint32_t rawSize = 0;
    uint32_t headerOffset = 0;  // file offset of the section header
};

// A PE image laid out as it is in memory: either the live module, or an exe
// file mapped into a private buffer (used by tests and offline tools).
class PeImage {
public:
    static std::optional<PeImage> fromFile(const std::vector<uint8_t>& bytes);
    static std::optional<PeImage> fromModule(HMODULE module);

    uint64_t imageBase() const { return imageBase_; }
    bool is64() const { return is64_; }           // PE32+ (x64) vs PE32 (x86)
    size_t pointerSize() const { return is64_ ? 8 : 4; }
    uint32_t timestamp() const { return timestamp_; }
    const std::vector<Section>& sections() const { return sections_; }
    const Section* section(std::string_view name) const;
    const Section* sectionOfVa(uint64_t va) const;
    bool inSection(uint64_t va, const Section* s) const;
    // Pointer to the byte at va, or nullptr when va is outside the image.
    const uint8_t* atVa(uint64_t va) const;
    // VAs of every occurrence of needle inside the named section.
    std::vector<uint64_t> findAll(std::span<const uint8_t> needle, std::string_view section) const;

private:
    static std::optional<PeImage> parse(const uint8_t* headers, size_t headersLen);
    const uint8_t* base_ = nullptr;
    uint64_t imageBase_ = 0;
    uint32_t sizeOfImage_ = 0;
    uint32_t sizeOfHeaders_ = 0;
    uint32_t timestamp_ = 0;
    bool is64_ = false;
    std::vector<Section> sections_;
    std::shared_ptr<std::vector<uint8_t>> owned_;
};
