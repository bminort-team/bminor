#include "lexer.hpp"

#include <cctype>
#include <unordered_set>

using namespace std;

namespace {
const unordered_set<string> keywords = {
	"array",   "boolean", "char",	"else",	  "false", "for",  "function", "if",
	"integer", "print",	  "return", "string", "true",  "void", "while"};
const size_t maxIdentifierLength = 256;
const size_t maxStringLength = 256;

bool isSpace(char c) {
	return isspace(static_cast<unsigned char>(c)) != 0;
}
bool isDigit(char c) {
	return isdigit(static_cast<unsigned char>(c)) != 0;
}
bool isIdentifierPart(char c) {
	return isalnum(static_cast<unsigned char>(c)) || c == '_';
}
} // namespace

char Lexer::peek(size_t d) const {
	return i + d < s.size() ? s[i + d] : '\0';
}

void Lexer::step() {
	if (peek() == '\n') {
		line++;
		col = 1;
	} else {
		col++;
	}
	i++;
}

void Lexer::add(const string &kind, const Token &begin) {
	out.push_back({kind, s.substr(begin.start, i - begin.start), begin.start, i,
				   begin.line, begin.col});
}

void Lexer::error(const string &code, const string &message,
				  const Token &begin, size_t length) {
	diagnostics.report(Severity::Error, "lexer", code, message, begin.line,
					   begin.col, begin.start, length);
}

void Lexer::blockComment(const Token &begin) {
	step();
	step();
	while (i < s.size() && !(peek() == '*' && peek(1) == '/')) {
		step();
	}
	if (i >= s.size()) {
		error("unterminated-comment", "unterminated block comment", begin, 2);
	} else {
		step();
		step();
	}
	add("comment", begin);
}

// Scans a string or character literal. An unterminated literal ends at the end
// of its line and still yields a literal token, so the parser can continue.
void Lexer::quoted(const Token &begin) {
	const char quote = peek();
	const bool isString = quote == '"';
	size_t characters = 0;
	bool ascii = true;
	step();
	while (i < s.size() && peek() != quote && peek() != '\n') {
		if (peek() == '\\' && i + 1 < s.size() && peek(1) != '\n') {
			step();
		}
		ascii = ascii && static_cast<unsigned char>(peek()) < 0x80;
		step();
		characters++;
	}
	bool malformed = true;
	if (peek() != quote) {
		error(isString ? "unterminated-string" : "unterminated-char",
			  isString ? "unterminated string literal"
					   : "unterminated character literal",
			  begin, i - begin.start);
	} else {
		step();
		if (!isString && characters != 1) {
			error("invalid-char-literal",
				  "character literal must contain exactly one character", begin,
				  i - begin.start);
		} else if (!ascii) {
			error("non-ascii-literal", "only ASCII characters are allowed in literals",
				  begin, i - begin.start);
		} else if (isString && characters > maxStringLength) {
			error("string-too-long", "string literal is longer than 256 characters",
				  begin, i - begin.start);
		} else {
			malformed = false;
		}
	}
	add(isString ? "string" : "char", begin);
	out.back().malformed = malformed;
}

vector<Token> Lexer::scan() {
	while (i < s.size()) {
		const Token begin{"", "", i, i, line, col};
		const char c = peek();
		if (isSpace(c)) {
			while (isSpace(peek())) {
				step();
			}
			add("space", begin);
		} else if (c == '/' && peek(1) == '/') {
			while (i < s.size() && peek() != '\n') {
				step();
			}
			add("comment", begin);
		} else if (c == '/' && peek(1) == '*') {
			blockComment(begin);
		} else if (isDigit(c)) {
			while (isDigit(peek())) {
				step();
			}
			add("number", begin);
		} else if (isIdentifierPart(c)) {
			while (isIdentifierPart(peek())) {
				step();
			}
			if (i - begin.start > maxIdentifierLength) {
				error("identifier-too-long",
					  "identifier is longer than 256 characters", begin,
					  i - begin.start);
			}
			const string word = s.substr(begin.start, i - begin.start);
			add(keywords.count(word) ? "keyword" : "identifier", begin);
		} else if (c == '"' || c == '\'') {
			quoted(begin);
		} else {
			static const unordered_set<string> pairs = {
				"++", "--", "<=", ">=", "==", "!=", "&&", "||"};
			if (pairs.count(s.substr(i, 2))) {
				step();
				step();
				add("operator", begin);
			} else if (string("+-*/%^=!<>").find(c) != string::npos) {
				step();
				add("operator", begin);
			} else if (string(":;,(){}[]").find(c) != string::npos) {
				step();
				add("punct", begin);
			} else {
				step();
				// Keep the bytes of one UTF-8 character together.
				while ((static_cast<unsigned char>(peek()) & 0xC0) == 0x80) {
					step();
				}
				const string text = s.substr(begin.start, i - begin.start);
				error("unrecognized-character",
					  "unrecognized character '" + text + "'", begin,
					  text.size());
				add("error", begin);
			}
		}
	}
	out.push_back({"eof", "", s.size(), s.size(), line, col});
	return out;
}
