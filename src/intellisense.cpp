#include "intellisense.hpp"

#include <algorithm>
#include <cctype>
#include <tuple>
#include <unordered_set>

using namespace std;

using Kind = Type::Kind;

namespace {
bool isTypeWord(const string &word) {
	static const unordered_set<string> words = {
		"array", "integer", "boolean", "char", "string", "void"};
	return words.count(word) > 0;
}

Type atomicType(const string &word) {
	for (Kind kind :
		 {Kind::Integer, Kind::Boolean, Kind::Char, Kind::String}) {
		if (Type(kind).str() == word) {
			return kind;
		}
	}
	return Kind::Unknown;
}

bool endsOperand(const Token &token) {
	return token.kind == "identifier" || token.kind == "number" ||
		   token.kind == "string" || token.kind == "char" ||
		   token.value == "true" || token.value == "false" ||
		   token.value == ")" || token.value == "]" || token.value == "++" ||
		   token.value == "--";
}

// Operand type that an operator requires; unknown if it takes several types.
Type operandType(const string &op) {
	static const unordered_set<string> integers = {
		"+", "-", "*", "/", "%", "^", "<", "<=", ">", ">="};
	if (integers.count(op)) {
		return Kind::Integer;
	}
	return op == "&&" || op == "||" || op == "!" ? Kind::Boolean
												 : Kind::Unknown;
}

string lower(string text) {
	for (char &c : text) {
		c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
	}
	return text;
}

// 0: exact prefix, 1: prefix ignoring case, 2: fuzzy, -1: no match.
// Fuzzy means that the letters of `prefix` occur in `name` in this order.
int matchRank(const string &name, const string &prefix) {
	if (name.compare(0, prefix.size(), prefix) == 0) {
		return 0;
	}
	const string n = lower(name), p = lower(prefix);
	if (n.compare(0, p.size(), p) == 0) {
		return 1;
	}
	size_t matched = 0;
	for (char c : n) {
		if (matched < p.size() && c == p[matched]) {
			matched++;
		}
	}
	return matched == p.size() ? 2 : -1;
}

// 0: has the expected type, 1: contains it (array element), 2: does not fit.
int typeRank(const Type &type, const Type &expected) {
	const Type &value = type.is(Kind::Function) ? *type.element : type;
	if (compatible(value, expected)) {
		return 0;
	}
	const Type *element = &value;
	while (element->is(Kind::Array)) {
		element = element->element.get();
		if (sameType(*element, expected)) {
			return 1;
		}
	}
	return 2;
}

struct Candidate {
	CompletionItem item;
	int match, type, order;
};

// Keeps fuzzy matches only if nothing matches the prefix, then ranks.
vector<CompletionItem> rankCandidates(vector<Candidate> candidates) {
	const bool hasPrefixMatch =
		any_of(candidates.begin(), candidates.end(),
			   [](const Candidate &c) { return c.match < 2; });
	vector<CompletionItem> items;
	sort(candidates.begin(), candidates.end(),
		 [](const Candidate &a, const Candidate &b) {
			 return tie(a.match, a.type, a.order, a.item.label) <
					tie(b.match, b.type, b.order, b.item.label);
		 });
	for (auto &c : candidates) {
		if (c.match < 2 || !hasPrefixMatch) {
			items.push_back(std::move(c.item));
		}
	}
	return items;
}
} // namespace

string contextName(CompletionContext context) {
	switch (context) {
	case CompletionContext::Statement:
		return "statement";
	case CompletionContext::Expression:
		return "expression";
	case CompletionContext::Argument:
		return "argument";
	case CompletionContext::TypeName:
		return "type";
	default:
		return "none";
	}
}

IntelliSense::IntelliSense(const Analysis &analysis) : analysis(analysis) {
	for (const auto &token : analysis.tokens) {
		if (token.kind != "space" && token.kind != "comment" &&
			token.kind != "eof") {
			code.push_back(token);
		}
	}
}

bool IntelliSense::offsetAt(int line, int column, size_t &offset) const {
	const string &source = analysis.source;
	if (line < 1 || column < 1) {
		return false;
	}
	size_t begin = 0;
	for (int i = 1; i < line; i++) {
		begin = source.find('\n', begin);
		if (begin == string::npos) {
			return false;
		}
		begin++;
	}
	const size_t end = min(source.find('\n', begin), source.size());
	offset = begin + static_cast<size_t>(column - 1);
	return offset <= end;
}

// True inside comments, strings, characters and numbers.
bool IntelliSense::insideText(size_t offset) const {
	for (const auto &token : analysis.tokens) {
		if (offset <= token.start || offset > token.end) {
			continue;
		}
		if (token.kind == "number") {
			return true;
		}
		if (token.kind != "comment" && token.kind != "string" &&
			token.kind != "char") {
			continue;
		}
		const string &text = token.value;
		const bool lineComment = text.compare(0, 2, "//") == 0;
		const bool closed =
			token.kind == "comment"
				? text.size() >= 4 && text.compare(text.size() - 2, 2, "*/") == 0
				: text.size() >= 2 && text.back() == text.front();
		if (offset < token.end || lineComment || !closed) {
			return true;
		}
	}
	return false;
}

// Index of the innermost bracket that is open before token `before`, or
// code.size(). Counts the commas between that bracket and the token.
size_t IntelliSense::openBracket(size_t before, size_t &commas) const {
	int depth = 0;
	commas = 0;
	for (size_t i = before; i-- > 0;) {
		const string &value = code[i].value;
		if (value == ")" || value == "]") {
			depth++;
		} else if (value == "(" || value == "[") {
			if (depth-- == 0) {
				return i;
			}
		} else if (value == "{" || value == "}") {
			break;
		} else if (value == "," && depth == 0) {
			commas++;
		}
	}
	return code.size();
}

// True if token `before` stands in the value list of an array declaration.
// Sets `type` to the keyword of the innermost element type.
bool IntelliSense::inValueList(size_t before, string &type) const {
	int depth = 0; // braces open between the list start and the token
	for (size_t i = before; i-- > 1;) {
		const string &value = code[i].value;
		if (value == ";") {
			return false;
		}
		if (value == "=") {
			type = code[i - 1].value;
			return depth > 0 && isTypeWord(type);
		}
		depth += value == "{" ? 1 : value == "}" ? -1 : 0;
	}
	return false;
}

size_t IntelliSense::matchingOpen(size_t close) const {
	size_t commas;
	return openBracket(close, commas);
}

Type IntelliSense::typeOfName(const Token &name) const {
	const Symbol *symbol = SymbolTable::resolve(
		analysis.symbols.scopeAt(name.start), name.value, name.start);
	return symbol ? symbol->type : Type();
}

Type IntelliSense::returnTypeAt(size_t offset) const {
	for (const auto &node : analysis.ast->children) {
		if (node->type == "Function" && node->start <= offset &&
			offset < node->end) {
			return node->children[0]->valueType;
		}
	}
	return Type();
}

// Classifies the position behind token `before - 1`.
void IntelliSense::detectContext(size_t before, size_t cursor,
								 CompletionResult &result) const {
	const Scope &scope = analysis.symbols.scopeAt(cursor);
	const auto statement = [&] {
		// Only new names can start a global declaration.
		result.context = scope.parent ? CompletionContext::Statement
									  : CompletionContext::None;
	};
	if (before == 0) {
		return statement();
	}
	const Token &previous = code[before - 1];
	const string &value = previous.value;
	const auto wordBefore = [&](size_t i) {
		return i > 0 && i <= code.size() ? code[i - 1].value : string();
	};
	size_t commas;
	const size_t open = openBracket(before, commas);
	string elementType;
	const bool startsValue = (value == "{" || value == ",") &&
							 inValueList(before, elementType);
	const bool inHeader = open < code.size() && code[open].value == "(" &&
						  isTypeWord(wordBefore(open));

	if (value == ":" || value == "function") {
		result.context = CompletionContext::TypeName;
	} else if (inHeader) {
		result.context = CompletionContext::None; // a parameter name
	} else if (endsOperand(previous)) {
		const string owner = value == ")" || value == "]"
								 ? wordBefore(matchingOpen(before - 1))
								 : string();
		const string &source = analysis.source;
		const bool newLine =
			source.find('\n', previous.end) < min(cursor, source.size());
		if (owner == "array") {
			result.context = CompletionContext::TypeName;
		} else if (owner == "if" || owner == "for" ||
				   (newLine && open == code.size() && !isTypeWord(owner))) {
			// A control header, or a statement that lacks its semicolon.
			statement();
		}
	} else if (value == ";" && open < code.size() && wordBefore(open) == "for") {
		detectOperand(before, cursor, result);
	} else if (value == ";" || value == "}" || value == "else" ||
			   (value == "{" && !startsValue)) {
		statement();
	} else if (value != "[" || wordBefore(before - 1) != "array") {
		detectOperand(before, cursor, result);
	}
}

// Handles positions where an operand starts and finds its expected type.
void IntelliSense::detectOperand(size_t before, size_t cursor,
								 CompletionResult &result) const {
	result.context = CompletionContext::Expression;
	const Token &previous = code[before - 1];
	const string &value = previous.value;
	size_t commas;
	const size_t open = openBracket(before, commas);

	// Find the call around the operand; `(` may also only group a term.
	bool direct = value == "(" || value == ",";
	Type bracketType;
	if (open < code.size() && code[open].value == "[") {
		bracketType = Kind::Integer;
		direct = value == "[";
	} else if (open > 0 && open < code.size()) {
		const Token &owner = code[open - 1];
		const auto semicolons =
			count_if(code.begin() + static_cast<long>(open),
					 code.begin() + static_cast<long>(before),
					 [](const Token &t) { return t.value == ";"; });
		if (owner.value == "for") {
			direct = value == ";";
			bracketType = semicolons == 1 ? Kind::Boolean : Kind::Unknown;
		} else if (semicolons > 0) {
			// An unclosed bracket of an earlier statement.
		} else if (owner.value == "if") {
			bracketType = Kind::Boolean;
		} else if (owner.kind == "identifier") {
			result.context = CompletionContext::Argument;
			const Type callee = typeOfName(owner);
			if (callee.is(Kind::Function) &&
				commas < callee.parameters.size()) {
				bracketType = callee.parameters[commas];
			}
		} else {
			CompletionResult outer;
			detectOperand(open, cursor, outer);
			result.context = outer.context;
			bracketType = outer.expected;
		}
	}

	string elementType;
	if (open == code.size() && (value == "{" || value == ",") &&
		inValueList(before, elementType)) {
		result.expected = atomicType(elementType);
	} else if (direct && open < code.size()) {
		result.expected = bracketType;
	} else if (value == "return") {
		result.expected = returnTypeAt(cursor);
	} else if (value == "=" || value == "==" || value == "!=") {
		if (before >= 2 && code[before - 2].kind == "identifier") {
			result.expected = typeOfName(code[before - 2]);
		} else if (before >= 2 && isTypeWord(code[before - 2].value)) {
			result.expected = atomicType(code[before - 2].value);
		}
	} else {
		result.expected = operandType(value);
	}
}

CompletionResult IntelliSense::complete(size_t offset) const {
	CompletionResult result;
	if (insideText(offset)) {
		return result;
	}
	size_t start = offset;
	for (const auto &token : code) {
		if ((token.kind == "identifier" || token.kind == "keyword") &&
			token.start < offset && offset <= token.end) {
			start = token.start;
			result.prefix = token.value.substr(0, offset - start);
		}
	}
	size_t before = 0;
	while (before < code.size() && code[before].end <= start) {
		before++;
	}
	detectContext(before, start, result);
	if (result.context == CompletionContext::None) {
		return result;
	}

	vector<Candidate> candidates;
	const auto offer = [&](const string &label, const string &kind,
						   const string &detail, int type, int order) {
		const int match = matchRank(label, result.prefix);
		if (match >= 0) {
			candidates.push_back({{label, kind, detail}, match, type, order});
		}
	};
	const auto offerWords = [&](const vector<string> &words, const char *kind,
								const char *detail, int order) {
		for (const auto &word : words) {
			offer(word, kind, detail, 0, order++);
		}
	};

	if (result.context == CompletionContext::TypeName) {
		const string previous = code[before - 1].value;
		offerWords({"integer", "boolean", "char", "string"}, "type", "type", 0);
		size_t commas;
		if (previous == "function") {
			offerWords({"void"}, "type", "type", 4);
		} else {
			offerWords({"array"}, "type", "type", 4);
			// Parameters cannot be functions; functions cannot be nested.
			if (previous == ":" && openBracket(before, commas) == code.size() &&
				!analysis.symbols.scopeAt(start).parent) {
				offerWords({"function"}, "keyword", "keyword", 5);
			}
		}
		result.items = rankCandidates(std::move(candidates));
		return result;
	}

	const bool isStatement = result.context == CompletionContext::Statement;
	int order = 0;
	for (const Symbol *symbol : analysis.symbols.visibleAt(start)) {
		const Type &type = symbol->type;
		const bool isVoid =
			type.is(Kind::Function) && type.element->is(Kind::Void);
		const int rank = typeRank(type, result.expected);
		if ((isVoid && !isStatement) ||
			(rank == 2 && result.context == CompletionContext::Argument)) {
			continue;
		}
		offer(symbol->name, kindName(symbol->kind), type.str(), rank, order++);
	}
	if (isStatement) {
		offerWords({"if", "for", "print", "return"}, "keyword", "keyword",
				   1 << 20);
	} else if (compatible(result.expected, Kind::Boolean)) {
		offerWords({"true", "false"}, "literal", "boolean", 1 << 20);
	}
	result.items = rankCandidates(std::move(candidates));
	return result;
}

const Symbol *IntelliSense::symbolAt(size_t offset) const {
	// The name that starts at `offset` wins over one that ends there.
	const Token *name = nullptr;
	for (const auto &token : code) {
		if (token.kind == "identifier" && token.start <= offset &&
			offset <= token.end) {
			name = &token;
		}
	}
	if (!name) {
		return nullptr;
	}
	vector<const Scope *> pending = {&analysis.symbols.global()};
	while (!pending.empty()) {
		const Scope *scope = pending.back();
		pending.pop_back();
		for (const auto &symbol : scope->symbols) {
			const auto isHere = [&](const SourceLocation &loc) {
				return loc.offset == name->start;
			};
			if (isHere(symbol->declarationLoc) ||
				isHere(symbol->definitionLoc) ||
				any_of(symbol->references.begin(), symbol->references.end(),
					   isHere)) {
				return symbol.get();
			}
		}
		for (const auto &child : scope->children) {
			pending.push_back(child.get());
		}
	}
	return nullptr;
}
