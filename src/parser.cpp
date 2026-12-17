#include "parser.hpp"

#include <algorithm>

using namespace std;

namespace {
int precedence(const string &op) {
	static const vector<vector<string>> levels = {
		{"="},		{"||"}, {"&&"}, {"==", "!="}, {"<", ">", "<=", ">="},
		{"+", "-"}, {"*", "/", "%"}, {"^"}};
	for (size_t i = 0; i < levels.size(); i++) {
		if (find(levels[i].begin(), levels[i].end(), op) != levels[i].end()) {
			return static_cast<int>(i) + 1;
		}
	}
	return -1;
}

bool isUnterminated(const Token &token) {
	return (token.kind == "string" || token.kind == "char") &&
		   (token.value.size() < 2 || token.value.back() != token.value[0]);
}

string describe(const Token &token) {
	return token.kind == "eof" ? "end of file" : "'" + token.value + "'";
}
} // namespace

Parser::Parser(const vector<Token> &all, DiagnosticEngine &diagnostics)
	: diagnostics(diagnostics) {
	for (const auto &x : all) {
		if (x.kind != "space" && x.kind != "comment" && x.kind != "error") {
			t.push_back(x);
		}
	}
}

const Token &Parser::at(size_t d) const {
	return t[min(p + d, t.size() - 1)];
}

bool Parser::is(const string &value) const {
	return at().value == value;
}

bool Parser::take(const string &value) {
	if (!is(value)) {
		return false;
	}
	p++;
	return true;
}

bool Parser::typeStart() const {
	return is("array") || is("integer") || is("boolean") || is("char") ||
		   is("string") || is("void");
}

bool Parser::declarationStart() const {
	return at().kind == "identifier" && at(1).value == ":";
}

// Reports at most one error per token, so one mistake is not repeated.
void Parser::report(const string &code, const string &message,
					const Token &where) {
	if (lastErrorToken == p) {
		return;
	}
	lastErrorToken = p;
	diagnostics.report(Severity::Error, "parser", code, message, where.line,
					   where.col, where.start, where.end - where.start);
}

void Parser::unexpected(const string &expected) {
	const string message =
		"unexpected " + describe(at()) + ", expected " + expected;
	report("unexpected-token", message, at());
	throw SyntaxError(message);
}

Parser::Nesting::Nesting(Parser &parser) : parser(parser) {
	if (parser.nesting >= maxNesting) {
		parser.report("nesting-too-deep", "code is nested too deeply",
					  parser.at());
		throw SyntaxError("nesting too deep");
	}
	parser.nesting++;
}

void Parser::need(const string &value) {
	if (!take(value)) {
		unexpected("'" + value + "'");
	}
}

// Expects a delimiter. If it is missing, reports that and carries on.
void Parser::close(const string &value) {
	if (take(value)) {
		return;
	}
	if (p && isUnterminated(t[p - 1])) {
		return; // the open literal swallowed the delimiter
	}
	// Point right behind the previous token, where the delimiter belongs.
	Token where = p ? t[p - 1] : at();
	where.col += static_cast<int>(where.end - where.start);
	where.start = where.end++;
	report("missing-delimiter",
		   "missing '" + value + "' before " + describe(at()), where);
}

// Skips to the end of the current statement without leaving its block.
void Parser::skipStatement() {
	int depth = 0;
	while (at().kind != "eof") {
		if (depth == 0 && (is("}") || declarationStart())) {
			return;
		}
		if (depth == 0 && take(";")) {
			return;
		}
		if (is("{")) {
			depth++;
		} else if (is("}") && --depth == 0) {
			p++;
			return;
		}
		p++;
	}
}

// Skips to the next global declaration.
void Parser::skipDeclaration() {
	int depth = 0;
	while (at().kind != "eof" && !(depth == 0 && declarationStart())) {
		if (is("{")) {
			depth++;
		} else if (is("}") && depth > 0) {
			depth--;
		}
		p++;
	}
}

unique_ptr<Node> Parser::node(const string &type, const string &detail) const {
	auto n = make_unique<Node>();
	n->type = type;
	n->detail = detail;
	n->first = n->name = at();
	n->start = n->end = at().start;
	return n;
}

void Parser::finish(Node &n) const {
	n.end = p ? max(n.start, t[p - 1].end) : n.start;
	// An unterminated block reaches past the last parsed token.
	for (const auto &child : n.children) {
		n.end = max(n.end, child->end);
	}
}

unique_ptr<Node> Parser::errorNode() const {
	return node("Error");
}

Token Parser::identifier() {
	if (at().kind != "identifier") {
		unexpected("an identifier");
	}
	return t[p++];
}

unique_ptr<Node> Parser::parse() {
	auto root = node("Program");
	root->start = 0;
	while (at().kind != "eof") {
		const size_t old = p;
		try {
			root->children.push_back(declaration());
		} catch (const SyntaxError &) {
			if (p == old && !declarationStart()) {
				p++;
			}
			skipDeclaration();
			if (p == old) {
				p++; // always make progress
			}
		}
	}
	root->end = t.back().end;
	return root;
}

unique_ptr<Node> Parser::type() {
	const Nesting guard(*this);
	auto n = node("Type");
	if (take("array")) {
		need("[");
		string size;
		if (at().kind == "number") {
			size = t[p++].value;
		}
		close("]");
		n->children.push_back(type());
		n->valueType = Type::array(n->children[0]->valueType, size);
	} else if (typeStart()) {
		static const vector<pair<string, Type::Kind>> kinds = {
			{"integer", Type::Kind::Integer}, {"boolean", Type::Kind::Boolean},
			{"char", Type::Kind::Char},		  {"string", Type::Kind::String},
			{"void", Type::Kind::Void}};
		for (const auto &kind : kinds) {
			if (is(kind.first)) {
				n->valueType = kind.second;
			}
		}
		p++;
	} else {
		// Keep the declaration, with an unknown type.
		report("unexpected-token",
			   "unexpected " + describe(at()) + ", expected a type", at());
		if (at().kind == "identifier" && !declarationStart()) {
			p++;
		}
	}
	finish(*n);
	return n;
}

unique_ptr<Node> Parser::primary() {
	const Nesting guard(*this);
	auto n = node("Expression");
	if (take("(")) {
		n->children.push_back(expr());
		close(")");
	} else if (at().kind == "identifier") {
		n->name = identifier();
		n->detail = n->name.value;
		if (take("(")) {
			n->type = "Call";
			calls.push_back({n->name.start, n->name.end});
			expressionList(*n, ")");
		}
	} else if (at().kind == "number" || at().kind == "string" ||
			   at().kind == "char" || is("true") || is("false")) {
		n->type = "Literal";
		n->detail = at().value;
		p++;
	} else if (is("!") || is("-")) {
		n->type = "Unary";
		n->detail = at().value;
		p++;
		n->children.push_back(primary());
	} else {
		unexpected("an expression");
	}
	finish(*n);

	while (is("[") || is("++") || is("--")) {
		auto outer = node(is("[") ? "Index" : "Postfix");
		outer->first = n->first;
		outer->start = n->start;
		outer->children.push_back(std::move(n));
		if (take("[")) {
			outer->children.push_back(expr());
			close("]");
		} else {
			outer->detail = t[p++].value;
		}
		finish(*outer);
		n = std::move(outer);
	}
	return n;
}

unique_ptr<Node> Parser::expr(int minimum) {
	auto left = primary();
	while (at().kind == "operator") {
		const string op = at().value;
		const int level = precedence(op);
		if (level < minimum) {
			break;
		}
		auto n = node("Binary", op);
		p++;
		n->first = left->first;
		n->start = left->start;
		n->children.push_back(std::move(left));
		// "=" and "^" are right-associative.
		n->children.push_back(expr(level + (op == "=" || op == "^" ? 0 : 1)));
		finish(*n);
		left = std::move(n);
	}
	return left;
}

void Parser::expressionList(Node &parent, const string &closing) {
	if (!is(closing)) {
		do {
			parent.children.push_back(expr());
		} while (take(","));
	}
	close(closing);
}

// Parses an expression followed by `closing`. After a syntax error it skips to
// that delimiter and yields an Error node, so the enclosing node survives.
unique_ptr<Node> Parser::guardedExpr(const string &closing) {
	auto error = errorNode();
	try {
		return expr();
	} catch (const SyntaxError &) {
		int depth = 0;
		while (at().kind != "eof" && !is(";") && !is("}") &&
			   !declarationStart() &&
			   !(depth == 0 && (is(closing) || (closing == ")" && is("{"))))) {
			depth += is("(") || is("[");
			depth -= is(")") || is("]");
			p++;
		}
		lastErrorToken = p;
		error->end = max(error->start, at().start);
		return error;
	}
}

unique_ptr<Node> Parser::optionalExpr(const string &closing) {
	return is(closing) ? node("Empty") : guardedExpr(closing);
}

unique_ptr<Node> Parser::initializer() {
	auto n = node("Initializer");
	need("{");
	const Nesting guard(*this);
	if (!is("}")) {
		do {
			n->children.push_back(is("{") ? initializer() : expr());
		} while (take(","));
	}
	close("}");
	finish(*n);
	return n;
}

unique_ptr<Node> Parser::declaration(bool parameter) {
	auto n = node("Declaration");
	n->name = identifier();
	n->detail = n->name.value;
	need(":");
	decls.push_back({n->name.start, n->name.end});
	if (!parameter && take("function")) {
		n->type = "Function";
		functionRest(*n);
	} else {
		n->children.push_back(type());
		if (!parameter) {
			if (take("=")) {
				n->children.push_back(is("{") ? initializer()
											  : guardedExpr(";"));
			}
			close(";");
		}
	}
	finish(*n);
	return n;
}

void Parser::functionRest(Node &function) {
	function.children.push_back(type());
	need("(");
	if (!is(")")) {
		do {
			function.children.push_back(declaration(true));
		} while (take(","));
	}
	close(")");
	if (is("{")) {
		close("=");
	}
	if (take("=") || is("{")) {
		function.children.push_back(statement());
	} else {
		close(";");
	}
}

unique_ptr<Node> Parser::block() {
	auto n = node("Block");
	need("{");
	while (!is("}") && at().kind != "eof") {
		// A function header in the first column starts a new global
		// declaration: the closing brace of this block is missing.
		if (declarationStart() && at(2).value == "function" && at().col == 1) {
			break;
		}
		const size_t old = p;
		try {
			n->children.push_back(declarationStart() ? declaration()
													 : statement());
		} catch (const SyntaxError &) {
			if (p == old) {
				p++;
			}
			skipStatement();
		}
	}
	const bool closed = is("}");
	close("}");
	finish(*n);
	if (!closed) {
		// The block stays open up to the next token or past the end of file.
		n->end = at().start + (at().kind == "eof" ? 1 : 0);
	}
	return n;
}

unique_ptr<Node> Parser::statement() {
	const Nesting guard(*this);
	if (is("{")) {
		return block();
	}
	auto n = node("Statement");
	if (take("if")) {
		n->type = "If";
		need("(");
		n->children.push_back(guardedExpr(")"));
		close(")");
		n->children.push_back(statement());
		if (take("else")) {
			n->children.push_back(statement());
		}
	} else if (take("for")) {
		n->type = "For";
		need("(");
		for (const char *closing : {";", ";", ")"}) {
			n->children.push_back(optionalExpr(closing));
			close(closing);
		}
		n->children.push_back(statement());
	} else if (take("return")) {
		n->type = "Return";
		if (!is(";")) {
			n->children.push_back(guardedExpr(";"));
		}
		close(";");
	} else if (take("print")) {
		n->type = "Print";
		if (!is(";")) {
			do {
				n->children.push_back(guardedExpr(";"));
			} while (take(","));
		}
		close(";");
	} else if (take(";")) {
		n->type = "Empty";
	} else {
		n->type = "ExpressionStatement";
		n->children.push_back(expr());
		close(";");
	}
	finish(*n);
	return n;
}
