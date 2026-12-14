# Query Language

SpinoDB has a query language for matching documents. Spino queries are used exclusively for matching documents in find, update and drop operations. Projection, aggregation, sorting and formatting is not done using the query language but can be done either in the application or through cursor scripts. 

Spino queries are strings with their own grammar. Field names can be quoted
or unquoted. Operators such as `$gt` are part of the query language.

## Query parameters

Keep the query structure fixed and supply values separately. Each unquoted
`?` consumes one value from the array, from left to right. A question mark
inside a quoted string is ordinary text.

```js
const { bindQuery } = require('spinodb')
const name = 'Lee "Jo" Park'
const query = bindQuery('{$and:[{name:?},{score:{$range:[?,?]}}]}', [name, 10, 20])
const rows = people.find(query).toArray()
```

The helper checks the template and serializes each parameter as a single
literal. Pass strings directly, including any quotes, backslashes and control
characters. Applying `escape` first changes the value being matched.
You can reuse the resulting string with any collection operation.

| Position | Example | Accepted value |
| --- | --- | --- |
| Equality or comparison | `{name:?}`, `{score:{$gt:?}}` | String, number or boolean |
| List element | `{name:{$in:[?,?]}}` | One scalar per element |
| Range bound | `{score:{$range:[?,?]}}` | Number |
| Prefix | `{name:{$startsWith:?}}` | String |
| Existence | `{score:{$exists:?}}` | Boolean |

Binding rejects missing or extra parameters, objects, arrays as individual
values, nulls and non-finite numbers. Node.js accepts safe integer `Number`
values and signed or unsigned 64-bit `BigInt` values. Strings stay strings.
SpinoDB's existing comparison rules still apply, including numeric comparison
of booleans with zero and one. Validate the expected type of each input.

Keep field names, operators, `$type` names and `$regex` patterns in the
template. These positions reject placeholders. For a user-supplied text
prefix, use `$startsWith`. Raw queries still accept the full query language.

### Existing query strings

Use decimal numbers with a dot for fractions in every locale. Hexadecimal
and non-finite numeric literals are rejected. Quote string values with
double quotes and encode control characters using JSON escapes such as
`\n`. A bare `?` must be bound before the collection executes the query.
An invalid query also fails on an empty collection, including during upsert.

### GObject and Python

`spino_bind_query(query, params_json, &error)` accepts a JSON array encoded
as a string. Free the returned string with `g_free()` in C. A binding error
sets `SPINO_ERROR_QUERY`, and malformed parameter JSON sets
`SPINO_ERROR_DOCUMENT`. In Python both raise `GLib.Error`.

```python
import json
from gi.repository import Spino

query = Spino.bind_query("{name:?}", json.dumps([name]))
row = people.find_one_view(query)
```

### C++

`Spino::bind_query` accepts a DOM array. Here `name` is a `std::string` and
`people` is a `Spino::Collection`. The array owns its elements.

```cpp
Spino::DomNode params;
params.set_array();
params.push_back(Spino::dom_node_allocator.make(name));
auto query = Spino::bind_query("{name:?}", params);
auto row = people.find_one(query);
```

The [JSON command API](api/database.md#execute) accepts the same parameters
in a `params` array alongside `query`.

## Operators

Empty brackets will match all documents in a collection. 

    { }

### Equal
 
$eq - Equality operator will return documents if a field matches a value. 

    {"name": {$eq: "Dave" }}
   
   If no operator is present then $eq is implied

    {"name": "Dave" }

### Not equal 

$ne - Not equal. Will return documents where the field does NOT match the value

    {"name": {$ne: "Dave" }}

### Greater than

$gt matches values greater than the operand. Two strings compare in byte order.

    {"score": {$gt: 20}}

### Less than

$lt matches values less than the operand. Two strings compare in byte order.

    {"score": {$lt: 20}}

### Range

$range - Check if a value is within a range

    {"score": {$range:[0, 20]}}


### In

$in - Checks if a field contains one of many values. This example will return any document if the name field matches one of the specified names.

    {"name": {$in: ["Dave", "Mike", "Alexis"]}}

### Not In

$nin - Not in. Check if a field does not contain one of many values. This example will return any document that does not have one of the specified names. Results will exclude these names.

    {"name": {$nin: ["Dave", "Mike", "Alexis"]}}

### Exists

$exists - Checks if a field exists or not. If 'true' is passed as the parameter, then it will return documents that have the field. False will return documents that are missing the field.

    {"name": {$exists: true}}

$type - Checks if a field is of a type. The type parameter can be either*number, string, bool, array, object*. This example will return all documents where the field 'name' is of type string.

    {"name": {$type: string}}

### Starts With
$startsWith - will get documents with a string field that starts with the characters specified. Case sensitive.

    {"name": {$startsWith: "D"}}

### Regex

$regex - will match a string field against a regex query. The regex flavour is ECMAScript, not PCRE. ECMAScript does not allow for case insensitive searching, so SpinoDB has borrowed the "(?i)" modifier to do this. Any regex query that begins with (?i) will make the search case insensitive. 

    {"name": {$regex: "^D.*"}}

    {"name": {$regex: "(?i)d"}}

 
## Logical Expressions

### And

$and - can be used to check multiple attributes of the document. All sub expressions must be true for the document to match.

    {$and: [{"name": "Dave"}, {"score": {$gt: 20}}]}
This example gets every document with the name Dave and a score greater than 20.

### Or

$or - any sub expression can be true for the document to match.

    {$or: [{"name": "Dave"}, {"score": {$lt: 20}}]}

This example gets documents with the name Dave or if the score is less than 20.

### Not

$not - inverts the result of an expression

    {$not: {"name": "Dave"}}
Matches documents where the name is not Dave.

## Field Names

Simple names such as `name` and `_id` can be unquoted. Use double quotes for
names containing spaces or punctuation. Field names cannot contain a null
character. String values can contain a null character, which binding encodes
as `\u0000`.
