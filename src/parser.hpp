#pragma once

#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "ast.hpp"
#include "diagnostics.hpp"
#include "token.hpp"

// Recursive-descent parser. It always returns a tree: a missing delimiter is
// reported and assumed present, and other errors skip to the next statement.
class Parser {
  public:
	// Byte ranges of callee names and declared names, used for highlighting.
	std::vector<std::pair<size_t, size_t>> calls, decls;

	Parser(const std::vector<Token> &all, DiagnosticEngine &diagnostics);
	std::unique_ptr<Node> parse();

  private:
	struct SyntaxError : std::runtime_error {
		using std::runtime_error::runtime_error;
	};
	// Counts recursive calls, so that deep nesting cannot exhaust the stack.
	struct Nesting {
		explicit Nesting(Parser &parser);
		~Nesting() {
			parser.nesting--;
		}
		Nesting(const Nesting &) = delete;
		Nesting &operator=(const Nesting &) = delete;

		Parser &parser;
	};
	static constexpr int maxNesting = 500;
	using NodePtr = std::unique_ptr<Node>;

	std::vector<Token> t;
	DiagnosticEngine &diagnostics;
	size_t p = 0;
	int nesting = 0;
	size_t lastErrorToken = static_cast<size_t>(-1);

	const Token &at(size_t d = 0) const;
	bool is(const std::string &value) const;
	bool take(const std::string &value);
	bool typeStart() const;
	bool declarationStart() const;

	void report(const std::string &code, const std::string &message,
				const Token &where);
	[[noreturn]] void unexpected(const std::string &expected);
	void need(const std::string &value);
	void close(const std::string &value);
	void skipStatement();
	void skipDeclaration();

	NodePtr node(const std::string &type, const std::string &detail = "") const;
	void finish(Node &n) const;
	NodePtr errorNode() const;

	Token identifier();
	NodePtr type();
	NodePtr primary();
	NodePtr expr(int minimum = 1);
	void expressionList(Node &parent, const std::string &closing);
	NodePtr initializer();
	NodePtr declaration(bool parameter = false);
	void functionRest(Node &function);
	NodePtr block();
	NodePtr statement();
	NodePtr guardedExpr(const std::string &closing);
	NodePtr optionalExpr(const std::string &closing);
};
