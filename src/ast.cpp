#include "ast.hpp"

#include <ostream>

using namespace std;

void dump(const Node &node, ostream &out, size_t depth) {
	out << string(depth * 2, ' ') << node.type;
	if (!node.detail.empty()) {
		out << " (" << node.detail << ")";
	}
	out << " [" << node.start << "," << node.end << "]";
	if (node.typed) {
		out << " : " << node.valueType.str();
	}
	out << "\n";
	for (const auto &child : node.children) {
		dump(*child, out, depth + 1);
	}
}
