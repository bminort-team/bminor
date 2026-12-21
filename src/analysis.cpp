#include "analysis.hpp"

#include "lexer.hpp"
#include "semantic.hpp"

using namespace std;

Analysis::Analysis(const string &file, const string &text)
	: source(text), diagnostics(file), tokens(Lexer(text, diagnostics).scan()),
	  parser(tokens, diagnostics), ast(parser.parse()) {
	SemanticAnalyzer(symbols, diagnostics).analyze(*ast);
	diagnostics.sort();
}
