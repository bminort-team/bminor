// Symbol table, scopes and name resolution.
#include <sstream>

#include "test.hpp"

using namespace std;

TEST(undefinedSymbolIsReportedAtEachUse) {
	CHECK_EQ(problemsIn("\nprint a;\nprint 1 + b;"),
			 "undefined-symbol@2:7 undefined-symbol@3:11");
	CHECK_EQ(problemsIn("\nmissing(1);"), "undefined-symbol@2:1");
}

TEST(innerScopeShadowsOuterScope) {
	const string source = "x: integer = 10;\n"
						  "main: function integer () = {\n"
						  "  x: integer = 20;\n"
						  "  if (x > 0) { print x; }\n"
						  "  return 0;\n"
						  "}\n";
	CHECK_EQ(problems(source, true),
			 "unused-variable@1:1 shadowed-declaration@3:3");
	const Analysis analysis("test.bm", source);
	const auto &global = analysis.symbols.global();
	CHECK_EQ(to_string(global.findLocal("x")->references.size()), "0");
	const Symbol *local = global.children[0]->findLocal("x");
	CHECK_EQ(to_string(local->references.size()), "2");
	CHECK_EQ(to_string(local->references[1].line), "4");
}

TEST(namesEndWithTheirScope) {
	CHECK_EQ(problemsIn("\n{ a: integer = 1; print a; }\nprint a;"),
			 "undefined-symbol@3:7");
	CHECK_EQ(problemsIn("\n{ a: integer; }\n{ a: boolean; }"), "");
}

TEST(duplicateDeclarationIsAnError) {
	CHECK_EQ(problemsIn("\na: integer;\na: integer;"),
			 "duplicate-declaration@3:1");
	CHECK_EQ(problems("a: integer;\na: function void ();\n"),
			 "duplicate-declaration@2:1");
	// Parameters share the scope of the function body, as in C.
	CHECK_EQ(problems("f: function void (a: integer) = {\n a: integer;\n}"),
			 "duplicate-declaration@2:2");
	CHECK_EQ(problems("f: function void (a: integer, a: char) = {}"),
			 "duplicate-declaration@1:31");
}

TEST(prototypeAllowsForwardReference) {
	CHECK_EQ(problems("g: function integer (x: integer);\n"
					  "f: function integer () = { return g(1); }\n"
					  "g: function integer (y: integer) = { return y; }\n"),
			 "");
	CHECK_EQ(problems("f: function integer () = { return g(1); }\n"
					  "g: function integer (y: integer) = { return y; }\n"),
			 "use-before-declaration@1:35");
	CHECK_EQ(problems("f: function void () = { print v; }\nv: integer;"),
			 "use-before-declaration@1:31");
}

TEST(recursionResolvesToTheFunctionItself) {
	CHECK_EQ(problems("f: function integer (n: integer) = {\n"
					  "  if (n <= 1) { return 1; }\n"
					  "  return n * f(n - 1);\n}"),
			 "");
}

TEST(prototypeMustMatchDefinition) {
	CHECK_EQ(problems("g: function integer (x: integer);\n"
					  "g: function integer (x: char) = { return 1; }"),
			 "conflicting-declaration@2:1");
	CHECK_EQ(problems("g: function void ();\ng: function void ();\n"
					  "g: function void () = {}\ng: function void () = {}"),
			 "duplicate-declaration@4:1");
}

TEST(prototypeParametersHaveTheirOwnScope) {
	CHECK_EQ(problems("x: integer;\ng: function void (x: integer, y: char);\n"
					  "f: function void () = { print y; }"),
			 "undefined-symbol@3:31");
	CHECK_EQ(problems("g: function void (x: integer, x: char);"),
			 "duplicate-declaration@1:31");
}

TEST(nestedFunctionsAreRejected) {
	CHECK_EQ(problemsIn("\n  g: function void () = {}\n"),
			 "nested-function@2:3");
}

TEST(initializerSeesTheOuterName) {
	CHECK_EQ(problems("x: integer = 1;\nf: function void () = {\n"
					  "  x: integer = x + 1;\n}"),
			 "shadowed-declaration@3:3");
}

TEST(useBeforeInitialization) {
	const string code = "use-before-initialization@";
	CHECK_EQ(problemsIn("\na: integer;\nprint a;\nprint a;"), code + "3:7");
	CHECK_EQ(problemsIn("\na: integer;\na = 1;\nprint a;"), "");
	CHECK_EQ(problemsIn("\na: integer;\na = a + 1;"), code + "3:5");
	CHECK_EQ(problemsIn("a: integer; if (true) { a = 1; }\nprint a;"),
			 code + "2:7");
	CHECK_EQ(problemsIn("a: integer; if (true) { a = 1; } else { a = 2; }\n"
						"print a;"),
			 "");
	CHECK_EQ(problemsIn("a: integer; if (true) return; else a = 2;\nprint a;"),
			 "");
	CHECK_EQ(problemsIn("i: integer; a: integer;\n"
						"for (i = 0; i < 3; i++) { a = i; }\nprint a;"),
			 code + "3:7");
	// Globals and arrays start as zero.
	CHECK_EQ(problems("g: integer;\nf: function void () = {\n"
					  "a: array [2] integer; print g, a[0]; }"),
			 "");
}

TEST(unusedVariables) {
	CHECK_EQ(problems("f: function void (p: integer) = {\n"
					  "  a: integer;\n  a = 1;\n  { b: char; }\n}",
					  true),
			 "unused-variable@2:3 unused-variable@4:5");
}

TEST(symbolTableOutput) {
	const Analysis analysis(
		"t.bm", "factorial: function integer (n: integer) = {\n"
				"  if (n > 1) { return n * factorial(n - 1); }\n"
				"  return 1;\n}");
	ostringstream text;
	analysis.symbols.print(text);
	CHECK_EQ(text.str(),
			 "Global Scope\n"
			 "  [function] 'factorial' : (integer) -> integer  defined at 1:1"
			 "  initialized=yes used=yes\n    references: 2:27\n"
			 "  Function Scope [factorial]\n"
			 "    [parameter] 'n' : integer  defined at 1:30"
			 "  initialized=yes used=yes\n"
			 "      references: 2:7 2:23 2:37\n"
			 "    Block Scope [if-true branch]\n"
			 "      (no new declarations)\n");
}
