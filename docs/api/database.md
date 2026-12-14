# Database

SpinoDB has bindings for NodeJS and C/GObjects. GObject introspection automatically makes available bindings for a variety of languages such as Vala and Python. 

The Node.js and GObject bindings differ in several ways.

* NodeJS bindings use CamelCase whereas GObject bindings use snake_case. 
* Node.js accepts JavaScript objects and JSON strings for `append()`, `update()` and `upsert()`.
* GObject bindings have DocView and DocNode to traverse and create documents. Javascript is very efficient at dealing with JSON already and does not require those things. 



## Construction

NodeJS 

```
const spino = require('spinodb');
var db = new spino.Spino(); // create the db instance
```

C

```
#include <Spino-1.0.h>

int main() {
    SpinoDatabase* db = spino_database_new();
}
```

## execute

`db.execute(commandJson)` takes a JSON string and returns a string. Build the
command in application code and serialize it with a JSON encoder. For `find`,
`findOne`, `update`, `upsert` and `drop`, you can supply a `params` array for
the [placeholders in the query](../query_language.md#query-parameters).

```js
const result = db.execute(JSON.stringify({
  cmd: 'find',
  collection: 'orders',
  query: '{$and:[{customer:?},{total:{$gt:?}}]}',
  params: ['Lee', 25],
  limit: 10
}))
const rows = JSON.parse(result)
```

The `params` field is an array in the command. For `update` and `upsert`, the
`document` field remains a JSON string. Invalid parameters return a JSON
object with an `error` field before the command runs. Malformed JSON can
raise a parsing exception. Node.js callers working with `BigInt` can pass
values directly to `bindQuery` and use the collection methods.

Command fields `collection`, `field`, `key`, `query` and `document` reject
embedded null characters. A string in `params` can contain a null character.

The `drop` command requires an unsigned integer `limit`. **Zero means all
matches** in this command. Use `1` to remove at most one document.
Negative numbers, fractions and booleans are rejected.
The direct Node.js method `collection.drop(query, 0)` removes none.

## Persistence
### save

Writes a binary snapshot of the database. In Node.js, a failed save throws an error.

    db.save(<path name>)

**Parameters**

1. The path for the snapshot.

**Returns**

no return value

**Example**

NodeJS
```
db.save("data.db");
```

C
```
spino_database_save(db, "data.db");
```

### load

Loads a binary snapshot. In Node.js, a successful load returns `true` and
replaces all collections. Obtain new collection and cursor handles after loading.
A failed load returns `false` and preserves the existing data and handles.

    db.load(<path>)

**Parameters**

1. The path to the file to load

**Returns** 

true on success, false on failure

**Example**

NodeJS
```
if(db.load("data.db")) { console.log("loaded ok"); }
```

C
```
if(spino_database_load(db, "data.db") == FALSE) {
    printf("error loading data.db\n");
}
```

### enableJournal

Journalling makes Spino record every change to the data to a journal file. It's fast to append data to a file, so this doesn't create an appreciable dent in performance but it almost gaurantees that data won't be lost after a crash. 

    enableJournal(<journal file name>)

**Parameters**

1. The name of the file to write the journal to

**Returns**

No return value

**Example**

NodeJS
```
db.enableJournal("journal");
```

C
```
spino_database_enable_journal(db, "journal");
```

### consolidate

The consolidate function loads the journal file and replays it against the database, then saves the data to the specified file name. Typically, this would be done immediately after the call the 'enableJournal'.

Note this function will use the journal file name provided to the 'enableJournal' function. enableJournal() must be called prior to calling consolidate().

    db.consolidate(<database file name>);

**Parameters**

1. The file name to save the database to

**Returns**

No return value

**Example**

NodeJS
```
db.consolidate("data.db");
```

C
```
spino_database_consolidate(db, "data.db");
```

## Collections

### getCollection

getCollection will get a reference to the collection. If the collection does not exist, it will be created. 

**Parameters**

1. The name of the collection

**Returns**

The collection object

**Example**

NodeJS

```
var col = db.getCollection("students");
```

C
```
SpinoCollection* col = spino_database_get_collection(db, "students");
```

### dropCollection

dropCollection will delete the collection and all of its documents. If the collection does not exist, this function will do nothing.

**Parameters**

1. The name of the collection to delete.

**Returns**

No return value

**Example**

NodeJS
```
db.dropCollection("students");
```

C
```
spino_database_drop_collection("students");
```


## Key Store

In Node.js, `setIntValue` accepts signed 64-bit integers and `setUintValue`
accepts unsigned 64-bit integers. Pass a safe integer `Number` or an in-range
`BigInt`. Integer getters return a `Number` from `-9007199254740991` through
`9007199254740991` and a `BigInt` otherwise. This applies even when the input
was a small `BigInt`. A value outside the requested integer type's range reads
as zero. Use `setDoubleValue` for finite floating-point numbers.

### setIntValue

setIntValue sets an integer value in the key store. If the key already exists it will be overwritten.

**Parameters**

1. The key name as a string
2. The integer value to store

**Returns**

No return value

### setUintValue

setUintValue sets a unsigned integer value in the key store. If they key already exists it will be overwritten.

**Parameters**

1. The key name as a string
2. The value as an unsigned integer

**Returns**

No return value

### setDoubleValue

setDoubleValue sets a double precision floating value in the key store. Overwrites any existing entry.

**Parameters**

1. The key name as a string
2. The value as a double

**Returns**

No return value


### setStringValue

setStringValue sets a string in the key store. Overwrites existing entry.

**Parameters**

1. The key name as a string
2. The value as a string

**Returns**

No return value

### setBoolValue

setBoolValue sets a boolean value in the key store.

**Parameters**

1. The key name as a string
2. The value as a boolean

**Returns**

No return value

### getIntValue

getIntValue gets an integer value from the key store.

**Parameters**

1. The key name as a string

**Returns**

The value as an integer, or 0 if the key does not exist, or the value is not an integer type.

### getUintValue

getUintValue gets an unsigned integer from the key store.

**Parameters**

1. The key name as a string

**Returns**

The value as an unsigned integer, or 0 if the key does not exist or the value is of the wrong type.


### getDoubleValue

getDoubleValue gets a double value from the key store.

**Parameters**

1. The key name as a string

**Returns**

The value as a double, or 0 if the key does not exist or the value is of the wrong type.

### getStringValue

getStringValue gets a string from the key store.

**Parameters**

1. The key name as a string

**Returns**

The value as a string, or an empty string if the key does not exist or is of the wrong type.

### getBoolValue

getBoolValue gets a boolean from the key store

**Parameters**

1. The key name as a string

**Return**

The boolean value, or false if the key does not exist or is of the wrong type.


