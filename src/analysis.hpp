#pragma once

#include <memory>
#include <string>
#include <vector>

#include "ast.hpp"
#include "diagnostics.hpp"
#include "parser.hpp"
#include "symbols.hpp"
#include "token.hpp"

// Result of running every front-end phase on one source file.
struct Analysis {
	std::string source;
	DiagnosticEngine diagnostics;
	std::vector<Token> tokens;
	Parser parser;
	std::unique_ptr<Node> ast;
	SymbolTable symbols;

	Analysis(const std::string &file, const std::string &text);
	Analysis(const Analysis &) = delete;
	Analysis &operator=(const Analysis &) = delete;
};
