# Collection

A collection is a group of documents. Collections are returned by the Database.getCollection() function. 


In Node.js, `append`, `update` and `upsert` accept a JSON object string or a
JavaScript object. The addon copies own enumerable string fields, nested objects
and arrays. Undefined object fields are omitted. Array holes and undefined
elements become `null`. Circular values throw. An explicit `_id` must be an
unsigned 64-bit integer.

Use `BigInt` for integers outside the safe JavaScript `Number` range.
Such values come back as `BigInt`.

## Passing values to queries

Use the module's [`bindQuery`](../query_language.md#query-parameters) helper
with `find`, `findOne`, `update`, `upsert` and `drop`. It returns a query string
and throws if the parameters do not match the template.

```js
const { bindQuery } = require('spinodb')
const byId = bindQuery('{_id:?}', [9007199254740993n])
const row = collection.findOne(byId)
collection.update(byId, { processed: true })
```

## getName

getName returns the name of the collection. 

**Parameters** 

None

**Returns** 

The name of the collection as a string.


## createIndex

createIndex takes a field name and uses it to order the data by the value of the field. This makes it possible for SpinoDB to search the collection much more efficiently, because it's far easier to search through ordered data than unordered data. 

Collections can have multiple indexes.

Always create indexes for fields that are used to identify documents. 

    createIndex(<field_name>)

Note that indexes are not persisted to disk and must be created each time the database is initialised.

**Parameters**

1. The field name. Sub-object fields can also be specified using a '.' character. e.g. 'profile.number' 

**Returns**

No return value

## dropIndex

dropIndex deletes an index. Dropping an index will causes queries that use the field to become slower but will free up some memory. 

    dropIndex(<field_name>)

**Parameters**

1. The index field name.

**Returns**

No return value

## append

append will add a document to the collection. The document must be a valid JSON string. NodeJS bindings will also accept javascript objects. 

    append(<json_string>)

**Parameters**

1. A valid JSON object string to append to the collection.

**Returns**

No return value

## appendMany (Node.js)

Appends an array of JavaScript objects, JSON object strings, or a mix of both
in input order. Returns the number of documents inserted. An empty array
returns zero.

```js
const count = orders.appendMany([
    { order: 9007199254740993n, items: ['tea'] },
    '{"order":42,"items":["rice"]}'
])
```

The addon converts and validates the whole batch before insertion. If a document
fails conversion, the method throws and inserts none of the batch. Each row
uses the same ID generation, indexes and journal as `append()`. The call is
synchronous and temporarily holds all converted documents in memory. Split
large inputs into smaller batches to limit memory use and event-loop delays.

## update

update will merge a document into existing documents that match the query. update can only add or modify existing fields. It does not delete fields. 

    update(<query>, <document>);

**Parameters**

1. A query string
2. A JSON document to merge

**Returns**

No return value.

## upsert

Upsert replaces the first matching document by removing it and appending the replacement. If no document matches, it appends the new document.

    upsert(<query>, <document>)

**Parameters**

1. A query string
2. The replacement document

**Returns**

No return value.

## findOne

findOne will return the first document that matches the query string, or an empty string if no documents match the query. 

    findOne(<query>)

**Parameters**

1. A query as a string

**Returns**

Node.js returns a JavaScript object on a match and an empty string on a miss.

## find

find will run a query and return a Cursor that can be used to iterate over the results. 

    find(<query>)

**Parameters**

1. A query as a string

**Returns**

A Cursor that can be used to iterate the results. Refer to the Cursor API documentation. 

## drop

Deletes every document that matches the query.

    drop(<query>, <limit>)

**Parameters**

1. A query as a string
2. Optional. Node.js removes all matches by default. Pass `1` to remove at most
   one match or `0` to remove none. The [JSON command](database.md#execute)
   uses a different convention for zero.

**Returns**

The number of documents that were deleted.

## size

size returns the number of documents in the collection.

    size()

**Parameters** 

No parameters

**Returns**

The number of documents in the collection.



