#include "highlighter.hpp"

#include <map>
#include <ostream>
#include <string>

using namespace std;

namespace {
string escapeHtml(string s) {
	string r;
	for (char c : s) {
		if (c == '&') {
			r += "&amp;";
		} else if (c == '<') {
			r += "&lt;";
		} else if (c == '>') {
			r += "&gt;";
		} else if (c == '"') {
			r += "&quot;";
		} else {
			r += c;
		}
	}
	return r;
}

string category(const Token &t, const Parser &p) {
	for (auto x : p.calls) {
		if (t.start == x.first && t.end == x.second) {
			return "call";
		}
	}
	for (auto x : p.decls) {
		if (t.start == x.first && t.end == x.second) {
			return "declaration";
		}
	}
	return t.kind;
}
} // namespace

void writeHtml(ostream &out, const vector<Token> &tokens,
			   const Parser &parser) {
	out
		<< "<!doctype html><html><head><meta charset='utf-8'>"
		   "<title>B-Minor Highlight</title>"
		   "<style>body{background:#101827;color:#e5e7eb;padding:30px;"
		   "font-family:monospace}"
		   "pre{font-size:15px;line-height:1.6;white-space:pre-wrap}"
		   ".keyword{color:#c084fc}.identifier{color:#e5e7eb}"
		   ".declaration{color:#5eead4}.call{color:#60a5fa}"
		   ".number,.char{color:#fbbf24}.string{color:#86efac}"
		   ".comment{color:#94a3b8}.operator{color:#fda4af}.error{color:#f87171}.punct{color:#"
		   "d1d5db}"
		   "</style></head><body><h2>رنگ‌آمیزی نحوی زبان "
		   "B-Minor</h2><pre>";
	for (const auto &t : tokens) {
		if (t.kind != "eof") {
			out << "<span class='" << category(t, parser) << "'>"
				<< escapeHtml(t.value) << "</span>";
		}
	}
	out << "</pre></body></html>";
}

void writeAnsi(ostream &out, const vector<Token> &tokens,
			   const Parser &parser) {
	static const map<string, string> colors = {
		{"keyword", "\033[35m"},	  {"call", "\033[34m"},
		{"declaration", "\033[36m"}, {"number", "\033[33m"},
		{"char", "\033[33m"},	  {"string", "\033[32m"},
		{"comment", "\033[90m"},	  {"error", "\033[31m"}};
	for (const auto &t : tokens) {
		if (t.kind == "space" || t.kind == "eof") {
			out << t.value;
			continue;
		}
		const auto color = colors.find(category(t, parser));
		out << (color == colors.end() ? "\033[0m" : color->second) << t.value
			<< "\033[0m";
	}
}
