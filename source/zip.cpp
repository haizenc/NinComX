#include "i18n.h"
#include "zip.h"
#include "util.h"
#include <cstring>
#include <zlib.h>

static uint16_t u16(const uint8_t* p) { return uint16_t(p[0] | (p[1] << 8)); }
static uint32_t u32(const uint8_t* p) { return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24); }
static uint64_t u64(const uint8_t* p) { return uint64_t(u32(p)) | (uint64_t(u32(p + 4)) << 32); }

// Old Russian archives often store names in CP866 without the UTF-8 flag.
static std::string cp866(const uint8_t* p, size_t n) {
	std::string out;
	for (size_t i = 0; i < n; i++) {
		uint8_t c = p[i];
		uint32_t cp;
		if (c < 0x80) cp = c;
		else if (c <= 0xAF) cp = 0x410 + (c - 0x80);
		else if (c >= 0xE0 && c <= 0xEF) cp = 0x440 + (c - 0xE0);
		else if (c == 0xF0) cp = 0x401;
		else if (c == 0xF1) cp = 0x451;
		else cp = '_';
		appendUtf8(out, cp);
	}
	return out;
}

static std::string decodeName(const uint8_t* p, size_t n, bool utf8Flag) {
	if (utf8Flag || validUtf8((const char*)p, n)) return std::string((const char*)p, n);
	return cp866(p, n);
}

bool readZipIndex(const std::string& path, std::vector<ZipEntry>& out, std::string& err) {
	out.clear();
	long long size = fileSize(path);
	if (size < 22) {
		err = tr("Файл не найден или пуст: ") + baseName(path);
		return false;
	}
	uint64_t tailLen = (uint64_t)std::min<long long>(size, 65557);
	uint64_t tailStart = (uint64_t)size - tailLen;
	std::vector<uint8_t> tail;
	if (!readRange(path, tailStart, tailLen, tail)) {
		err = tr("Не удалось прочитать файл: ") + baseName(path);
		return false;
	}
	long eocd = -1;
	for (long i = (long)tail.size() - 22; i >= 0; i--)
		if (u32(&tail[i]) == 0x06054b50) {
			eocd = i;
			break;
		}
	if (eocd < 0) {
		err = tr("Это не ZIP-архив или он повреждён");
		return false;
	}
	uint64_t count = u16(&tail[eocd + 10]);
	uint64_t cdSize = u32(&tail[eocd + 12]);
	uint64_t cdOff = u32(&tail[eocd + 16]);
	if (cdOff == 0xffffffffu || cdSize == 0xffffffffu || count == 0xffff) {
		long loc = eocd - 20;
		if (loc >= 0 && u32(&tail[loc]) == 0x07064b50) {
			std::vector<uint8_t> z;
			if (readRange(path, u64(&tail[loc + 8]), 56, z) && u32(&z[0]) == 0x06064b50) {
				count = u64(&z[32]);
				cdSize = u64(&z[40]);
				cdOff = u64(&z[48]);
			}
		}
	}
	std::vector<uint8_t> cdBuf;
	const uint8_t* cd;
	if (cdOff >= tailStart && cdOff + cdSize <= (uint64_t)size) cd = &tail[cdOff - tailStart];
	else {
		if (!readRange(path, cdOff, cdSize, cdBuf)) {
			err = tr("Повреждённое оглавление архива");
			return false;
		}
		cd = cdBuf.data();
	}
	size_t p = 0;
	while (p + 46 <= cdSize && u32(cd + p) == 0x02014b50) {
		uint16_t flags = u16(cd + p + 8);
		ZipEntry e;
		e.method = u16(cd + p + 10);
		e.csize = u32(cd + p + 20);
		e.usize = u32(cd + p + 24);
		uint16_t nl = u16(cd + p + 28), el = u16(cd + p + 30), cl = u16(cd + p + 32);
		e.offset = u32(cd + p + 42);
		if (p + 46 + nl + el > cdSize) break;
		e.name = decodeName(cd + p + 46, nl, flags & 0x800);
		// ZIP64 extra field
		size_t x = p + 46 + nl, xe = x + el;
		while (x + 4 <= xe) {
			uint16_t id = u16(cd + x), sz = u16(cd + x + 2);
			if (id == 1) {
				size_t q = x + 4;
				if (e.usize == 0xffffffffu && q + 8 <= xe) e.usize = u64(cd + q), q += 8;
				if (e.csize == 0xffffffffu && q + 8 <= xe) e.csize = u64(cd + q), q += 8;
				if (e.offset == 0xffffffffu && q + 8 <= xe) e.offset = u64(cd + q), q += 8;
			}
			x += 4 + sz;
		}
		if (!e.name.empty() && e.name.back() != '/') out.push_back(std::move(e));
		p += 46 + nl + el + cl;
	}
	return true;
}

bool readZipEntry(const std::string& path, const ZipEntry& e, std::vector<uint8_t>& out, std::string& err) {
	if (e.method != 0 && e.method != 8) {
		err = tr("Неподдерживаемое сжатие в архиве: ") + e.name;
		return false;
	}
	// One read for the local header and (usually) the whole entry.
	const uint64_t guess = 30 + e.name.size() + 256;
	long long size = fileSize(path);
	uint64_t want = guess + e.csize;
	if (size >= 0 && e.offset + want > (uint64_t)size) want = (uint64_t)size - e.offset;
	std::vector<uint8_t> buf;
	if (!readRange(path, e.offset, want, buf) || buf.size() < 30 || u32(buf.data()) != 0x04034b50) {
		err = tr("Повреждённая запись в архиве: ") + e.name;
		return false;
	}
	uint64_t skip = 30 + u16(&buf[26]) + u16(&buf[28]);
	const uint8_t* data;
	std::vector<uint8_t> more;
	if (skip + e.csize <= buf.size()) data = buf.data() + skip;
	else {
		if (!readRange(path, e.offset + skip, e.csize, more)) {
			err = tr("Не удалось прочитать запись: ") + e.name;
			return false;
		}
		data = more.data();
	}
	if (e.method == 0) {
		out.assign(data, data + e.csize);
		return true;
	}
	z_stream zs;
	memset(&zs, 0, sizeof zs);
	if (inflateInit2(&zs, -MAX_WBITS) != Z_OK) {
		err = tr("Ошибка распаковки");
		return false;
	}
	out.resize(e.usize ? e.usize : e.csize * 4 + 1024);
	zs.next_in = const_cast<Bytef*>(data);
	zs.avail_in = (uInt)e.csize;
	int rc;
	do {
		if (zs.total_out >= out.size()) out.resize(out.size() * 2);
		zs.next_out = out.data() + zs.total_out;
		zs.avail_out = (uInt)(out.size() - zs.total_out);
		rc = inflate(&zs, Z_NO_FLUSH);
	} while (rc == Z_OK);
	size_t got = zs.total_out;
	inflateEnd(&zs);
	if (rc != Z_STREAM_END) {
		err = tr("Повреждённые данные в архиве: ") + e.name;
		return false;
	}
	out.resize(got);
	return true;
}
