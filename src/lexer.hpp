#pragma once

#include <string>
#include <vector>

#include "diagnostics.hpp"
#include "token.hpp"

// Splits source text into tokens. Lexical errors are reported and skipped, so
// the token stream always covers the whole input and ends with "eof".
class Lexer {
  public:
	Lexer(std::string text, DiagnosticEngine &diagnostics)
		: s(std::move(text)), diagnostics(diagnostics) {
	}
	std::vector<Token> scan();

  private:
	std::string s;
	DiagnosticEngine &diagnostics;
	size_t i = 0;
	int line = 1, col = 1;
	std::vector<Token> out;

	char peek(size_t d = 0) const;
	void step();
	void add(const std::string &kind, const Token &begin);
	void error(const std::string &code, const std::string &message,
			   const Token &begin, size_t length);
	void quoted(const Token &begin);
	void blockComment(const Token &begin);
};
