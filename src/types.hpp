#pragma once

#include <memory>
#include <string>
#include <vector>

// A B-Minor type expression. `Unknown` marks expressions that already produced
// an error; it is compatible with everything, which prevents cascading errors.
struct Type {
	enum class Kind {
		Unknown,
		Integer,
		Boolean,
		Char,
		String,
		Void,
		Array,
		Function
	};

	Kind kind = Kind::Unknown;
	std::shared_ptr<const Type> element; // array element or return type
	std::vector<Type> parameters;		 // function parameters
	std::string size;					 // array size text, empty if omitted

	Type() = default;
	Type(Kind kind) : kind(kind) {
	}
	static Type array(Type element, std::string size = "");
	static Type function(Type result, std::vector<Type> parameters);

	bool is(Kind k) const {
		return kind == k;
	}
	bool unknown() const {
		return kind == Kind::Unknown;
	}
	// Atomic types are the types a variable can hold directly.
	bool atomic() const;
	std::string str() const;
};

// Structural equality. Array sizes are not part of the type.
bool sameType(const Type &a, const Type &b);
// Like sameType, but an unknown type matches any type.
bool compatible(const Type &a, const Type &b);
