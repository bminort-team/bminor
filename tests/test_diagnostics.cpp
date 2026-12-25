// Lexical and syntax errors, recovery, and the diagnostic formats.
#include <sstream>

#include "test.hpp"

using namespace std;

TEST(lexicalErrors) {
	CHECK_EQ(problemsIn("\n@ print 1;"), "unrecognized-character@2:1");
	CHECK_EQ(problemsIn("\nprint \"hello;\nprint 1;"),
			 "unterminated-string@2:7");
	CHECK_EQ(problems("c: char = 'ab';"), "invalid-char-literal@1:11");
	CHECK_EQ(problems("c: char = '\\n';\nd: char = '\\'';"), "");
	CHECK_EQ(problems("a: integer; /* open"), "unterminated-comment@1:13");
}

TEST(syntaxErrors) {
	CHECK_EQ(problemsIn("\nx: integer = ;"), "unexpected-token@2:14");
	CHECK_EQ(problemsIn("x: integer = 1;\nif (x > 0 { print x; }"),
			 "missing-delimiter@2:10");
	CHECK_EQ(problemsIn("\nprint 1\nprint 2;"), "missing-delimiter@2:8");
	CHECK_EQ(problemsIn("\nwhile (true) {}"), "unexpected-token@2:1");
	CHECK_EQ(problems("x: integr;\nf: function void () = { print x; }"),
			 "unexpected-token@1:4");
}

TEST(recoveryKeepsTheRestOfTheProgram) {
	CHECK_EQ(problemsIn("\nx: integer = 1;\nx = * 2;\nprint x + 'c';\n"
						"for (x = ; x < 2; x++) { y: char = 1; }"),
			 "unexpected-token@3:5 operand-type-mismatch@4:11 "
			 "unexpected-token@5:10 assignment-type-mismatch@5:36");
	// A missing brace does not swallow the next function.
	CHECK_EQ(problems("f: function void () = {\n  if (true) {\n  }\n"
					  "g: function void () = { print nope; }"),
			 "missing-delimiter@3:4 undefined-symbol@4:31");
}

TEST(brokenInputTerminates) {
	const string source = "f: function integer (a: integer) = {\n"
						  "  for (a = 0; a < 3; a++) { print a, \"x\"; }\n"
						  "  b: array [2] char = {'a', 'b'}; return g(b[1]);\n}";
	for (size_t i = 0; i <= source.size(); i++) {
		problems(source.substr(0, i));
		problems(source.substr(i));
		problems(source.substr(0, i) + source.substr(min(i + 1, source.size())));
		complete(source.substr(0, i) + "|");
		complete(source.substr(0, i) + "|" + source.substr(i));
	}
	for (const char *text : {"", "}", ")", "x", "x:", "x: function", "((((",
							 "f: function void () = {{{{", "= = =", ";;;"}) {
		problems(text);
	}
}

TEST(jsonOutput) {
	const Analysis analysis("dir\\t.bm", "x: integer = \"hi\";");
	ostringstream json;
	analysis.diagnostics.printJson(json);
	CHECK_EQ(json.str().substr(0, json.str().find("},")) + "}",
			 "[\n {\"severity\": \"info\", \"phase\": \"semantic\", \"code\": "
			 "\"unused-variable\", \"message\": \"variable 'x' is declared but "
			 "never read\", \"file\": \"dir\\\\t.bm\", \"line\": 1, "
			 "\"column\": 1, \"length\": 1}");
	const auto &error = analysis.diagnostics.all()[1];
	CHECK_EQ(to_string(error.length), "4");
}

TEST(jsonOutputPreservesValidUtf8AndReplacesInvalidBytes) {
	const string invalid = "\xff\xc0\xaf\xed\xa0\x80\xf4\x90\x80\x80\xe2";
	const string replacement = "\\ufffd";
	string expected;
	for (size_t i = 0; i < invalid.size(); ++i) {
		expected += replacement;
	}
	CHECK_EQ(escapeJson(u8"گزارش😀" + invalid), u8"گزارش😀" + expected);
	const Analysis analysis("bad-" + invalid + ".bm", string("\xff"));
	ostringstream json;
	analysis.diagnostics.printJson(json);
	CHECK_EQ(json.str(), "[\n {\"severity\": \"error\", \"phase\": \"lexer\", "
						 "\"code\": \"unrecognized-character\", \"message\": "
						 "\"unrecognized character '\\ufffd'\", \"file\": \"bad-" +
							 expected + ".bm\", \"line\": 1, \"column\": 1, "
										"\"length\": 1}\n]\n");
}

TEST(stringLiteralLengthCountsDecodedCharacters) {
	const string exact(256, 'a');
	CHECK_EQ(problems("s: string = \"" + exact + "\";"), "");
	CHECK_EQ(problems("s: string = \"" + exact.substr(1) + "\\n\";"), "");
	CHECK_EQ(problems("s: string = \"" + exact + "\\n\";"),
			 "string-too-long@1:13");
	CHECK_EQ(problems("n: integer = \"" + exact + "a\";"),
			 "string-too-long@1:14");
	CHECK_EQ(problems(u8"s: string = \"آ\";"), "non-ascii-literal@1:13");
}

TEST(textOutputMarksTheSource) {
	const Analysis analysis("t.bm", "\tx: integer = 'c' + 1;\n");
	ostringstream text;
	analysis.diagnostics.printText(text, analysis.source);
	const string expected =
		"t.bm:1:15: error: operator '+' requires 'integer', got 'char' "
		"[semantic/operand-type-mismatch]\n"
		"    \tx: integer = 'c' + 1;\n"
		"    \t             ^^^\n";
	CHECK_EQ(text.str().substr(text.str().find("t.bm:1:15")), expected);
}
