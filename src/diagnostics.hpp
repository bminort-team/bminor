#pragma once

#include <cstddef>
#include <iosfwd>
#include <string>
#include <vector>

enum class Severity { Error, Warning, Info };

// Position of a piece of source code. `offset` is the byte offset.
struct SourceLocation {
	std::string file;
	int line = 1, column = 1;
	size_t offset = 0;
};

struct Diagnostic {
	Severity severity = Severity::Error;
	std::string phase; // lexer, parser or semantic
	std::string code;  // stable machine-readable class, e.g. "undefined-symbol"
	std::string message;
	SourceLocation location;
	size_t length = 1;
};

// "line:column"
std::string position(const SourceLocation &loc);
std::string severityName(Severity severity);
std::string escapeJson(const std::string &text);

// Collects the diagnostics of every phase for one source file.
class DiagnosticEngine {
  public:
	explicit DiagnosticEngine(std::string file) : file_(std::move(file)) {
	}

	void report(Severity severity, const std::string &phase,
				const std::string &code, const std::string &message, int line,
				int column, size_t offset, size_t length);

	// Orders diagnostics by source position.
	void sort();
	bool hasErrors() const;
	const std::vector<Diagnostic> &all() const {
		return items_;
	}
	const std::string &file() const {
		return file_;
	}

	void printText(std::ostream &out, const std::string &source) const;
	void printJson(std::ostream &out) const;

  private:
	std::string file_;
	std::vector<Diagnostic> items_;
};
