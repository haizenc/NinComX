#include "i18n.h"
#include "arc.h"
#include "platform.h"
#include <archive.h>
#include <archive_entry.h>
#include <cstdlib>

ArcReader::~ArcReader() { closeArc(); }

void ArcReader::closeArc() {
	if (a) archive_read_free(a);
	a = nullptr;
	pos = -1;
	hdr = false;
}

bool ArcReader::reopen(std::string& err) {
	closeArc();
	a = archive_read_new();
	archive_read_support_format_all(a);
	archive_read_support_filter_all(a);
	if (archive_read_open_filename(a, sdPath(path).c_str(), 256 * 1024) != ARCHIVE_OK) {
		err = std::string(tr("Не удалось открыть архив: ")) + (archive_error_string(a) ? archive_error_string(a) : "");
		closeArc();
		return false;
	}
	return true;
}

bool ArcReader::open(const std::string& p, std::vector<std::string>& names, std::string& err) {
	std::lock_guard<std::mutex> lk(m);
	path = p;
	names.clear();
	if (!reopen(err)) return false;
	archive_entry* e;
	int r;
	while ((r = archive_read_next_header(a, &e)) == ARCHIVE_OK || r == ARCHIVE_WARN) {
		const char* n = archive_entry_pathname_utf8(e);
		if (!n) n = archive_entry_pathname(e);
		bool file = archive_entry_filetype(e) == AE_IFREG;
		names.push_back(file && n ? n : "");
		archive_read_data_skip(a);
	}
	if (r != ARCHIVE_EOF) {
		err = std::string(tr("Архив повреждён или не поддерживается: ")) + (archive_error_string(a) ? archive_error_string(a) : "");
		closeArc();
		return false;
	}
	closeArc();
	return true;
}

bool ArcReader::read(int idx, std::vector<uint8_t>& out, std::string& err) {
	std::lock_guard<std::mutex> lk(m);
	auto it = cache.find(idx);
	if (it != cache.end()) {
		out = it->second;
		return true;
	}
	if (!a || pos > idx || (pos == idx && !hdr))
		if (!reopen(err)) return false;
	for (;;) {
		if (!(pos == idx && hdr)) {
			if (hdr) {
				// on the way: keep a wanted image, skip anything else
				if (pos < (int)wanted.size() && wanted[pos] && idx - pos <= 4) {
					std::vector<uint8_t> buf;
					const void* blk;
					size_t sz;
					la_int64_t off;
					while (archive_read_data_block(a, &blk, &sz, &off) == ARCHIVE_OK) buf.insert(buf.end(), (const uint8_t*)blk, (const uint8_t*)blk + sz);
					cache[pos] = std::move(buf);
				} else archive_read_data_skip(a);
				hdr = false;
			}
			archive_entry* e;
			int r = archive_read_next_header(a, &e);
			if (r != ARCHIVE_OK && r != ARCHIVE_WARN) {
				err = tr("В архиве нет такой страницы");
				closeArc();
				return false;
			}
			curSize = archive_entry_size_is_set(e) ? archive_entry_size(e) : -1;
			pos++;
			hdr = true;
			continue;
		}
		out.clear();
		const void* blk;
		size_t sz;
		la_int64_t off;
		int r;
		while ((r = archive_read_data_block(a, &blk, &sz, &off)) == ARCHIVE_OK) out.insert(out.end(), (const uint8_t*)blk, (const uint8_t*)blk + sz);
		hdr = false;
		if (r != ARCHIVE_EOF) {
			std::string why = archive_error_string(a) ? archive_error_string(a) : "";
			closeArc();
			// a checksum complaint after all the bytes arrived: the picture itself is usually fine
			if (curSize < 0 || (long long)out.size() != curSize) {
				err = tr("Не удалось распаковать страницу: ") + why;
				return false;
			}
			logLine("archive warning (" + why + "): " + path + " #" + std::to_string(idx));
		}
		cache[idx] = out;
		// keep memory bounded: drop entries far from the one just read
		while (cache.size() > 6) {
			auto far = cache.begin();
			for (auto c = cache.begin(); c != cache.end(); ++c)
				if (std::abs(c->first - idx) > std::abs(far->first - idx)) far = c;
			cache.erase(far);
		}
		return true;
	}
}
