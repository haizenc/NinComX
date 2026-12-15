#pragma once
#include <cstdint>
#include <string>
#include <vector>

struct ZipEntry {
	std::string name;
	uint16_t method = 0;
	uint64_t csize = 0, usize = 0, offset = 0;
};

/** Reads the central directory of a ZIP / CBZ file without loading the archive. */
bool readZipIndex(const std::string& path, std::vector<ZipEntry>& out, std::string& err);
bool readZipEntry(const std::string& path, const ZipEntry& e, std::vector<uint8_t>& out, std::string& err);
