#pragma once

#include <iosfwd>
#include <memory>
#include <string>
#include <vector>

#include "token.hpp"
#include "types.hpp"

struct Symbol;

// Generic AST node. Child layout by node type:
//   Function     return Type, parameter Declarations..., [body]
//   Declaration  Type, [value or Initializer]
//   If           condition, then, [else]
//   For          init, condition, step, body (omitted parts are "Empty")
//   Index        array, index
//   Call         arguments (the callee name is `detail`)
struct Node {
	std::string type, detail;
	size_t start = 0, end = 0;
	std::vector<std::unique_ptr<Node>> children;

	Token first; // first token of the node
	Token name;	 // identifier or operator token that `detail` refers to

	// Annotations written by semantic analysis.
	Type valueType;
	bool typed = false;
	Symbol *symbol = nullptr;
};

// Writes the tree as text; typed expressions show their type.
void dump(const Node &node, std::ostream &out, size_t depth = 0);
