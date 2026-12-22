#pragma once

#include <iosfwd>
#include <string>
#include <vector>

#include "analysis.hpp"

// What the source around the cursor allows.
enum class CompletionContext {
	None,		// inside a literal or comment, or where a new name is declared
	Statement,	// start of a statement
	Expression, // start of an operand
	Argument,	// operand inside a function argument
	TypeName	// a type is expected
};
std::string contextName(CompletionContext context);

struct CompletionItem {
	std::string label, kind, detail;
};

struct CompletionResult {
	CompletionContext context = CompletionContext::None;
	std::string prefix;
	Type expected; // unknown if any type fits
	std::vector<CompletionItem> items;
};

class IntelliSense {
  public:
	explicit IntelliSense(const Analysis &analysis);

	// Converts a 1-based position to a byte offset. Returns false if the
	// position is outside of the source.
	bool offsetAt(int line, int column, size_t &offset) const;
	CompletionResult complete(size_t offset) const;
	// The symbol declared or referenced at `offset`, or null.
	const Symbol *symbolAt(size_t offset) const;

  private:
	const Analysis &analysis;
	std::vector<Token> code; // tokens without spaces and comments

	bool insideText(size_t offset) const;
	void detectContext(size_t before, size_t cursor,
					   CompletionResult &result) const;
	void detectOperand(size_t before, size_t cursor,
					   CompletionResult &result) const;
	size_t openBracket(size_t before, size_t &commas) const;
	bool inValueList(size_t before, std::string &type) const;
	size_t matchingOpen(size_t close) const;
	Type typeOfName(const Token &name) const;
	Type returnTypeAt(size_t offset) const;
};

void printCompletion(std::ostream &out, const CompletionResult &result);
void printCompletionJson(std::ostream &out, const CompletionResult &result);
void printHover(std::ostream &out, const Symbol &symbol);
void printHoverJson(std::ostream &out, const Symbol &symbol);
