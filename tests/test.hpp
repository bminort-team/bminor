#pragma once

#include <functional>
#include <string>
#include <vector>

#include "analysis.hpp"
#include "intellisense.hpp"

// Minimal test harness: TEST registers a case, CHECK_EQ compares values.
struct TestCase {
	TestCase(const char *name, std::function<void()> run);
};
#define TEST(name)                                                             \
	static void name();                                                        \
	static const TestCase name##Case(#name, name);                             \
	static void name()
#define CHECK_EQ(actual, expected) checkEqual(actual, expected, __FILE__, __LINE__)

void checkEqual(const std::string &actual, const std::string &expected,
				const char *file, int line);

// Diagnostics as "code@line:column", separated by spaces.
std::string problems(const std::string &source, bool withInfo = false);
// The same for `body` as the content of a function; lines start at 1.
std::string problemsIn(const std::string &body);
// Suggested labels at the '|' marker, prefixed with the context name.
std::string complete(std::string source);
// The symbol under the '|' marker as "kind name : type @line:column".
std::string hover(std::string source);
