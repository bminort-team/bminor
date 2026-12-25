#include "diagnostics.hpp"

#include <algorithm>
#include <cstdio>
#include <ostream>

using namespace std;

namespace {
size_t utf8Length(const string &text, size_t start) {
	const auto byte = [&](size_t i) {
		return static_cast<unsigned char>(text[i]);
	};
	const auto first = byte(start);
	if (first < 0xc2 || first > 0xf4) {
		return 0;
	}
	const size_t length = first < 0xe0 ? 2 : first < 0xf0 ? 3 : 4;
	if (text.size() - start < length) {
		return 0;
	}
	for (size_t i = 1; i < length; ++i) {
		if ((byte(start + i) & 0xc0) != 0x80) {
			return 0;
		}
	}
	const auto second = byte(start + 1);
	// Reject overlong encodings, surrogates, and values above U+10FFFF.
	if ((first == 0xe0 && second < 0xa0) || (first == 0xed && second > 0x9f) ||
		(first == 0xf0 && second < 0x90) || (first == 0xf4 && second > 0x8f)) {
		return 0;
	}
	return length;
}
} // namespace

string position(const SourceLocation &loc) {
	return to_string(loc.line) + ":" + to_string(loc.column);
}

string severityName(Severity severity) {
	switch (severity) {
	case Severity::Error:
		return "error";
	case Severity::Warning:
		return "warning";
	default:
		return "info";
	}
}

string escapeJson(const string &text) {
	string result;
	for (size_t offset = 0; offset < text.size();) {
		const auto c = static_cast<unsigned char>(text[offset]);
		if (c >= 0x80) {
			const size_t length = utf8Length(text, offset);
			if (length) {
				result.append(text, offset, length);
				offset += length;
			} else {
				result += "\\ufffd";
				++offset;
			}
			continue;
		}
		++offset;
		if (c == '"' || c == '\\') {
			result += '\\';
			result += c;
		} else if (c < 0x20) {
			char buffer[8];
			snprintf(buffer, sizeof buffer, "\\u%04x", static_cast<unsigned int>(c));
			result += buffer;
		} else {
			result += c;
		}
	}
	return result;
}

void DiagnosticEngine::report(Severity severity, const string &phase,
							  const string &code, const string &message,
							  int line, int column, size_t offset,
							  size_t length) {
	items_.push_back({severity,
					  phase,
					  code,
					  message,
					  {file_, line, column, offset},
					  max<size_t>(length, 1)});
}

void DiagnosticEngine::sort() {
	stable_sort(items_.begin(), items_.end(),
				[](const Diagnostic &a, const Diagnostic &b) {
					return a.location.offset < b.location.offset;
				});
}

bool DiagnosticEngine::hasErrors() const {
	return any_of(items_.begin(), items_.end(), [](const Diagnostic &d) {
		return d.severity == Severity::Error;
	});
}

void DiagnosticEngine::printText(ostream &out, const string &source) const {
	for (const auto &d : items_) {
		out << d.location.file << ":" << d.location.line << ":"
			<< d.location.column << ": " << severityName(d.severity) << ": "
			<< d.message << " [" << d.phase << "/" << d.code << "]\n";

		size_t offset = min(d.location.offset, source.size());
		size_t begin = offset - min<size_t>(offset, d.location.column - 1);
		size_t end = min(source.find('\n', begin), source.size());
		out << "    " << source.substr(begin, end - begin) << "\n    ";
		// Repeat tabs so the marker lines up with the source text.
		for (size_t i = begin; i < offset; i++) {
			out << (source[i] == '\t' ? '\t' : ' ');
		}
		size_t room = end > offset ? end - offset : 1;
		out << string(max<size_t>(1, min(d.length, room)), '^') << "\n";
	}
}

void DiagnosticEngine::printJson(ostream &out) const {
	out << "[";
	for (size_t i = 0; i < items_.size(); i++) {
		const auto &d = items_[i];
		out << (i ? ",\n " : "\n ") << "{\"severity\": \""
			<< severityName(d.severity) << "\", \"phase\": \"" << d.phase
			<< "\", \"code\": \"" << d.code << "\", \"message\": \""
			<< escapeJson(d.message) << "\", \"file\": \""
			<< escapeJson(d.location.file)
			<< "\", \"line\": " << d.location.line
			<< ", \"column\": " << d.location.column
			<< ", \"length\": " << d.length << "}";
	}
	out << (items_.empty() ? "]\n" : "\n]\n");
}
