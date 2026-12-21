// Declarations, scopes and statements. Expressions are in type_checker.cpp.
#include "semantic.hpp"

#include <algorithm>
#include <iterator>

using namespace std;

using Kind = Type::Kind;

namespace {
bool hasBody(const Node &function) {
	return function.children.size() > 1 &&
		   function.children.back()->type != "Declaration";
}

size_t parameterEnd(const Node &function) {
	return function.children.size() - (hasBody(function) ? 1 : 0);
}

bool isConstant(const Node &node) {
	if (node.type == "Literal" || node.type == "Error") {
		return true;
	}
	const bool foldable =
		node.type == "Initializer" || node.type == "Unary" ||
		(node.type == "Binary" && node.detail != "=") ||
		(node.type == "Expression" && node.detail.empty());
	return foldable && all_of(node.children.begin(), node.children.end(),
							  [](const auto &c) { return isConstant(*c); });
}
} // namespace

SourceLocation SemanticAnalyzer::location(const Token &token) const {
	return {diagnostics.file(), token.line, token.col, token.start};
}

void SemanticAnalyzer::report(Severity severity, const string &code,
							  const string &message, const Token &where,
							  size_t length) {
	diagnostics.report(severity, "semantic", code, message, where.line,
					   where.col, where.start, length);
}

void SemanticAnalyzer::error(const string &code, const string &message,
							 const Node &node) {
	report(Severity::Error, code, message, node.first, node.end - node.start);
}

void SemanticAnalyzer::errorAtName(const string &code, const string &message,
								   const Node &node) {
	report(Severity::Error, code, message, node.name, node.detail.size());
}

void SemanticAnalyzer::analyze(Node &program) {
	for (auto &child : program.children) {
		declareGlobal(*child);
	}
	for (auto &child : program.children) {
		if (child->type == "Function") {
			functionBody(*child);
		} else {
			globalVariable(*child);
		}
	}
	reportUnused(table.global());
}

// ---- Declarations ----

void SemanticAnalyzer::declareGlobal(Node &node) {
	if (node.type == "Function") {
		node.symbol = declareFunction(node);
	} else {
		checkDeclaredType(node, false);
		node.symbol = declareVariable(node, SymbolKind::Variable);
		if (node.symbol) {
			node.symbol->isInitialized = true; // globals start as zero
		}
	}
}

// Registers a prototype or definition, merging it with an earlier prototype.
Symbol *SemanticAnalyzer::declareFunction(Node &node) {
	const Type &result = node.children[0]->valueType;
	if (!result.unknown() && !result.atomic() && !result.is(Kind::Void)) {
		error("invalid-type",
			  "function cannot return '" + result.str() + "'",
			  *node.children[0]);
	}
	vector<Type> parameters;
	for (size_t i = 1; i < parameterEnd(node); i++) {
		checkDeclaredType(*node.children[i], true);
		parameters.push_back(node.children[i]->children[0]->valueType);
	}
	const Type type = Type::function(result, parameters);
	if (scope == &table.global() && node.detail == "main" &&
		!compatible(result, Kind::Integer)) {
		error("invalid-main", "function 'main' must return 'integer'",
			  *node.children[0]);
	}

	const bool defines = hasBody(node);
	Symbol *symbol = scope->findLocal(node.detail);
	if (symbol && !symbol->type.is(Kind::Function)) {
		errorAtName("duplicate-declaration",
					"'" + node.detail + "' is already declared at " +
						to_string(symbol->definitionLoc.line) + ":" +
						to_string(symbol->definitionLoc.column),
					node);
		return nullptr;
	}
	if (!symbol) {
		Symbol fresh;
		fresh.name = node.detail;
		fresh.kind = SymbolKind::Function;
		fresh.type = type;
		fresh.declarationLoc = fresh.definitionLoc = location(node.name);
		fresh.visibleFrom = node.name.end;
		symbol = scope->add(std::move(fresh));
	} else if (!compatible(symbol->type, type)) {
		errorAtName("conflicting-declaration",
					"declaration of '" + node.detail + "' as " + type.str() +
						" conflicts with " + symbol->type.str() + " at " +
						to_string(symbol->declarationLoc.line) + ":" +
						to_string(symbol->declarationLoc.column),
					node);
	} else if (defines && symbol->hasDefinition) {
		errorAtName("duplicate-declaration",
					"function '" + node.detail + "' is already defined at " +
						to_string(symbol->definitionLoc.line) + ":" +
						to_string(symbol->definitionLoc.column),
					node);
		return nullptr;
	}
	if (defines && !symbol->hasDefinition) {
		symbol->hasDefinition = symbol->isInitialized = true;
		symbol->definitionLoc = location(node.name);
	} else if (!defines && !symbol->hasDefinition) {
		symbol->hasPrototype = true;
	}
	return symbol;
}

Symbol *SemanticAnalyzer::declareVariable(Node &node, SymbolKind kind,
										  bool warnShadowing) {
	if (const Symbol *previous = scope->findLocal(node.detail)) {
		errorAtName("duplicate-declaration",
					"'" + node.detail + "' is already declared at " +
						to_string(previous->definitionLoc.line) + ":" +
						to_string(previous->definitionLoc.column),
					node);
		return nullptr;
	}
	if (scope->parent && warnShadowing) {
		const Symbol *outer = SymbolTable::resolve(*scope->parent, node.detail,
												   node.name.start);
		if (outer) {
			report(Severity::Warning, "shadowed-declaration",
				   kindName(kind) + " '" + node.detail +
					   "' shadows the outer declaration at " +
					   to_string(outer->declarationLoc.line) + ":" +
					   to_string(outer->declarationLoc.column),
				   node.name, node.detail.size());
		}
	}
	Symbol symbol;
	symbol.name = node.detail;
	symbol.kind = kind;
	symbol.type = node.children[0]->valueType;
	symbol.declarationLoc = symbol.definitionLoc = location(node.name);
	symbol.visibleFrom = node.end;
	return scope->add(std::move(symbol));
}

// Variables hold atomic values or arrays; `void` only marks functions.
void SemanticAnalyzer::checkDeclaredType(const Node &node, bool parameter) {
	const Node &typeNode = *node.children[0];
	const Type *type = &typeNode.valueType;
	bool outermost = true;
	while (type->is(Kind::Array)) {
		if (type->size.empty() && !(parameter && outermost)) {
			error("missing-array-size",
				  "array '" + node.detail + "' needs a fixed size", typeNode);
			return;
		}
		outermost = false;
		type = type->element.get();
	}
	if (type->is(Kind::Void)) {
		error("invalid-type",
			  "'" + node.detail + "' cannot have type '" +
				  typeNode.valueType.str() + "'",
			  typeNode);
	}
}

void SemanticAnalyzer::checkInitializer(Node &node) {
	if (node.children.size() < 2) {
		return;
	}
	Node &value = *node.children[1];
	const Type &declared = node.children[0]->valueType;
	if (value.type == "Initializer") {
		valueList(node.detail, declared, value);
		return;
	}
	const Type &type = expression(value);
	// Arrays take a value list, even though the types could match.
	if (!compatible(declared, type) ||
		(declared.is(Kind::Array) && !type.unknown())) {
		error("assignment-type-mismatch",
			  "cannot initialize '" + node.detail + "' of type '" +
				  declared.str() + "' with '" + type.str() + "'",
			  value);
	}
}

// Checks a value list against the array type; nested arrays take nested lists.
void SemanticAnalyzer::valueList(const string &name, const Type &declared,
								 Node &list) {
	const bool isArray = declared.is(Kind::Array);
	if (!isArray && !declared.unknown()) {
		error("assignment-type-mismatch",
			  "cannot initialize '" + name + "' of type '" + declared.str() +
				  "' with a value list",
			  list);
	}
	// Without an array type the values are still resolved, but not compared.
	const Type element = isArray ? *declared.element : Type();
	for (auto &item : list.children) {
		if (item->type == "Initializer") {
			valueList(name, element, *item);
			continue;
		}
		const Type &type = expression(*item);
		if (!compatible(element, type) ||
			(element.is(Kind::Array) && !type.unknown())) {
			error("assignment-type-mismatch",
				  "array element must be '" + element.str() + "', got '" +
					  type.str() + "'",
				  *item);
		}
	}
	if (!isArray || declared.size.empty()) {
		return;
	}
	const string given = to_string(list.children.size());
	string size = declared.size;
	size.erase(0, min(size.find_first_not_of('0'), size.size() - 1));
	if (size != given) {
		error("wrong-initializer-count",
			  "array '" + name + "' needs " + size +
				  " values here, but the value list has " + given,
			  list);
	}
}

void SemanticAnalyzer::globalVariable(Node &node) {
	checkInitializer(node);
	if (node.children.size() > 1 && !isConstant(*node.children[1])) {
		error("non-constant-initializer",
			  "initializer of global variable '" + node.detail +
				  "' must be constant",
			  *node.children[1]);
	}
}

void SemanticAnalyzer::localVariable(Node &node) {
	checkDeclaredType(node, false);
	// The initializer cannot see the new name yet.
	checkInitializer(node);
	Symbol *symbol = declareVariable(node, SymbolKind::Variable);
	node.symbol = symbol;
	// Arrays without a value contain zeros.
	if (symbol && (node.children.size() > 1 || symbol->type.is(Kind::Array) ||
				   symbol->type.unknown())) {
		symbol->isInitialized = true;
		flow.assigned.insert(symbol);
	}
}

// Prototype parameters get a scope of their own. Their names only document the
// prototype, so they never shadow anything.
void SemanticAnalyzer::prototypeParameters(Node &node) {
	if (node.children.size() < 2) {
		return;
	}
	Scope *const outer = scope;
	scope = scope->addChild("Prototype Scope [" + node.detail + "]",
							node.children[0]->end, node.end);
	for (size_t i = 1; i < node.children.size(); i++) {
		Node &parameter = *node.children[i];
		parameter.symbol =
			declareVariable(parameter, SymbolKind::Parameter, false);
		if (parameter.symbol) {
			parameter.symbol->isInitialized = true;
		}
	}
	scope = outer;
}

void SemanticAnalyzer::functionBody(Node &node) {
	if (!hasBody(node)) {
		prototypeParameters(node);
		return;
	}
	Scope *const outerScope = scope;
	const Flow outerFlow = flow;
	const string outerName = functionName;
	const Type outerReturn = returnType;

	const Node &result = *node.children[0];
	Node &body = *node.children.back();
	scope = scope->addChild("Function Scope [" + node.detail + "]", result.end,
							node.end);
	flow = Flow();
	functionName = node.detail;
	returnType = result.valueType;
	for (size_t i = 1; i < parameterEnd(node); i++) {
		Node &parameter = *node.children[i];
		parameter.symbol = declareVariable(parameter, SymbolKind::Parameter);
		if (parameter.symbol) {
			parameter.symbol->isInitialized = true;
		}
	}
	// As in C, parameters and outermost locals share one scope.
	if (body.type == "Block") {
		statements(body);
	} else {
		statement(body);
	}
	// Like in C, `main` may end without a return statement.
	if (flow.reachable && functionName != "main" &&
		!returnType.is(Kind::Void) && !returnType.unknown()) {
		report(Severity::Warning, "missing-return",
			   "function '" + functionName + "' may end without returning '" +
				   returnType.str() + "'",
			   node.name, node.detail.size());
	}
	reportUnused(*scope);

	scope = outerScope;
	flow = outerFlow;
	functionName = outerName;
	returnType = outerReturn;
}

void SemanticAnalyzer::reportUnused(const Scope &where) {
	for (const auto &symbol : where.symbols) {
		if (symbol->kind == SymbolKind::Variable && !symbol->isUsed) {
			const SourceLocation &loc = symbol->definitionLoc;
			diagnostics.report(Severity::Info, "semantic", "unused-variable",
							   "variable '" + symbol->name +
								   "' is declared but never read",
							   loc.line, loc.column, loc.offset,
							   symbol->name.size());
		}
	}
	// Function scopes report on their own.
	if (where.parent) {
		for (const auto &child : where.children) {
			if (child->label.rfind("Function", 0) != 0) {
				reportUnused(*child);
			}
		}
	}
}

// ---- Statements ----

void SemanticAnalyzer::statements(Node &block) {
	for (auto &child : block.children) {
		statement(*child);
	}
}

void SemanticAnalyzer::statement(Node &node) {
	if (node.type == "Declaration") {
		localVariable(node);
	} else if (node.type == "Function") {
		errorAtName("nested-function",
					"function '" + node.detail +
						"' cannot be declared inside another function",
					node);
		node.symbol = declareFunction(node);
		functionBody(node);
	} else if (node.type == "Block") {
		nested(node, "nested block");
	} else if (node.type == "If") {
		ifStatement(node);
	} else if (node.type == "For") {
		forStatement(node);
	} else if (node.type == "Return") {
		returnStatement(node);
	} else if (node.type == "Print") {
		for (auto &value : node.children) {
			const Type &type = expression(*value);
			if (!type.unknown() && !type.atomic()) {
				error("print-type-mismatch",
					  "cannot print a value of type '" + type.str() + "'",
					  *value);
			}
		}
	} else if (node.type == "ExpressionStatement") {
		expression(*node.children[0]);
	}
}

// Analyzes the body of a control structure; only a block opens a scope.
void SemanticAnalyzer::nested(Node &node, const string &label) {
	if (node.type != "Block") {
		statement(node);
		return;
	}
	scope = scope->addChild("Block Scope [" + label + "]", node.start, node.end);
	statements(node);
	scope = scope->parent;
}

void SemanticAnalyzer::condition(Node &node, const string &construct) {
	const Type &type = expression(node);
	if (!compatible(type, Kind::Boolean)) {
		error("condition-type-mismatch",
			  "condition of '" + construct + "' must be 'boolean', got '" +
				  type.str() + "'",
			  node);
	}
}

// Joins two control-flow paths: only variables assigned on both stay assigned.
void SemanticAnalyzer::merge(const Flow &other) {
	if (!other.reachable) {
		return;
	}
	if (!flow.reachable) {
		flow = other;
		return;
	}
	set<const Symbol *> both;
	set_intersection(flow.assigned.begin(), flow.assigned.end(),
					 other.assigned.begin(), other.assigned.end(),
					 inserter(both, both.begin()));
	flow.assigned = both;
}

void SemanticAnalyzer::ifStatement(Node &node) {
	condition(*node.children[0], "if");
	const Flow before = flow;
	nested(*node.children[1], "if-true branch");
	const Flow afterThen = flow;
	flow = before;
	if (node.children.size() > 2) {
		nested(*node.children[2], "else branch");
	}
	merge(afterThen);
}

void SemanticAnalyzer::forStatement(Node &node) {
	Node &init = *node.children[0], &test = *node.children[1];
	Node &step = *node.children[2];
	if (init.type != "Empty") {
		expression(init);
	}
	if (test.type != "Empty") {
		condition(test, "for");
	}
	// The body may run zero times, so its assignments do not count after it.
	const Flow before = flow;
	nested(*node.children[3], "for body");
	if (step.type != "Empty") {
		expression(step);
	}
	flow = before;
	// B-Minor has no break, so only a return leaves an endless loop.
	if (test.type == "Empty" || test.detail == "true") {
		flow.reachable = false;
	}
}

void SemanticAnalyzer::returnStatement(Node &node) {
	const bool isVoid = returnType.is(Kind::Void);
	if (node.children.empty()) {
		if (!isVoid && !returnType.unknown()) {
			error("return-type-mismatch",
				  "function '" + functionName + "' must return '" +
					  returnType.str() + "'",
				  node);
		}
	} else {
		Node &value = *node.children[0];
		const Type &type = expression(value);
		if (isVoid && !type.unknown()) {
			error("return-type-mismatch",
				  "void function '" + functionName + "' cannot return a value",
				  value);
		} else if (!compatible(returnType, type)) {
			error("return-type-mismatch",
				  "function '" + functionName + "' must return '" +
					  returnType.str() + "', got '" + type.str() + "'",
				  value);
		}
	}
	flow.reachable = false;
}
