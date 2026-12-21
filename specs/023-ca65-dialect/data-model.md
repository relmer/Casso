# Data Model: ca65 Assembler Dialect

| Entity | Contents |
|---|---|
| `Ca65Token` | Kind, keyword, integer value, text, position, and whether a space precedes it |
| `Ca65Position` | Index of a source line and a column |
| `Ca65SourceLines` | Every line read, with its file and line number, in reading order |
| `Ca65Macro` | Parameters, locals, body tokens, and the style: macro or `.define` |
| `Ca65Expr` | Immutable tree: constant, symbol, segment offset, unnamed label, or operator |
| `Ca65ExprSummary` | Value, address size, and the segments and symbols that remain |
| `Ca65Symbol` | Name, scope, expression, address size, flags, cheap locals, byte size |
| `Ca65Scope` | Name, parent, child scopes, symbols, kind |
| `Ca65Segment` | Name, address size, fragments, offset, alignment |
| `Ca65Fragment` | Literal bytes, or an expression with a width, and its position |
| `Ca65BoundaryRow` | An unsupported construct, the reason, and the issue that tracks it |

## Rules

- A symbol's address size is fixed when the symbol is defined.
- A symbol reference creates an undefined symbol in the current scope. At the
  end of the source, a symbol without a definition takes the definition from
  the nearest enclosing scope.
- A cheap local is stored on the last ordinary label or constant.
- A fragment's offset in its segment is final when the fragment is added. Only
  the segment's address is found later.
