# B-Minor Front End

A command-line front end for the B-Minor language, started by Parsa Pourghasemi. Phase 1 tokenizes, parses and highlights source code. Phase 2 adds a symbol table, strict type checking, structured diagnostics, code completion and hover information.

## Team and project baseline

Parsa Pourghasemi, Kamyar Tavassoli and Kourosh Ghahremani each implemented Phase 1 independently. The team selected Parsa’s Phase 1 implementation as the shared baseline for Phase 2 and later work. The Phase 1 baseline is recorded at commit `735725a`.

| Team member | Student number | Phase 2 responsibility |
| --- | --- | --- |
| Parsa Pourghasemi (پارسا پورقاسمی) | 40113406 | Parser and AST integration, diagnostics, and IntelliSense completion and hover |
| Kamyar Tavassoli (کامیار توسلی) | 40213410 | Source analysis pipeline, symbol scopes, type representations, and semantic checking |
| Kourosh Ghahremani (کوروش قهرمانی) | 40013057 | Lexer and syntax highlighting integration, CLI, build setup, regression tests, examples, and Phase 2 documentation |

## Build and test

You need `make` and a C++17 compiler such as Clang or GCC.

```sh
make -j4        # builds ./bminor
make -j4 test   # builds and runs the tests
```

## Run

| Command | Result |
| --- | --- |
| `./bminor FILE [OUT.html]` | Colored source, `FILE.ast.txt` with typed expressions, HTML page, diagnostics |
| `./bminor FILE --check` | Errors, warnings and infos of every phase |
| `./bminor FILE --symbols` | Scope tree with all symbols |
| `./bminor FILE --complete LINE:COLUMN` | Suggestions at the cursor |
| `./bminor FILE --hover LINE:COLUMN` | Information about the symbol at the cursor |

Add `--json` to `--check` for machine-readable diagnostics. Lines and columns start at 1, and the cursor stands before the character in the given column. The exit code is 0 on success, 1 if the source has errors, and 2 for wrong usage or file problems.

Try the completion example, which suggests `result`:

```sh
./bminor examples/completion.bm --complete 3:8
```

## Examples and documentation

- [Phase 2 design, rules and limitations](docs/phase2.md)
- Phase 2 [report (PDF, Persian)](docs/phase2-report.pdf) and [grammar (PDF, Persian)](docs/phase2-grammar.pdf); edit the sources in `docs/src` and run `docs/src/build.sh`, which needs Google Chrome
- [Valid program](examples/sample.bm), its [AST](examples/sample.bm.ast.txt) and [HTML page](examples/sample.html)
- [Program with semantic errors](examples/semantic_errors.bm)
- [Incomplete program for completion](examples/completion.bm)
- [Phase 1 report (PDF)](README.pdf) and [phase 1 grammar (PDF)](docs/grammar.pdf)
