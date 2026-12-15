#pragma once
#include <string>
#include <vector>

/** A forgiving XML / XHTML tokenizer: good enough for FB2 and EPUB content. */
struct XmlToken {
	enum Type { Open, Close, Text, End } type = End;
	std::string name; // lower case, without namespace prefix
	std::vector<std::pair<std::string, std::string>> attrs;
	std::string text; // entities decoded
	bool selfClose = false;
	/** Attribute value by name; the namespace prefix is ignored ("l:href" matches "href"). */
	const std::string* attr(const char* name) const;
};

class XmlReader {
public:
	explicit XmlReader(const std::string& data) : s(data) {}
	bool next(XmlToken& t);
	/** Keeps whitespace in text as it is (inside <pre>). */
	bool rawText = false;

private:
	const std::string& s;
	size_t p = 0;
};

std::string xmlDecode(const char* b, const char* e);
/** The encoding named in the XML declaration, lower case ("" if none). */
std::string xmlEncoding(const std::string& data);
/** Converts windows-1251 / koi8-r / utf-16 text to UTF-8 (UTF-8 is returned as is). */
std::string toUtf8(const std::string& data, const std::string& encoding);
