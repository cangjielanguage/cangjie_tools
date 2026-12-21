// Copyright (c) Huawei Technologies Co., Ltd. 2025-2026. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0 
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

#include <fstream>
#include <limits>
#include <memory>
#include "Symbol/Elf.h"

static bool IsBoundsSafe(size_t bufSize, size_t offset, size_t count, size_t elemSize)
{
    if (elemSize == 0) {
        return false;
    }
    return offset <= bufSize && count <= (bufSize - offset) / elemSize;
}

std::vector<Symbol> Elf::ParseSymbols(const std::string &name)
{
    std::ifstream ifs(name, std::ifstream::binary);
    if (ifs.fail()) {
        return {};
    }

    ifs.seekg(0, ifs.end);
    const std::streamoff size = ifs.tellg();
    if (size < 0 || size > std::numeric_limits<std::streamsize>::max() ||
        static_cast<uintmax_t>(size) > std::numeric_limits<size_t>::max()) {
        fprintf(stderr, "error: Cannot determine '%s' file size.\n", name.c_str());
        return {};
    }
    ifs.seekg(0, ifs.beg);
    if (!ifs) {
        fprintf(stderr, "error: Cannot seek ELF file '%s'.\n", name.c_str());
        return {};
    }

    size_t buf_size = static_cast<size_t>(size);
    if (buf_size < sizeof(Ehdr)) {
        return {};
    }
    auto elf = std::make_unique<char[]>(buf_size);
    ifs.read(elf.get(), size);
    if (!ifs || ifs.gcount() != size) {
        fprintf(stderr, "error: Cannot read complete ELF file '%s'.\n", name.c_str());
        return {};
    }

    auto ehdr = (const Ehdr *)elf.get();
    if (!IsValidEhdr(ehdr)) {
        return {};
    }

    if (!IsBoundsSafe(buf_size, ehdr->shOff, ehdr->shNum, sizeof(Shdr))) {
        fprintf(stderr, "error: ELF section headers out of bounds in '%s'.\n", name.c_str());
        return {};
    }

    auto shdr = (const Shdr *)(elf.get() + ehdr->shOff);
    std::vector<Symbol> symbols;
    for (uint16_t i = 0; i < ehdr->shNum; i++) {
        if ((shdr[i].type != SYMTAB) && (shdr[i].type != DYNSYM)) {
            continue;
        }
        if (shdr[i].link >= ehdr->shNum) {
            continue;
        }
        if (shdr[i].entSize == 0) {
            continue;
        }
        if (!IsBoundsSafe(buf_size, shdr[shdr[i].link].offset, 1, 1)) {
            continue;
        }
        size_t symCount = shdr[i].size / shdr[i].entSize;
        if (!IsBoundsSafe(buf_size, shdr[i].offset, symCount, sizeof(Sym))) {
            continue;
        }
        auto strTab = elf.get() + shdr[shdr[i].link].offset;
        size_t strTabSize = buf_size - shdr[shdr[i].link].offset;
        auto sym = (const Sym *)(elf.get() + shdr[i].offset);
        for (size_t j = 0; j < symCount; j++) {
            if ((GetSymType(sym[j]) == FUNC) && (sym[j].value != 0) && (sym[j].size != 0)) {
                if (sym[j].name < strTabSize) {
                    symbols.push_back({sym[j].value, sym[j].size, &strTab[sym[j].name]});
                }
            }
        }
    }

    return symbols;
}

Elf::Type Elf::GetType(const std::string &name)
{
    std::ifstream ifs(name, std::ifstream::binary);
    if (ifs.fail()) {
        return Type::NONE;
    }

    Ehdr ehdr{};
    ifs.read(reinterpret_cast<char *>(&ehdr), sizeof(ehdr));
    if (!ifs || ifs.gcount() != static_cast<std::streamsize>(sizeof(ehdr)) || !IsValidEhdr(&ehdr) ||
        ehdr.type > static_cast<uint16_t>(Type::CORE)) {
        return Type::NONE;
    }
    return static_cast<Type>(ehdr.type);
}
