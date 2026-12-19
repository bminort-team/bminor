#include "symbols.hpp"

#include <ostream>
#include <unordered_set>

using namespace std;

string kindName(SymbolKind kind) {
	switch (kind) {
	case SymbolKind::Function:
		return "function";
	case SymbolKind::Parameter:
		return "parameter";
	default:
		return "variable";
	}
}

string Symbol::signature() const {
	return kind == SymbolKind::Function ? type.str() : "";
}

Scope *Scope::addChild(const string &label, size_t start, size_t end) {
	auto child = make_unique<Scope>();
	child->label = label;
	child->parent = this;
	child->start = start;
	child->end = end;
	children.push_back(std::move(child));
	return children.back().get();
}

Symbol *Scope::add(Symbol symbol) {
	symbol.scope = this;
	symbols.push_back(make_unique<Symbol>(std::move(symbol)));
	return symbols.back().get();
}

Symbol *Scope::findLocal(const string &name) const {
	for (const auto &symbol : symbols) {
		if (symbol->name == name) {
			return symbol.get();
		}
	}
	return nullptr;
}

SymbolTable::SymbolTable() : root(make_unique<Scope>()) {
	root->label = "Global Scope";
	root->end = static_cast<size_t>(-1);
}

Symbol *SymbolTable::resolve(const Scope &scope, const string &name,
							 size_t offset) {
	for (const Scope *s = &scope; s; s = s->parent) {
		Symbol *symbol = s->findLocal(name);
		if (symbol && symbol->visibleFrom <= offset) {
			return symbol;
		}
	}
	return nullptr;
}

const Scope &SymbolTable::scopeAt(size_t offset) const {
	const Scope *scope = root.get();
	for (bool descended = true; descended;) {
		descended = false;
		for (const auto &child : scope->children) {
			if (child->start < offset && offset < child->end) {
				scope = child.get();
				descended = true;
				break;
			}
		}
	}
	return *scope;
}

vector<const Symbol *> SymbolTable::visibleAt(size_t offset) const {
	vector<const Symbol *> result;
	unordered_set<string> seen;
	for (const Scope *s = &scopeAt(offset); s; s = s->parent) {
		for (const auto &symbol : s->symbols) {
			if (symbol->visibleFrom <= offset &&
				seen.insert(symbol->name).second) {
				result.push_back(symbol.get());
			}
		}
	}
	return result;
}

static string position(const SourceLocation &loc) {
	return to_string(loc.line) + ":" + to_string(loc.column);
}

static void printScope(const Scope &scope, ostream &out, int depth) {
	const string indent(depth * 2, ' ');
	out << indent << scope.label << "\n";
	if (scope.symbols.empty()) {
		out << indent << "  (no new declarations)\n";
	}
	for (const auto &s : scope.symbols) {
		out << indent << "  [" << kindName(s->kind) << "] '" << s->name
			<< "' : " << s->type.str();
		if (s->hasPrototype) {
			out << "  prototype at " << position(s->declarationLoc);
		}
		if (s->kind != SymbolKind::Function || s->hasDefinition) {
			out << "  defined at " << position(s->definitionLoc);
		}
		out << "  initialized=" << (s->isInitialized ? "yes" : "no")
			<< " used=" << (s->isUsed ? "yes" : "no") << "\n";
		if (!s->references.empty()) {
			out << indent << "    references:";
			for (const auto &reference : s->references) {
				out << " " << position(reference);
			}
			out << "\n";
		}
	}
	for (const auto &child : scope.children) {
		printScope(*child, out, depth + 1);
	}
}

void SymbolTable::print(ostream &out) const {
	printScope(*root, out, 0);
}

static string jsonLocation(const SourceLocation &loc) {
	return "{\"file\": \"" + escapeJson(loc.file) +
		   "\", \"line\": " + to_string(loc.line) +
		   ", \"column\": " + to_string(loc.column) + "}";
}

static void printScopeJson(const Scope &scope, ostream &out) {
	out << "{\"scope\": \"" << escapeJson(scope.label) << "\", \"symbols\": [";
	const char *separator = "";
	for (const auto &s : scope.symbols) {
		out << separator << "\n{\"name\": \"" << s->name << "\", \"kind\": \""
			<< kindName(s->kind) << "\", \"type\": \"" << s->type.str()
			<< "\", \"scope\": \"" << escapeJson(scope.label)
			<< "\", \"definition_loc\": " << jsonLocation(s->definitionLoc)
			<< ", \"references\": [";
		for (size_t i = 0; i < s->references.size(); i++) {
			out << (i ? ", " : "") << jsonLocation(s->references[i]);
		}
		out << "], \"signature\": ";
		if (s->kind == SymbolKind::Function) {
			out << "\"" << s->signature() << "\"";
		} else {
			out << "null";
		}
		out << ", \"is_initialized\": " << (s->isInitialized ? "true" : "false")
			<< ", \"is_used\": " << (s->isUsed ? "true" : "false") << "}";
		separator = ",";
	}
	out << "], \"children\": [";
	separator = "";
	for (const auto &child : scope.children) {
		out << separator << "\n";
		printScopeJson(*child, out);
		separator = ",";
	}
	out << "]}";
}

void SymbolTable::printJson(ostream &out) const {
	printScopeJson(*root, out);
	out << "\n";
}
