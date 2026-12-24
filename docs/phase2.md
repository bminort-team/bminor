# Phase 2: semantic analysis and IntelliSense

The rules follow section 7.3 and appendix B of *Introduction to Compilers and Language Design*, second edition.

## Team

| نام | شمارهٔ دانشجویی |
| --- | --- |
| پارسا پورقاسمی | 40113406 |
| کامیار توسلی | 40213410 |
| کوروش قهرمانی | 40013057 |

## Structure

`Analysis` runs the phases in order: lexer, parser, semantic analysis. Each phase reports to the same `DiagnosticEngine` and always produces a result, so later phases also run on broken programs.

| Area | Files | Tests |
| --- | --- | --- |
| Symbols and scopes | `symbols`, `semantic` | `test_scopes.cpp` |
| Types and diagnostics | `types`, `type_checker`, `diagnostics`, `lexer`, `parser`, `ast` | `test_types.cpp`, `test_diagnostics.cpp` |
| IntelliSense and command line | `intellisense`, `intellisense_output`, `analysis`, `highlighter`, `main` | `test_intellisense.cpp` |

The areas meet at three headers: `symbols.hpp`, `types.hpp` and `diagnostics.hpp`. `semantic.hpp` declares one class whose statement part is in `semantic.cpp` and whose expression part is in `type_checker.cpp`.

## Symbols and scopes

- Pass 1 records all global variables, prototypes and functions. Pass 2 resolves names in initializers and bodies.
- Using a global name before its first declaration is an error. The name still resolves, so its type is checked too. A prototype makes the earlier use valid.
- A prototype and its definition share one symbol, and their signatures must match.
- Parameters and the outermost locals of a function share one scope, as in C. Every inner block opens its own scope.
- Prototype parameters get a scope of their own and never shadow other names.
- A redeclaration in the same scope is an error. Hiding an outer name is a warning.
- A local name becomes visible after its declaration, so `x: integer = x;` reads the outer `x`.

## Types

- Types must match exactly. Array sizes are not part of the type, because array parameters have no size.
- Arithmetic and ordering operators take integers. Logical operators take booleans. `==` and `!=` take two equal types except void, array and function.
- Whole arrays of the same type can be assigned, because the book only requires equal types. `print` accepts atomic values only.
- Global initializers must be constant. A value list must have exactly as many values as the array. Arrays of arrays take nested lists: `m: array [2] array [2] integer = {{1, 2}, {3, 4}};`.
- A failed expression gets the type `unknown`, which fits everywhere. One mistake therefore gives one error.

## Data-flow hints

- *Use before initialization* follows control flow. A variable counts as assigned if it is assigned on every path. Loop bodies may run zero times. Each variable is reported once.
- Globals and arrays start as zero, so they count as initialized.
- *Missing return* warns if the end of a function with a return type can be reached. An endless `for` loop has no end, because B-Minor has no `break`. As in C, `main` may omit the return.
- *Unused variable* covers variables that are never read. Parameters are not reported.

## Diagnostics

Each diagnostic has a severity, phase, code, message, file, line, column and length. Codes are stable names such as `undefined-symbol`; `--check --json` prints all fields.

The parser reports a missing delimiter and continues as if it were there. After other errors it skips to the next statement, and the enclosing blocks and declarations stay in the tree.

## Completion and hover

1. The tokens before the cursor determine the context: statement, expression, argument, type name, or none.
2. The scope tree supplies the visible symbols, without shadowed names and later declarations.
3. The prefix filters the symbols. Fuzzy matching applies only if no name starts with the prefix.
4. Symbols of the expected type come first. Inside call arguments, symbols that cannot supply the parameter type are left out; an array stays if its elements fit.

Hover uses the locations stored in the symbol table, so equal names in different scopes stay separate.

## Limitations

- Columns and lengths count bytes, not Unicode characters.
- A program without `main` is accepted, so that single files can be checked.
- A function header in column 1 inside an unclosed block starts a new global function.
- Code nested more than about 500 levels deep is rejected with `nesting-too-deep`.
- The missing-return check does not evaluate conditions, except `true` or an omitted condition in `for`.
