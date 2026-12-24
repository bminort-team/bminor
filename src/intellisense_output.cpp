// Text output of completion and hover results.
#include "intellisense.hpp"

#include <iomanip>
#include <ostream>

using namespace std;

void printCompletion(ostream &out, const CompletionResult &result) {
	out << "Context: " << contextName(result.context) << ", prefix: \""
		<< result.prefix << "\"";
	if (!result.expected.unknown()) {
		out << ", expected type: " << result.expected.str();
	}
	out << "\n";
	if (result.items.empty()) {
		out << "(no suggestions)\n";
		return;
	}
	size_t width = 5;
	for (const auto &item : result.items) {
		width = max(width, item.label.size());
	}
	const auto row = [&](const string &label, const string &kind,
						 const string &detail) {
		out << left << setw(static_cast<int>(width) + 2) << label << setw(11)
			<< kind << detail << "\n";
	};
	row("Label", "Kind", "Detail");
	for (const auto &item : result.items) {
		row(item.label, item.kind, item.detail);
	}
}

void printHover(ostream &out, const Symbol &symbol) {
	out << "Name:        " << symbol.name << "\n"
		<< "Kind:        " << kindName(symbol.kind) << "\n"
		<< "Type:        " << symbol.type.str() << "\n";
	if (symbol.kind == SymbolKind::Function) {
		out << "Signature:   " << symbol.name << symbol.signature() << "\n";
	}
	out << "Scope:       " << symbol.scope->label << "\n"
		<< "Declared at: " << symbol.declarationLoc.file << ":"
		<< position(symbol.declarationLoc) << "\n";
	if (symbol.hasPrototype && symbol.hasDefinition) {
		out << "Defined at:  " << symbol.definitionLoc.file << ":"
			<< position(symbol.definitionLoc) << "\n";
	}
	out << "References:  " << symbol.references.size() << "\n";
}
