#include "intellisense.hpp"

#include <algorithm>
#include <unordered_set>

using namespace std;

using Kind = Type::Kind;

namespace {
bool isTypeWord(const string &word) {
	static const unordered_set<string> words = {
		"array", "integer", "boolean", "char", "string", "void"};
	return words.count(word) > 0;
}

bool endsOperand(const Token &token) {
	return token.kind == "identifier" || token.kind == "number" ||
		   token.kind == "string" || token.kind == "char" ||
		   token.value == "true" || token.value == "false" ||
		   token.value == ")" || token.value == "]" || token.value == "++" ||
		   token.value == "--";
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
		if (compatible(*element, expected)) {
			return 1;
		}
	}
	return 2;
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

size_t IntelliSense::matchingOpen(size_t close) const {
	size_t commas;
	return openBracket(close, commas);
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
	// `{` behind "type =" opens the value list of an array.
	const bool startsValue = value == "{" && wordBefore(before - 1) == "=" &&
							 isTypeWord(wordBefore(before - 2));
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
		detectOperand(before, result);
	} else if (value == ";" || value == "}" || value == "else" ||
			   (value == "{" && !startsValue)) {
		statement();
	} else if (value != "[" || wordBefore(before - 1) != "array") {
		detectOperand(before, result);
	}
}

// Handles positions where an operand starts. A call argument also gets the
// type of its parameter.
void IntelliSense::detectOperand(size_t before,
								 CompletionResult &result) const {
	result.context = CompletionContext::Expression;
	const string &previous = code[before - 1].value;
	bool atArgumentStart = previous == "(" || previous == ",";
	size_t commas;
	size_t open = openBracket(before, commas);
	// Parentheses around an argument do not change its type. Array indexes
	// and control conditions have their own expression context.
	while (open > 0 && open < code.size() && code[open].value == "(" &&
		   code[open - 1].kind != "identifier") {
		const string &owner = code[open - 1].value;
		if (owner == "if" || owner == "for" || isTypeWord(owner)) {
			return;
		}
		atArgumentStart = atArgumentStart && (owner == "(" || owner == ",");
		open = openBracket(open, commas);
	}
	if (open == 0 || open == code.size() || code[open].value != "(") {
		return;
	}
	for (size_t i = open; i < before; i++) {
		if (code[i].value == ";") {
			return; // an unclosed call of an earlier statement
		}
	}
	result.context = CompletionContext::Argument;
	const Token &name = code[open - 1];
	const Symbol *callee = SymbolTable::resolve(
		analysis.symbols.scopeAt(name.start), name.value, name.start);
	// Behind an operator, the parameter type says nothing about the operand.
	if (callee && atArgumentStart &&
		commas < callee->type.parameters.size()) {
		result.expected = callee->type.parameters[commas];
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

	vector<pair<int, CompletionItem>> ranked;
	const auto offer = [&](const string &label, const string &kind,
						   const string &detail, int rank) {
		if (label.compare(0, result.prefix.size(), result.prefix) == 0) {
			ranked.push_back({rank, {label, kind, detail}});
		}
	};
	if (result.context == CompletionContext::TypeName) {
		const string &previous = code[before - 1].value;
		for (const char *type : {"integer", "boolean", "char", "string"}) {
			offer(type, "type", "type", 0);
		}
		offer(previous == "function" ? "void" : "array", "type", "type", 0);
		// Only a global declaration can be a function.
		size_t commas;
		if (previous == ":" && openBracket(before, commas) == code.size() &&
			!analysis.symbols.scopeAt(start).parent) {
			offer("function", "keyword", "keyword", 0);
		}
	} else {
		const bool isStatement = result.context == CompletionContext::Statement;
		for (const Symbol *symbol : analysis.symbols.visibleAt(start)) {
			const Type &type = symbol->type;
			const bool isVoid =
				type.is(Kind::Function) && type.element->is(Kind::Void);
			const int rank = typeRank(type, result.expected);
			if (rank < 2 && (isStatement || !isVoid)) {
				offer(symbol->name, kindName(symbol->kind), type.str(), rank);
			}
		}
		if (isStatement) {
			for (const char *word : {"if", "for", "print", "return"}) {
				offer(word, "keyword", "keyword", 0);
			}
		} else if (compatible(result.expected, Kind::Boolean)) {
			offer("true", "literal", "boolean", 0);
			offer("false", "literal", "boolean", 0);
		}
	}
	// Best type first; inside one rank, names of inner scopes stay first.
	stable_sort(ranked.begin(), ranked.end(), [](const auto &a, const auto &b) {
		return a.first < b.first;
	});
	for (auto &entry : ranked) {
		result.items.push_back(std::move(entry.second));
	}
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
