#include "diagnostics.hpp"

#include <algorithm>
#include <cstdio>
#include <ostream>

using namespace std;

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
	for (char c : text) {
		if (c == '"' || c == '\\') {
			result += '\\';
			result += c;
		} else if (static_cast<unsigned char>(c) < 0x20) {
			char buffer[8];
			snprintf(buffer, sizeof buffer, "\\u%04x", c);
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
