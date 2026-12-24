// Expression part of SemanticAnalyzer: name resolution and type rules.
#include "semantic.hpp"

#include <charconv>
#include <cstdint>
#include <limits>

using namespace std;

using Kind = Type::Kind;

namespace {
bool isGroup(const Node &node) {
	return node.type == "Expression" && node.detail.empty() &&
		   node.children.size() == 1;
}

string quoted(const Type &type) {
	return "'" + type.str() + "'";
}
} // namespace

const Type &SemanticAnalyzer::expression(Node &node) {
	node.valueType = computeType(node);
	node.typed = true;
	return node.valueType;
}

Type SemanticAnalyzer::computeType(Node &node) {
	if (node.type == "Literal") {
		return literal(node);
	}
	if (isGroup(node)) {
		return expression(*node.children[0]);
	}
	if (node.type == "Expression") {
		return identifier(node, Access::Read);
	}
	if (node.type == "Call") {
		return call(node);
	}
	if (node.type == "Index") {
		return index(node, Access::Read);
	}
	if (node.type == "Unary") {
		return unary(node);
	}
	if (node.type == "Postfix") {
		return postfix(node);
	}
	if (node.type == "Binary") {
		return binary(node);
	}
	return Kind::Unknown; // Error nodes
}

Type SemanticAnalyzer::literal(const Node &node, bool negated) {
	if (node.first.malformed) {
		return Kind::Unknown;
	}
	const string &text = node.detail;
	if (text == "true" || text == "false") {
		return Kind::Boolean;
	}
	if (text[0] == '"') {
		return Kind::String;
	}
	if (text[0] == '\'') {
		return Kind::Char;
	}
	uint64_t magnitude = 0;
	const auto converted = from_chars(text.data(), text.data() + text.size(), magnitude);
	const uint64_t limit = static_cast<uint64_t>(numeric_limits<int64_t>::max()) +
						   (negated ? 1 : 0);
	if (converted.ec != errc{} || magnitude > limit) {
		error("integer-out-of-range", "integer literal is outside the signed 64-bit range",
			  node);
		return Kind::Unknown;
	}
	return Kind::Integer;
}

// Binds a name to its declaration and records the reference.
Symbol *SemanticAnalyzer::resolve(const Node &node) {
	const string &name = node.detail;
	Symbol *symbol = SymbolTable::resolve(*scope, name, node.name.start);
	if (!symbol) {
		symbol = table.global().findLocal(name);
		if (!symbol) {
			errorAtName("undefined-symbol", "undefined symbol '" + name + "'",
						node);
			return nullptr;
		}
		errorAtName("use-before-declaration",
					"'" + name + "' is used before its declaration at " +
						position(symbol->declarationLoc),
					node);
	}
	symbol->references.push_back(location(node.name));
	return symbol;
}

Type SemanticAnalyzer::identifier(Node &node, Access access) {
	Symbol *symbol = node.symbol = resolve(node);
	if (!symbol) {
		return Kind::Unknown;
	}
	if (access == Access::Write) {
		return symbol->type;
	}
	symbol->isUsed = true;
	if (symbol->kind == SymbolKind::Variable && symbol->scope->parent &&
		flow.reachable && !flow.assigned.count(symbol) &&
		reportedUninitialized.insert(symbol).second) {
		report(Severity::Warning, "use-before-initialization",
			   "variable '" + symbol->name +
				   "' may be used before it is initialized",
			   node.name, node.detail.size());
	}
	return symbol->type;
}

Type SemanticAnalyzer::call(Node &node) {
	Symbol *symbol = node.symbol = resolve(node);
	bool valid = true;
	for (auto &argument : node.children) {
		if (expression(*argument).unknown()) {
			valid = false;
		}
	}
	if (!symbol) {
		return Kind::Unknown;
	}
	symbol->isUsed = true;
	const Type &type = symbol->type;
	if (type.unknown()) {
		return type;
	}
	if (!type.is(Kind::Function)) {
		errorAtName("not-a-function",
					"'" + node.detail + "' has type " + quoted(type) +
						" and cannot be called",
					node);
		return Kind::Unknown;
	}
	const size_t expected = type.parameters.size();
	const size_t actual = node.children.size();
	if (expected != actual) {
		valid = false;
		errorAtName("wrong-argument-count",
					"function '" + node.detail + "' expects " +
						to_string(expected) + " argument" +
						(expected == 1 ? "" : "s") + ", got " +
						to_string(actual),
					node);
	}
	for (size_t i = 0; i < min(expected, actual); i++) {
		const Node &argument = *node.children[i];
		if (!compatible(type.parameters[i], argument.valueType)) {
			valid = false;
			error("argument-type-mismatch",
				  "argument " + to_string(i + 1) + " of '" + node.detail +
					  "' must be " + quoted(type.parameters[i]) + ", got " +
					  quoted(argument.valueType),
				  argument);
		}
	}
	return valid ? *type.element : Kind::Unknown;
}

Type SemanticAnalyzer::index(Node &node, Access access) {
	Node &base = *node.children[0], &position = *node.children[1];
	Type type;
	if (base.type == "Index") {
		type = index(base, access);
	} else if (access == Access::Write && base.type == "Expression" &&
			   !isGroup(base)) {
		type = identifier(base, access);
		// Writing through an array parameter changes the caller's array.
		if (base.symbol && base.symbol->kind == SymbolKind::Parameter) {
			base.symbol->isUsed = true;
		}
	} else {
		type = expression(base);
	}
	base.valueType = type;
	base.typed = true;

	const Type &positionType = expression(position);
	if (!compatible(positionType, Kind::Integer)) {
		error("index-type-mismatch",
			  "array index must be 'integer', got " + quoted(positionType),
			  position);
	}
	if (type.unknown()) {
		return type;
	}
	if (!type.is(Kind::Array)) {
		error("not-an-array",
			  "value of type " + quoted(type) + " cannot be indexed", base);
		return Kind::Unknown;
	}
	return positionType.is(Kind::Integer) ? *type.element : Kind::Unknown;
}

bool SemanticAnalyzer::requireOperand(const Node &operand, Kind kind,
									  const string &op) {
	if (!compatible(operand.valueType, kind)) {
		error("operand-type-mismatch",
			  "operator '" + op + "' requires " + quoted(kind) + ", got " +
				  quoted(operand.valueType),
			  operand);
	}
	return operand.valueType.is(kind);
}

Type SemanticAnalyzer::unary(Node &node) {
	Node &operand = *node.children[0];
	if (node.detail == "-" && operand.type == "Literal" &&
		operand.first.kind == "number") {
		// The magnitude of INT64_MIN fits only with its leading minus.
		operand.valueType = literal(operand, true);
		operand.typed = true;
		return operand.valueType;
	}
	expression(operand);
	const Kind kind = node.detail == "-" ? Kind::Integer : Kind::Boolean;
	return requireOperand(operand, kind, node.detail) ? kind : Kind::Unknown;
}

Type SemanticAnalyzer::postfix(Node &node) {
	Node &operand = *node.children[0];
	const Node *target = &operand;
	while (isGroup(*target)) {
		target = target->children[0].get();
	}
	expression(operand);
	if (target->type != "Index" && target->type != "Error" &&
		target->type != "Expression") {
		error("invalid-assignment-target",
			  "operator '" + node.detail + "' requires a variable", operand);
		return Kind::Unknown;
	}
	return requireOperand(operand, Kind::Integer, node.detail) ? Kind::Integer
															 : Kind::Unknown;
}

Type SemanticAnalyzer::binary(Node &node) {
	const string &op = node.detail;
	if (op == "=") {
		return assignment(node);
	}
	Node &left = *node.children[0], &right = *node.children[1];
	expression(left);
	if (op == "&&" || op == "||") {
		// The right side may be skipped, so its assignments do not count.
		const Flow before = flow;
		expression(right);
		flow = before;
		const bool leftValid = requireOperand(left, Kind::Boolean, op);
		const bool rightValid = requireOperand(right, Kind::Boolean, op);
		return leftValid && rightValid ? Kind::Boolean : Kind::Unknown;
	}
	expression(right);
	if (op == "==" || op == "!=") {
		for (const Node *operand : {&left, &right}) {
			const Type &type = operand->valueType;
			if (!type.unknown() && !type.atomic()) {
				error("operand-type-mismatch",
					  "operator '" + op + "' cannot compare values of type " +
						  quoted(type),
					  *operand);
				return Kind::Unknown;
			}
		}
		if (!compatible(left.valueType, right.valueType)) {
			error("operand-type-mismatch",
				  "operator '" + op + "' requires operands of the same type, got " +
					  quoted(left.valueType) + " and " +
					  quoted(right.valueType),
				  node);
			return Kind::Unknown;
		}
		return left.valueType.unknown() || right.valueType.unknown()
				   ? Kind::Unknown : Kind::Boolean;
	}
	const bool leftValid = requireOperand(left, Kind::Integer, op);
	const bool rightValid = requireOperand(right, Kind::Integer, op);
	if (!leftValid || !rightValid) {
		return Kind::Unknown;
	}
	const bool ordering = op == "<" || op == "<=" || op == ">" || op == ">=";
	return ordering ? Kind::Boolean : Kind::Integer;
}

// Types the left side of an assignment without counting it as a read.
Type SemanticAnalyzer::assignmentTarget(Node &node) {
	Type type;
	if (isGroup(node)) {
		type = assignmentTarget(*node.children[0]);
	} else if (node.type == "Expression") {
		type = identifier(node, Access::Write);
		if (type.is(Kind::Function)) {
			error("invalid-assignment-target",
				  "cannot assign to function '" + node.detail + "'", node);
			type = Kind::Unknown;
		}
	} else if (node.type == "Index") {
		type = index(node, Access::Write);
	} else {
		expression(node);
		if (node.type != "Error") {
			error("invalid-assignment-target",
				  "left side of '=' must be a variable or an array element",
				  node);
		}
	}
	node.valueType = type;
	node.typed = true;
	return type;
}

Type SemanticAnalyzer::assignment(Node &node) {
	Node &left = *node.children[0], &right = *node.children[1];
	const Type target = assignmentTarget(left);
	const Type &value = expression(right);
	const bool typesMatch = compatible(target, value);
	if (!typesMatch) {
		error("assignment-type-mismatch",
			  "cannot assign " + quoted(value) + " to " + quoted(target),
			  right);
	}
	const Node *name = &left;
	while (isGroup(*name)) {
		name = name->children[0].get();
	}
	if (name->type == "Expression" && name->symbol) {
		flow.assigned.insert(name->symbol);
		if (!reportedUninitialized.count(name->symbol)) {
			name->symbol->isInitialized = true;
		}
	}
	return typesMatch && !value.unknown() ? target : Kind::Unknown;
}
