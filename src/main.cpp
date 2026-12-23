#include <cstdio>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

#include "analysis.hpp"
#include "highlighter.hpp"
#include "intellisense.hpp"

using namespace std;

namespace {
const char *const usage =
	"Usage: bminor <input.bm> [output.html]\n"
	"       bminor <input.bm> --check [--json]\n"
	"       bminor <input.bm> --symbols [--json]\n"
	"       bminor <input.bm> --complete LINE:COLUMN [--json]\n"
	"       bminor <input.bm> --hover LINE:COLUMN [--json]\n";

enum ExitCode { Success = 0, SourceErrors = 1, UsageError = 2 };

struct Options {
	string input, output, mode, position;
	bool json = false;
};

bool parseOptions(const vector<string> &args, Options &options) {
	for (size_t i = 0; i < args.size(); i++) {
		const string &arg = args[i];
		if (arg == "--json") {
			options.json = true;
		} else if (arg.compare(0, 2, "--") == 0) {
			const bool needsPosition = arg == "--complete" || arg == "--hover";
			if (!options.mode.empty() ||
				(!needsPosition && arg != "--check" && arg != "--symbols")) {
				return false;
			}
			options.mode = arg;
			if (needsPosition) {
				if (++i == args.size()) {
					return false;
				}
				options.position = args[i];
			}
		} else if (options.input.empty()) {
			options.input = arg;
		} else if (options.output.empty()) {
			options.output = arg;
		} else {
			return false;
		}
	}
	const bool plain = options.mode.empty();
	return !options.input.empty() && (plain ? !options.json
											: options.output.empty());
}

// Phase 1 output: AST file, HTML page and colored source.
int writeFiles(const Analysis &analysis, const Options &options) {
	const string treePath = options.input + ".ast.txt";
	const string htmlPath =
		options.output.empty() ? options.input + ".html" : options.output;
	ofstream tree(treePath), html(htmlPath);
	dump(*analysis.ast, tree);
	writeHtml(html, analysis.tokens, analysis.parser);
	tree.close();
	html.close();
	if (!tree || !html) {
		cerr << "error: cannot write " << (tree ? htmlPath : treePath) << "\n";
		return UsageError;
	}
	writeAnsi(cout, analysis.tokens, analysis.parser);
	cout.flush();
	analysis.diagnostics.printText(cerr, analysis.source);
	cerr << "AST: " << treePath << " | HTML: " << htmlPath << "\n";
	return analysis.diagnostics.hasErrors() ? SourceErrors : Success;
}

int queryPosition(const Analysis &analysis, const Options &options) {
	const IntelliSense engine(analysis);
	int line = 0, column = 0;
	char extra;
	size_t offset = 0;
	if (sscanf(options.position.c_str(), "%d:%d%c", &line, &column, &extra) !=
			2 ||
		!engine.offsetAt(line, column, offset)) {
		cerr << "error: invalid position '" << options.position << "'\n";
		return UsageError;
	}
	if (options.mode == "--complete") {
		const CompletionResult result = engine.complete(offset);
		options.json ? printCompletionJson(cout, result)
					 : printCompletion(cout, result);
		return Success;
	}
	const Symbol *symbol = engine.symbolAt(offset);
	if (!symbol) {
		cout << (options.json ? "null\n" : "(no symbol at this position)\n");
	} else {
		options.json ? printHoverJson(cout, *symbol)
					 : printHover(cout, *symbol);
	}
	return Success;
}
} // namespace

int main(int argc, char **argv) {
	Options options;
	if (!parseOptions(vector<string>(argv + 1, argv + argc), options)) {
		cerr << usage;
		return UsageError;
	}
	ifstream file(options.input, ios::binary);
	if (!file) {
		cerr << "error: cannot open " << options.input << "\n";
		return UsageError;
	}
	const string source((istreambuf_iterator<char>(file)), {});
	const Analysis analysis(options.input, source);

	if (options.mode.empty()) {
		return writeFiles(analysis, options);
	}
	if (options.mode == "--check") {
		options.json ? analysis.diagnostics.printJson(cout)
					 : analysis.diagnostics.printText(cout, source);
		return analysis.diagnostics.hasErrors() ? SourceErrors : Success;
	}
	if (options.mode == "--symbols") {
		options.json ? analysis.symbols.printJson(cout)
					 : analysis.symbols.print(cout);
		return Success;
	}
	return queryPosition(analysis, options);
}
