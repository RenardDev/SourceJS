# `require("core/table")`

> Warning: This API reference is large for AI-agent processing. Use the table of contents to navigate directly to the
> relevant section.

> This page is maintained by hand. Examples build console-ready tables from SourceJS runtime data.

## Table of contents

- [Location and purpose](#location-and-purpose)
- [Import](#import)
- [Exports](#exports)
- [`ASCIITable`](#asciitable)
- [`Column`](#column)
- [`Item`](#item)
- [Examples](#examples)
- [Safe use](#safe-use)
- [Related files](#related-files)

## Location and purpose

The implementation lives in [`packages/sourcejs/core/table.js`](../../packages/sourcejs/core/table.js). It provides fixed-alignment
text items, array-backed columns, and a table formatter for console-ready diagnostic output. Use it when runtime records need a
predictable plain-text layout without terminal-specific rendering.

## Import

```js
const { ASCIITable, Alignment, Column, Item } = require("core/table");
```

## Exports

| Export | Kind | Signature |
| --- | --- | --- |
| [`MODULE_NAME`](#module_name) | Constant | JavaScript module name, `"core/table"`. |
| [`ASCIITable`](#asciitable-1) | Class | `new ASCIITable(...vecColumns)`; requires at least one column. |
| [`Alignment`](#alignment) | Frozen object | `CENTER = "center"`, `LEFT = "left"`, and `RIGHT = "right"`. |
| [`Column`](#column-1) | Class | `new Column(NameSource, AlignmentValue = Alignment.CENTER, unLeftPadding = 2, unRightPadding = 2)` |
| [`Item`](#item-1) | Class | `new Item(ValueSource, AlignmentValue = Alignment.LEFT)` |

## `ASCIITable`

| Member | Signature |
| --- | --- |
| `Columns` | Live array of `Column` instances. |
| `Length` | Read-only number of columns. |
| `[Symbol.iterator]` | Iterates over columns. |
| [`GetTableColumn`](#asciitablegettablecolumn) | `GetTableColumn(unIndex)`; zero-based lookup, returns `undefined` for a missing index. |
| [`AddTableRow`](#asciitableaddtablerow) | `AddTableRow(...vecItems)` appends a row and returns the table. The item count must equal the column count. |
| [`FormatTable`](#asciitableformattable) | `FormatTable(strHeaderSeparator = "=", strColumnSeparator = "|")` returns header, separator, and row text joined with newlines. Each separator must be one UTF-16 code unit. |

## `Column`

| Member | Signature |
| --- | --- |
| `Name` | Header `Item`. |
| `LeftPadding` | Spaces before header and row values. |
| `RightPadding` | Spaces after header and row values. |
| `length` | Number of row items inherited from `Array`. |
| `[Symbol.species]` | Returns `Array`; species-aware methods such as `map()` and `filter()` create plain arrays. |
| [`GetMaximumContentWidth`](#columngetmaximumcontentwidth) | `GetMaximumContentWidth()`; maximum header/item length, excluding padding. |
| [`FormatColumn`](#columnformatcolumn) | `FormatColumn()`; returns `{ Header, Rows }` with a formatted header string and an array of formatted row strings. |

## `Item`

| Member | Signature |
| --- | --- |
| `Value` | String representation of the source value. |
| `Alignment` | One of the string values in `Alignment`. |
| `Length` | Read-only text length in UTF-16 code units, not terminal display columns. |
| [`FormatItem`](#itemformatitem) | `FormatItem(unWidth, unLeftPadding, unRightPadding)` returns aligned text with the supplied left and right space padding. |

## Examples

### `ASCIITable`

```js
const { ASCIITable, Alignment, Column, Item } = require("core/table");
const { GetPluginRecords } = require("plugins");

const PluginTable = new ASCIITable(new Column("Plugin", Alignment.LEFT), new Column("Entry", Alignment.LEFT), new Column("Index", Alignment.RIGHT));

for (const PluginRecord of GetPluginRecords()) {
	PluginTable.AddTableRow(PluginRecord.Name, PluginRecord.Entry, new Item(PluginRecord.Index, Alignment.RIGHT));
}

console.log(PluginTable.FormatTable());
```

### `Alignment`

```js
const { Alignment, Item } = require("core/table");

const strLeftAlignedText = new Item("plugin", Alignment.LEFT).FormatItem(10, 0, 0);
const strCenterAlignedText = new Item("loaded", Alignment.CENTER).FormatItem(10, 0, 0);
const strRightAlignedText = new Item("3", Alignment.RIGHT).FormatItem(10, 0, 0);

console.log({ CenterAlignedText: strCenterAlignedText, LeftAlignedText: strLeftAlignedText, RightAlignedText: strRightAlignedText });
```

### `Column`

```js
const { Alignment, Column, Item } = require("core/table");

const vecStatusColumn = new Column("Status", Alignment.CENTER, 1, 1);
vecStatusColumn.push(new Item("loaded", Alignment.CENTER));
vecStatusColumn.push(new Item("disabled", Alignment.CENTER));

const StatusColumnState = {
	Header: vecStatusColumn.Name.Value,
	LeftPadding: vecStatusColumn.LeftPadding,
	RightPadding: vecStatusColumn.RightPadding,
	RowCount: vecStatusColumn.length,
};
console.log(StatusColumnState);
```

### `Item`

```js
const { Alignment, Item } = require("core/table");

const ScoreItem = new Item(42, Alignment.RIGHT);
const ScoreItemState = { Value: ScoreItem.Value, Alignment: ScoreItem.Alignment, Length: ScoreItem.Length };
console.log(ScoreItemState);
```

### `MODULE_NAME`

```js
const { MODULE_NAME } = require("core/table");

console.log(`ASCII table helpers: ${MODULE_NAME}`);
```

### `ASCIITable.AddTableRow`

```js
const { ASCIITable } = require("core/table");

const PluginTable = new ASCIITable("Plugin", "State");
PluginTable.AddTableRow("hello", "loaded").AddTableRow("match-stats", "loaded");

console.log(PluginTable.FormatTable());
```

### `ASCIITable.GetTableColumn`

```js
const { ASCIITable } = require("core/table");

const PluginTable = new ASCIITable("Plugin", "State");
PluginTable.AddTableRow("hello", "loaded");

const vecPluginColumn = PluginTable.GetTableColumn(0);
if (!vecPluginColumn) {
	throw new Error("The plugin table has no first column.");
}

console.log(`First plugin: ${vecPluginColumn[0].Value}`);
```

### `ASCIITable.FormatTable`

```js
const { ASCIITable } = require("core/table");

const PluginTable = new ASCIITable("Plugin", "State");
PluginTable.AddTableRow("hello", "loaded");

const strFormattedTable = PluginTable.FormatTable("-", "+");
console.log(strFormattedTable);
```

### `ASCIITable` state and iteration

```js
const { ASCIITable } = require("core/table");

const PluginTable = new ASCIITable("Plugin", "State", "Index");
const vecPluginColumns = PluginTable.Columns;

PluginTable.AddTableRow("hello", "loaded", 1);

console.log(`Column count: ${PluginTable.Length}`);

for (const vecPluginColumn of PluginTable) {
	console.log(vecPluginColumn.Name.Value);
}

console.log(`Rows in the live first column: ${vecPluginColumns[0].length}`);
```

### `Column.FormatColumn`

```js
const { Alignment, Column, Item } = require("core/table");

const vecPluginColumn = new Column("Plugin", Alignment.LEFT, 1, 1);
vecPluginColumn.push(new Item("hello"));
vecPluginColumn.push(new Item("match-stats"));

const FormattedPluginColumn = vecPluginColumn.FormatColumn();
console.log(FormattedPluginColumn.Header);
console.log(FormattedPluginColumn.Rows.join("\n"));
```

### `Column.GetMaximumContentWidth`

```js
const { Column, Item } = require("core/table");

const vecPluginColumn = new Column("Plugin");
vecPluginColumn.push(new Item("hello"));
vecPluginColumn.push(new Item("match-stats"));

console.log(`Content width: ${vecPluginColumn.GetMaximumContentWidth()}`);
```

### `Item.FormatItem`

```js
const { Alignment, Item } = require("core/table");

const IndexItem = new Item(7, Alignment.RIGHT);
const strFormattedIndex = IndexItem.FormatItem(4, 1, 1);
console.log(`|${strFormattedIndex}|`);
```

## Safe use

- Construct `ASCIITable` with at least one column. Plain column values are converted to `Column` instances.
- `AddTableRow()` converts plain values to `Item` instances before appending. On a failed append it attempts to pop earlier
  successful appends. Overridden array methods, proxies,
  or a failing rollback can leave partial changes; do not treat this as an unconditional transaction guarantee.
- Check `GetTableColumn()` before dereferencing it. An out-of-range index returns `undefined`.
- `Column` extends `Array`, but its width and formatting methods expect every row element to be an `Item`. Do not push arbitrary
  objects into a column.
- A column's alignment controls its header, not later row items. Plain row values use `Alignment.LEFT`; pass an explicitly aligned
  `Item` when a cell needs another alignment.
- Column names, item values, and alignment values are converted with `String()`. Use the frozen `Alignment` values; alignment
  strings are normalized case-insensitively, and unknown values throw `TypeError`.
- Text width uses UTF-16 code units, not terminal display columns, and text is not escaped or sanitized. Newlines, control
  characters, combining marks, and wide characters can disrupt the layout.
- When calling `Item.FormatItem()` directly, use a width of at least `Item.Length` for centered text. A column's
  `GetMaximumContentWidth()` supplies that width when formatting its cells.

## Related files

- [`packages/sourcejs/core/table.js`](../../packages/sourcejs/core/table.js) — table classes, alignment normalization, and text
  formatting.
- [`core-command.md`](core-command.md) — command output that can consume formatted tables.
- [`plugins.md`](plugins.md) — plugin records used by the table examples.
