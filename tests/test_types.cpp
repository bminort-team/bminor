// Type rules (book section 7.3 and appendix B) and expression annotations.
#include <sstream>

#include "test.hpp"

using namespace std;

// Declares one variable of each type, then checks `line` at line 2.
static string check(const string &line) {
	return problems("writechar: function void (c: char); "
					"g: function integer (i: integer, b: boolean, c: char, "
					"s: string, a: array [] integer, "
					"m: array [] array [2] char) = {\n" +
					line + "\nreturn 0;\n}\n");
}

TEST(validExpressions) {
	for (const string line :
		 {"i = -i + 2 * 3 / 4 % 5 ^ 6;", "b = !b && i < 2 || i >= 3;",
		  "b = c == 'a';", "b = s != \"x\";", "b = b == true;", "a[i] = a[0];",
		  "m[0][1] = c;", "i++; a[i]--;", "i = (i);", "(i) = 2;",
		  "i = a[1] = 3;", "print i, b, c, s, a[0];",
		  "return g(i, b, c, s, a, m);"}) {
		CHECK_EQ(line + check(line), line);
	}
}

TEST(arithmeticNeedsIntegers) {
	CHECK_EQ(check("i = i + c;"), "operand-type-mismatch@2:9");
	CHECK_EQ(check("i = s + s;"),
			 "operand-type-mismatch@2:5 operand-type-mismatch@2:9");
	CHECK_EQ(check("i = -b;"), "operand-type-mismatch@2:6");
	CHECK_EQ(check("b++;"), "operand-type-mismatch@2:1");
	CHECK_EQ(check("i = i ^ true;"), "operand-type-mismatch@2:9");
}

TEST(logicNeedsBooleans) {
	CHECK_EQ(check("b = i && b;"), "operand-type-mismatch@2:5");
	CHECK_EQ(check("b = !i;"), "operand-type-mismatch@2:6");
}

TEST(comparisons) {
	CHECK_EQ(check("b = c < c;"),
			 "operand-type-mismatch@2:5 operand-type-mismatch@2:9");
	CHECK_EQ(check("b = i == c;"), "operand-type-mismatch@2:5");
	CHECK_EQ(check("b = a == a;"), "operand-type-mismatch@2:5");
	CHECK_EQ(check("b = g == g;"), "operand-type-mismatch@2:5");
}

TEST(assignments) {
	CHECK_EQ(check("i = c;"), "assignment-type-mismatch@2:5");
	CHECK_EQ(check("i = i < 2;"), "assignment-type-mismatch@2:5");
	CHECK_EQ(check("a[0] = c;"), "assignment-type-mismatch@2:8");
	CHECK_EQ(check("1 = i;"), "invalid-assignment-target@2:1");
	CHECK_EQ(check("g = i;"), "invalid-assignment-target@2:1");
	CHECK_EQ(check("(i + 1)++;"), "invalid-assignment-target@2:1");
	CHECK_EQ(problems("x: integer = \"hi\";"), "assignment-type-mismatch@1:14");
}

TEST(functionCalls) {
	CHECK_EQ(check("writechar(65);"), "argument-type-mismatch@2:11");
	CHECK_EQ(check("writechar();"), "wrong-argument-count@2:1");
	CHECK_EQ(check("writechar(c, 1);"), "wrong-argument-count@2:1");
	CHECK_EQ(check("i(1);"), "not-a-function@2:1");
	CHECK_EQ(check("i = g(1, b, c, s, m, m);"), "argument-type-mismatch@2:19");
	CHECK_EQ(problems("p: function void ();\nf: function void () = {\n"
					  "  x: integer = p(); print p();\n}"),
			 "assignment-type-mismatch@3:16 print-type-mismatch@3:27");
}

TEST(returns) {
	CHECK_EQ(check("return b;"), "return-type-mismatch@2:8");
	CHECK_EQ(check("return;"), "return-type-mismatch@2:1");
	CHECK_EQ(problemsIn("\nreturn 5;"), "return-type-mismatch@2:8");
	CHECK_EQ(problemsIn("return;"), "");
}

TEST(arrays) {
	CHECK_EQ(check("i = a[b];"), "index-type-mismatch@2:7");
	CHECK_EQ(check("i = i[0];"), "not-an-array@2:5");
	CHECK_EQ(check("c = m[0];"), "assignment-type-mismatch@2:5");
	CHECK_EQ(problems("a: array [2] integer = {1, 'c'};"),
			 "assignment-type-mismatch@1:28");
	CHECK_EQ(problems("a: array [2] integer = {1, 2, 3};"),
			 "wrong-initializer-count@1:24");
	CHECK_EQ(problems("a: array [] integer;"), "missing-array-size@1:4");
	CHECK_EQ(problems("a: integer = {1};"), "assignment-type-mismatch@1:14");
}

TEST(nestedValueLists) {
	CHECK_EQ(problems("m: array [2] array [2] integer = {{1, 2}, {3, 4}};"),
			 "");
	CHECK_EQ(problems("m: array [2] array [2] integer = {{1, 2}, {3}};"),
			 "wrong-initializer-count@1:43");
	CHECK_EQ(problems("m: array [1] array [2] integer = {{1, 'c'}};"),
			 "assignment-type-mismatch@1:39");
	CHECK_EQ(problems("m: array [2] array [1] integer = {{1}, 2};"),
			 "assignment-type-mismatch@1:40");
	CHECK_EQ(problems("a: array [1] integer = {{1}};"),
			 "assignment-type-mismatch@1:25");
	CHECK_EQ(problems("a: array [0] integer = {};"), "");
}

TEST(missingReturn) {
	const auto in = [](const string &body) {
		return problems("f: function integer (b: boolean) = {" + body + "}");
	};
	CHECK_EQ(in(""), "missing-return@1:1");
	CHECK_EQ(in("return 1;"), "");
	CHECK_EQ(in("if (b) return 1;"), "missing-return@1:1");
	CHECK_EQ(in("if (b) return 1; else { return 2; }"), "");
	CHECK_EQ(in("if (b) { return 1; } else { b = true; }"),
			 "missing-return@1:1");
	CHECK_EQ(in("for (; b;) { return 1; }"), "missing-return@1:1");
	CHECK_EQ(in("for (;;) { if (b) return 1; }"), "");
	CHECK_EQ(in("{ return 1; }"), "");
	// Void functions, prototypes and main need no return.
	CHECK_EQ(problems("f: function void () = {}\ng: function integer ();\n"
					  "main: function integer () = {}"),
			 "");
}

TEST(conditions) {
	CHECK_EQ(check("if (i) {}"), "condition-type-mismatch@2:5");
	CHECK_EQ(check("for (i = 0; i; i++) {}"), "condition-type-mismatch@2:13");
	CHECK_EQ(check("for (;;) {}"), "");
	CHECK_EQ(check("if (i == 0) {} else if (c) {}"),
			 "condition-type-mismatch@2:25");
}

TEST(declarations) {
	CHECK_EQ(problems("v: void;"), "invalid-type@1:4");
	CHECK_EQ(problems("f: function array [2] integer ();"), "invalid-type@1:13");
	CHECK_EQ(problems("a: integer = 1;\nb: integer = a;"),
			 "non-constant-initializer@2:14");
	CHECK_EQ(problems("a: integer = -(1 + 2);"), "");
	CHECK_EQ(problems("main: function void () = {}"), "invalid-main@1:16");
}

TEST(oneMistakeGivesOneError) {
	CHECK_EQ(check("i = nope + 1;"), "undefined-symbol@2:5");
	CHECK_EQ(check("b = nope(1) && nope2[3] == 'c';"),
			 "undefined-symbol@2:5 undefined-symbol@2:16");
	CHECK_EQ(check("if (nope) { i = nope2; }"),
			 "undefined-symbol@2:5 undefined-symbol@2:17");
	CHECK_EQ(check("i = (s + 1) * 2;"), "operand-type-mismatch@2:6");
}

TEST(failedExpressionsDoNotCauseASecondTypeError) {
	CHECK_EQ(check("return !notDeclared;"), "undefined-symbol@2:9");
	CHECK_EQ(check("return b == i;"), "operand-type-mismatch@2:8");
	CHECK_EQ(check("b = i + 'a';"), "operand-type-mismatch@2:9");
	CHECK_EQ(check("b = a[true];"), "index-type-mismatch@2:7");
	CHECK_EQ(check("b = writechar(65);"), "argument-type-mismatch@2:15");
	CHECK_EQ(check("b = i + nope;"), "undefined-symbol@2:9");
	CHECK_EQ(check("b = !nope && c;"),
			 "undefined-symbol@2:6 operand-type-mismatch@2:14");
}

TEST(integerLiteralsFitTheSigned64BitRange) {
	CHECK_EQ(check("i = 9223372036854775807;"), "");
	CHECK_EQ(check("i = -9223372036854775808;"), "");
	CHECK_EQ(check("i = -0009223372036854775808;"), "");
	CHECK_EQ(check("b = 9223372036854775808;"), "integer-out-of-range@2:5");
	CHECK_EQ(check("i = -9223372036854775809;"), "integer-out-of-range@2:6");
	CHECK_EQ(check("i = 18446744073709551616;"), "integer-out-of-range@2:5");
}

TEST(analysisContinuesAfterErrors) {
	CHECK_EQ(problemsIn("\nprint nope;\nx: integer = 'c';\nif (x) { x = true; }"),
			 "undefined-symbol@2:7 assignment-type-mismatch@3:14 "
			 "condition-type-mismatch@4:5 assignment-type-mismatch@4:14");
}

TEST(astIsAnnotatedWithTypes) {
	const Analysis analysis("t.bm", "b: boolean = 1 + 2 < 4;");
	ostringstream tree;
	dump(*analysis.ast, tree);
	CHECK_EQ(tree.str(), "Program [0,23]\n"
						 "  Declaration (b) [0,23]\n"
						 "    Type [3,10]\n"
						 "    Binary (<) [13,22] : boolean\n"
						 "      Binary (+) [13,18] : integer\n"
						 "        Literal (1) [13,14] : integer\n"
						 "        Literal (2) [17,18] : integer\n"
						 "      Literal (4) [21,22] : integer\n");
}
