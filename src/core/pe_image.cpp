#include "pe_image.h"
#include <algorithm>
#include <cstring>

std::optional<PeImage> PeImage::parse(const uint8_t* h, size_t len) {
    if (len < sizeof(IMAGE_DOS_HEADER)) return std::nullopt;
    auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(h);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0) return std::nullopt;
    size_t ntOff = static_cast<size_t>(dos->e_lfanew);
    // FileHeader and the optional header's Magic are at the same place in PE32 and PE32+.
    if (ntOff + sizeof(IMAGE_NT_HEADERS32) > len) return std::nullopt;
    auto nt32 = reinterpret_cast<const IMAGE_NT_HEADERS32*>(h + ntOff);
    if (nt32->Signature != IMAGE_NT_SIGNATURE) return std::nullopt;
    const IMAGE_FILE_HEADER& fh = nt32->FileHeader;
    PeImage img;
    if (nt32->OptionalHeader.Magic == IMAGE_NT_OPTIONAL_HDR64_MAGIC) {
        if (ntOff + sizeof(IMAGE_NT_HEADERS64) > len) return std::nullopt;
        auto nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(h + ntOff);
        img.is64_ = true;
        img.imageBase_ = nt->OptionalHeader.ImageBase;
        img.sizeOfImage_ = nt->OptionalHeader.SizeOfImage;
        img.sizeOfHeaders_ = nt->OptionalHeader.SizeOfHeaders;
    } else if (nt32->OptionalHeader.Magic == IMAGE_NT_OPTIONAL_HDR32_MAGIC) {
        img.imageBase_ = nt32->OptionalHeader.ImageBase;
        img.sizeOfImage_ = nt32->OptionalHeader.SizeOfImage;
        img.sizeOfHeaders_ = nt32->OptionalHeader.SizeOfHeaders;
    } else {
        return std::nullopt;
    }
    img.timestamp_ = fh.TimeDateStamp;
    size_t shOff = ntOff + offsetof(IMAGE_NT_HEADERS32, OptionalHeader) + fh.SizeOfOptionalHeader;
    for (int i = 0; i < fh.NumberOfSections; ++i) {
        size_t off = shOff + i * sizeof(IMAGE_SECTION_HEADER);
        if (off + sizeof(IMAGE_SECTION_HEADER) > len) return std::nullopt;
        auto sh = reinterpret_cast<const IMAGE_SECTION_HEADER*>(h + off);
        Section s;
        s.name.assign(reinterpret_cast<const char*>(sh->Name), strnlen(reinterpret_cast<const char*>(sh->Name), 8));
        s.va = sh->VirtualAddress;
        s.vsize = sh->Misc.VirtualSize;
        s.rawOffset = sh->PointerToRawData;
        s.rawSize = sh->SizeOfRawData;
        s.headerOffset = static_cast<uint32_t>(off);
        img.sections_.push_back(s);
    }
    return img;
}

std::optional<PeImage> PeImage::fromFile(const std::vector<uint8_t>& bytes) {
    auto img = parse(bytes.data(), bytes.size());
    if (!img || img->sizeOfImage_ == 0 || img->sizeOfHeaders_ > bytes.size()) return std::nullopt;
    auto buf = std::make_shared<std::vector<uint8_t>>(img->sizeOfImage_, uint8_t(0));
    std::memcpy(buf->data(), bytes.data(), img->sizeOfHeaders_);
    for (auto& s : img->sections_) {
        size_t n = std::min<size_t>(s.rawSize, s.vsize);
        if (s.rawOffset + n > bytes.size() || size_t(s.va) + n > buf->size()) return std::nullopt;
        std::memcpy(buf->data() + s.va, bytes.data() + s.rawOffset, n);
    }
    img->owned_ = buf;
    img->base_ = buf->data();
    return img;
}

std::optional<PeImage> PeImage::fromModule(HMODULE module) {
    if (!module) return std::nullopt;
    auto h = reinterpret_cast<const uint8_t*>(module);
    auto img = parse(h, 0x1000);
    if (!img) return std::nullopt;
    img->base_ = h;
    img->imageBase_ = reinterpret_cast<uint64_t>(module);  // pointers in a loaded image are relocated to this
    return img;
}

const Section* PeImage::section(std::string_view name) const {
    for (auto& s : sections_) if (s.name == name) return &s;
    return nullptr;
}

const Section* PeImage::sectionOfVa(uint64_t va) const {
    for (auto& s : sections_) if (inSection(va, &s)) return &s;
    return nullptr;
}

bool PeImage::inSection(uint64_t va, const Section* s) const {
    return s && va >= imageBase_ + s->va && va < imageBase_ + s->va + s->vsize;
}

const uint8_t* PeImage::atVa(uint64_t va) const {
    if (va < imageBase_) return nullptr;
    uint64_t rva = va - imageBase_;
    if (rva < sizeOfHeaders_) return base_ + rva;
    for (auto& s : sections_)
        if (rva >= s.va && rva < uint64_t(s.va) + s.vsize) return base_ + rva;
    return nullptr;
}

std::vector<uint64_t> PeImage::findAll(std::span<const uint8_t> needle, std::string_view name) const {
    std::vector<uint64_t> out;
    const Section* s = section(name);
    if (!s || needle.empty() || needle.size() > s->vsize) return out;
    const uint8_t* begin = base_ + s->va;
    const uint8_t* end = begin + s->vsize;
    for (auto it = std::search(begin, end, needle.begin(), needle.end()); it != end;
         it = std::search(it + 1, end, needle.begin(), needle.end()))
        out.push_back(imageBase_ + s->va + uint64_t(it - begin));
    return out;
}
