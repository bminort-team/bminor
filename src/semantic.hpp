#pragma once

#include <set>
#include <string>
#include <vector>

#include "ast.hpp"
#include "diagnostics.hpp"
#include "symbols.hpp"

// Semantic analysis in two passes. Pass 1 collects every global name. Pass 2
// walks initializers and function bodies, resolves names, computes types and
// tracks which local variables are definitely assigned.
class SemanticAnalyzer {
  public:
	SemanticAnalyzer(SymbolTable &table, DiagnosticEngine &diagnostics)
		: table(table), diagnostics(diagnostics), scope(&table.global()) {
	}
	void analyze(Node &program);

  private:
	// Local variables that are assigned on every path to the current point.
	// `reachable` is false behind a return statement.
	struct Flow {
		std::set<const Symbol *> assigned;
		bool reachable = true;
	};
	enum class Access { Read, Write };

	SymbolTable &table;
	DiagnosticEngine &diagnostics;
	Scope *scope;
	Flow flow;
	std::set<const Symbol *> reportedUninitialized;
	std::string functionName;
	Type returnType;

	// Declarations (semantic.cpp)
	void declareGlobal(Node &node);
	Symbol *declareFunction(Node &node);
	Symbol *declareVariable(Node &node, SymbolKind kind,
							bool warnShadowing = true);
	void checkDeclaredType(const Node &node, bool parameter);
	void checkInitializer(Node &node);
	void valueList(const std::string &name, const Type &declared, Node &list);
	void globalVariable(Node &node);
	void localVariable(Node &node);
	void prototypeParameters(Node &node);
	void functionBody(Node &node);
	void reportUnused(const Scope &where);

	// Statements (semantic.cpp)
	void statement(Node &node);
	void statements(Node &block);
	void nested(Node &node, const std::string &label);
	void ifStatement(Node &node);
	void forStatement(Node &node);
	void returnStatement(Node &node);
	void condition(Node &node, const std::string &construct);
	void merge(const Flow &other);

	// Expressions (type_checker.cpp)
	const Type &expression(Node &node);
	Type computeType(Node &node);
	Type literal(const Node &node, bool negated = false);
	Type identifier(Node &node, Access access);
	Type call(Node &node);
	Type index(Node &node, Access access);
	Type unary(Node &node);
	Type postfix(Node &node);
	Type binary(Node &node);
	Type assignment(Node &node);
	Type assignmentTarget(Node &node);
	void requireOperand(const Node &operand, Type::Kind kind,
						const std::string &op);
	Symbol *resolve(const Node &node);

	SourceLocation location(const Token &token) const;
	void report(Severity severity, const std::string &code,
				const std::string &message, const Token &where, size_t length);
	void error(const std::string &code, const std::string &message,
			   const Node &node);
	void errorAtName(const std::string &code, const std::string &message,
					 const Node &node);
};
