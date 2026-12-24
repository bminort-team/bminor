#include <iostream>
#include <utility>

#include "test.hpp"

using namespace std;

static vector<pair<string, function<void()>>> &cases() {
	static vector<pair<string, function<void()>>> all;
	return all;
}
static int failures = 0;

TestCase::TestCase(const char *name, function<void()> run) {
	cases().push_back({name, std::move(run)});
}

void checkEqual(const string &actual, const string &expected, const char *file,
				int line) {
	if (actual != expected) {
		failures++;
		cerr << file << ":" << line << ": FAILED\n  expected: " << expected
			 << "\n  actual:   " << actual << "\n";
	}
}

string problems(const string &source, bool withInfo) {
	const Analysis analysis("test.bm", source);
	string result;
	for (const auto &d : analysis.diagnostics.all()) {
		if (withInfo || d.severity != Severity::Info) {
			result += (result.empty() ? "" : " ") + d.code + "@" +
					  to_string(d.location.line) + ":" +
					  to_string(d.location.column);
		}
	}
	return result;
}

string problemsIn(const string &body) {
	return problems("f: function void () = {" + body + "\n}\n");
}

static size_t takeMarker(string &source) {
	const size_t offset = source.find('|');
	source.erase(offset, 1);
	return offset;
}

string complete(string source) {
	const size_t offset = takeMarker(source);
	const Analysis analysis("test.bm", source);
	const auto result = IntelliSense(analysis).complete(offset);
	string text = contextName(result.context) + ":";
	for (const auto &item : result.items) {
		text += " " + item.label;
	}
	return text;
}

string hover(string source) {
	const size_t offset = takeMarker(source);
	const Analysis analysis("test.bm", source);
	const Symbol *s = IntelliSense(analysis).symbolAt(offset);
	return s ? kindName(s->kind) + " " + s->name + " : " + s->type.str() +
				   " @" + to_string(s->definitionLoc.line) + ":" +
				   to_string(s->definitionLoc.column)
			 : "none";
}

int main() {
	for (const auto &test : cases()) {
		test.second();
	}
	cout << cases().size() << " tests, " << failures << " failed checks\n";
	return failures ? 1 : 0;
}
