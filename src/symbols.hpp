#pragma once

#include <cstddef>
#include <iosfwd>
#include <memory>
#include <string>
#include <vector>

#include "diagnostics.hpp"
#include "types.hpp"

struct Scope;

enum class SymbolKind { Variable, Function, Parameter };
std::string kindName(SymbolKind kind);

struct Symbol {
	std::string name;
	SymbolKind kind = SymbolKind::Variable;
	Type type; // for functions: the signature
	Scope *scope = nullptr;
	SourceLocation definitionLoc;
	std::vector<SourceLocation> references;
	bool isInitialized = false;
	bool isUsed = false;

	// First declaration; a prototype may precede the definition.
	SourceLocation declarationLoc;
	bool hasPrototype = false, hasDefinition = false;

	// The name can be used from this byte offset on.
	size_t visibleFrom = 0;

	// Parameter types and return type; empty for other symbols.
	std::string signature() const;
};

// A node of the scope tree. It covers the byte range [start, end].
struct Scope {
	std::string label;
	Scope *parent = nullptr;
	size_t start = 0, end = 0;
	std::vector<std::unique_ptr<Symbol>> symbols;
	std::vector<std::unique_ptr<Scope>> children;

	Scope *addChild(const std::string &label, size_t start, size_t end);
	Symbol *add(Symbol symbol);
	Symbol *findLocal(const std::string &name) const;
};

class SymbolTable {
  public:
	SymbolTable();

	Scope &global() {
		return *root;
	}
	const Scope &global() const {
		return *root;
	}

	// Finds the innermost declaration of `name` that is visible at `offset`.
	static Symbol *resolve(const Scope &scope, const std::string &name,
						   size_t offset);
	// The innermost scope that contains `offset`.
	const Scope &scopeAt(size_t offset) const;
	// Symbols visible at `offset`, innermost first, without shadowed ones.
	std::vector<const Symbol *> visibleAt(size_t offset) const;

	void print(std::ostream &out) const;
	void printJson(std::ostream &out) const;

  private:
	std::unique_ptr<Scope> root;
};
