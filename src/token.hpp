#pragma once

#include <cstddef>
#include <string>

// A lexical token. Offsets are byte offsets; line and column are 1-based.
struct Token {
	std::string kind, value;
	size_t start = 0, end = 0;
	int line = 1, col = 1;
	bool malformed = false;
};
