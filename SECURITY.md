# Handling external input in SpinoDB

Keep query templates in application code. Pass request values through
[`bindQuery`](docs/query_language.md#query-parameters) so each value occupies
one literal position. The same helper works for reads and writes.

## Look up a name

```js
const { bindQuery } = require('spinodb')

function findProfile(people, name) {
  if (typeof name !== 'string') throw new TypeError('Expected a name')
  return people.findOne(bindQuery('{name:?}', [name]))
}
```

Leave the placeholder unquoted. Pass the original string, including any
quotes or backslashes. The legacy `escape` helper encodes only the contents
of a quoted string. Do not call it on bound parameters.

## Delete one row by ID

```js
function deleteById(people, id) {
  if (!Number.isSafeInteger(id) || id < 0) {
    throw new TypeError('Expected a nonnegative safe integer')
  }
  return people.drop(bindQuery('{_id:?}', [id]), 1)
}
```

This example accepts a JavaScript number. If your API accepts decimal text,
validate the entire input before conversion. For larger IDs, pass an unsigned
64-bit `BigInt` to `bindQuery`. Check the caller's permission to delete the
row separately.

**Node.js `drop(query)` removes all matches by default.** Use a limit of
`1` for a single deletion. A limit of `0` removes nothing in the direct
Node.js method and means all matches in the [JSON command API](docs/api/database.md#execute).

## What the application controls

- Existing string methods still interpret their input as a complete query.
  Replace concatenation and template interpolation of external values at
  each call site. Binding cannot protect a query assembled beforehand.
- Choose collections, fields and operators in application code. If a caller
  can choose among several fields, map the permitted choices to fixed
  templates. Keep regular expressions and cursor scripts application-owned.
- Construct JSON commands yourself. Put external query values in `params`
  and use a JSON encoder for the command. Never pass a request body directly
  to `execute`.
- Treat binding errors as invalid input. An empty query `{}` matches every
  row, so it is unsafe as an error fallback.
