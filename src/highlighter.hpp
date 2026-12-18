#pragma once

#include <iosfwd>
#include <vector>

#include "parser.hpp"
#include "token.hpp"

// Syntax highlighting from phase 1, as an HTML page or as ANSI colors.
void writeHtml(std::ostream &out, const std::vector<Token> &tokens,
			   const Parser &parser);
void writeAnsi(std::ostream &out, const std::vector<Token> &tokens,
			   const Parser &parser);
