// Completion contexts, filtering, ranking and hover.
#include "test.hpp"

using namespace std;

static const string prelude = "count: integer;\n"
							  "flag: boolean;\n"
							  "letter: char;\n"
							  "add: function integer (n: integer, ok: boolean);\n"
							  "log: function void (text: string);\n"
							  "f: function integer (items: array [] char) = {\n";
static string completeIn(const string &body) {
	return complete(prelude + body + "\n}\n");
}

TEST(prefixCompletionInIncompleteCode) {
	CHECK_EQ(complete("sum: function integer (a: integer, b: integer) = {\n"
					  "   result: integer = a + b;\n   res|\n}"),
			 "statement: result");
	CHECK_EQ(complete("sum: function integer (a: integer) = {\n"
					  "   result: integer = a;\n   res|"),
			 "statement: result");
}

TEST(statementStartOffersAllVisibleSymbols) {
	CHECK_EQ(completeIn("local: integer; |"),
			 "statement: items local count flag letter add log f if for print "
			 "return");
	CHECK_EQ(completeIn("if (flag) { co|"), "statement: count");
}

TEST(scopeRulesLimitSuggestions) {
	CHECK_EQ(completeIn("{ inner: integer; } inn|"), "statement:");
	CHECK_EQ(completeIn("{ inner: integer; inn| }"), "statement: inner");
	CHECK_EQ(completeIn("l| later: integer;"), "statement: letter log");
	CHECK_EQ(complete("f: function void () = { gl| }\nglobal: integer;"),
			 "statement:");
	CHECK_EQ(complete("a: function void (p1: integer) = {}\n"
					  "b: function void (p2: integer) = { p| }"),
			 "statement: p2 print");
}

TEST(argumentsFollowTheParameterType) {
	CHECK_EQ(completeIn("add(|"), "argument: count add f");
	CHECK_EQ(completeIn("add(1, |)"), "argument: flag true false");
	CHECK_EQ(completeIn("add(add(1, flag), |)"), "argument: flag true false");
	CHECK_EQ(completeIn("s: string = \"x\"; log(|);"), "argument: s");
	CHECK_EQ(completeIn("add((|"), "argument: count add f");
	CHECK_EQ(completeIn("add(1 + |"), "argument: count add f");
	CHECK_EQ(completeIn("add(1, !|"), "argument: flag true false");
}

TEST(expressionsRankTheExpectedTypeFirst) {
	CHECK_EQ(completeIn("letter = |;"),
			 "expression: letter items count flag add f");
	CHECK_EQ(completeIn("if (|"),
			 "expression: flag true false items count letter add f");
	CHECK_EQ(completeIn("items[|]"),
			 "expression: count add f items flag letter");
	CHECK_EQ(completeIn("return co|"), "expression: count");
}

TEST(typePositionsOfferTypes) {
	CHECK_EQ(completeIn("x: |"), "type: integer boolean char string array");
	CHECK_EQ(completeIn("x: in|"), "type: integer");
	CHECK_EQ(completeIn("x: array [3] |"),
			 "type: integer boolean char string array");
	CHECK_EQ(complete("x: |"),
			 "type: integer boolean char string array function");
	CHECK_EQ(complete("x: function |"),
			 "type: integer boolean char string void");
	CHECK_EQ(complete("x: function void (a: |"),
			 "type: integer boolean char string array");
}

TEST(noSuggestionsInTextOrForNewNames) {
	CHECK_EQ(completeIn("print \"co|\";"), "none:");
	CHECK_EQ(completeIn("// co|"), "none:");
	CHECK_EQ(complete("a: integer;\na|"), "none:");
	CHECK_EQ(complete("a: integer;\nf: function void (a|"), "none:");
	CHECK_EQ(completeIn("print count |"), "none:");
}

TEST(fuzzyMatchingIsAFallback) {
	CHECK_EQ(completeIn("cnt|"), "statement: count");
	CHECK_EQ(completeIn("COU|"), "statement: count");
}

TEST(hoverFindsTheRightDeclaration) {
	const string source = "x: integer = 1;\n"
						  "f: function integer (a: char) = {\n"
						  "  x: boolean = true;\n  if (x) { return 1; }\n"
						  "  return 2;\n}\n"
						  "g: function integer () = { return x + f('c'); }\n";
	const auto at = [&](const string &text, size_t shift) {
		string marked = source;
		return hover(marked.insert(marked.find(text) + shift, "|"));
	};
	CHECK_EQ(at("if (x)", 4), "variable x : boolean @3:3");
	CHECK_EQ(at("return x", 7), "variable x : integer @1:1");
	CHECK_EQ(at("f('c')", 0), "function f : (char) -> integer @2:1");
	CHECK_EQ(at("a: char", 0), "parameter a : char @2:22");
	CHECK_EQ(at("true", 1), "none");
	CHECK_EQ(hover("g: function void (na|me: char);"),
			 "parameter name : char @1:19");
}

TEST(valueListsFollowTheElementType) {
	const string all = "expression: letter items count flag add f";
	CHECK_EQ(completeIn("a: array [2] char = {|"), all);
	CHECK_EQ(completeIn("a: array [2] char = {'a', |}"), all);
	CHECK_EQ(completeIn("a: array [2] array [2] char = {{'a', 'b'}, {|"), all);
	CHECK_EQ(completeIn("{ { cou|"), "statement: count");
}
