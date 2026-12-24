#include "types.hpp"

using namespace std;

Type Type::array(Type element, string size) {
	Type t(Kind::Array);
	t.element = make_shared<const Type>(std::move(element));
	t.size = std::move(size);
	return t;
}

Type Type::function(Type result, vector<Type> parameters) {
	Type t(Kind::Function);
	t.element = make_shared<const Type>(std::move(result));
	t.parameters = std::move(parameters);
	return t;
}

bool Type::atomic() const {
	return kind == Kind::Integer || kind == Kind::Boolean ||
		   kind == Kind::Char || kind == Kind::String;
}

string Type::str() const {
	switch (kind) {
	case Kind::Integer:
		return "integer";
	case Kind::Boolean:
		return "boolean";
	case Kind::Char:
		return "char";
	case Kind::String:
		return "string";
	case Kind::Void:
		return "void";
	case Kind::Array:
		return "array [" + size + "] " + element->str();
	case Kind::Function: {
		string text = "(";
		for (size_t i = 0; i < parameters.size(); i++) {
			text += (i ? ", " : "") + parameters[i].str();
		}
		return text + ") -> " + element->str();
	}
	default:
		return "unknown";
	}
}

bool compatible(const Type &a, const Type &b) {
	if (a.unknown() || b.unknown()) {
		return true;
	}
	if (a.kind != b.kind || a.parameters.size() != b.parameters.size()) {
		return false;
	}
	for (size_t i = 0; i < a.parameters.size(); i++) {
		if (!compatible(a.parameters[i], b.parameters[i])) {
			return false;
		}
	}
	return !a.element || compatible(*a.element, *b.element);
}
