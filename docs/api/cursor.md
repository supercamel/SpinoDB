# Cursor

Cursors are returned by calls to Collection.find() and are used to iterate the results of a query.

In Node.js, a cursor keeps its database alive. Changes to its collection or
indexes, dropping the collection, or a successful database reload invalidate
the cursor. Subsequent calls throw. Run `find()` again to obtain a fresh cursor.
 

## hasNext

hasNext checks if the cursor has any more documents remaining. 

**Parameters**

None

**Returns** 

True if there are documents remaining, false if not

## next

Advances to the next matching document.

**Parameters**

None

**Returns**

Node.js returns a JavaScript object or `null` when the cursor is exhausted.

**Example**

NodeJS

```
while(cursor.hasNext()) {
    var doc = cursor.next();
    // do something with the document
}
```

## toArray

In Node.js, `cursor.toArray()` consumes the remaining results up to the current
limit. Calling it again on an exhausted cursor returns an empty array.

## count

Counts all matches up to the limit, including results already returned.
Counting preserves the current position and may scan the remaining matches.

**Parameters**

None

**Returns**

The number of documents that the cursor will retrieve.

## setLimit

Limits the total number of documents that the cursor can retrieve.
Node.js accepts a nonnegative safe integer or a `BigInt` that fits in `size_t`.
Increasing a limit lets iteration resume.

**Parameters**

1. A maximum number of documents to retrieve before hasNext begins to return false.

**Returns** 

A self-reference to the cursor.

## runScript

*Deprecated.* The Node.js addon does not expose this method.

Cursors can run Squirrel scripts to order, aggregate, format or otherwise process query results. 

Refer to the scripting section for more details.


**Parameters**

1. A squirrel script as a string

**Returns**

The result of the script as a string

