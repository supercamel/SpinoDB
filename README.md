# SpinoDB

SpinoDB is an in-memory NoSQL data library that is small, self-contained and with emphasis on **speed**. It is written in C++ and has bindings for both NodeJS and C using GObjects. Bindings for Vala, Python, Java, GJS (Gnome Javascript), Lua and so on are all automatically available through GObject Introspection. 


### Documentation

https://spinodb.readthedocs.io/en/latest/


### Installation

## Node.js

```
npm install spinodb
```

The addon uses Node-API 8 and a C++17 compiler. In a source checkout, run
`npm install` to build it. After changing native sources, run `npm run build`.
Run `npm run test:node` for the Node.js regressions or `npm run test:all` for
both C++ and Node.js. The Node.js suite uses the built-in test runner and
exercises garbage collection and worker threads.

```js
const { Spino, bindQuery } = require('spinodb')
const db = new Spino()
const orders = db.getCollection('orders')
orders.append({ order: 9007199254740993n, items: ['tea', 'rice'] })
const row = orders.findOne(bindQuery('{order:?}', [9007199254740993n]))
console.log(row.order) // 9007199254740993n
```

Integer getters and document fields return a JavaScript `Number` within the
safe integer range and a `BigInt` outside it. Pass larger integers as `BigInt`
to preserve all 64 bits. The addon rejects unsafe integer `Number` inputs.
Use `setDoubleValue` for floating-point values.

Keep the query text in your application and pass external values in the
parameter array. Each unquoted `?` stands for one string, number or boolean.
Existing raw query strings still work. Replace any concatenation of user
input with [query parameters](docs/query_language.md#query-parameters).
See the [security guide](SECURITY.md) for validation and deletion examples.

## GObject

Install meson & ninja to build the project
```
sudo pip3 install meson
sudo pip3 install ninja
```

Install gobject introspection dev package
```
apt install libgirepository1.0-dev
```

Build and install
```
meson builddir
cd builddir && sudo meson install
```

This builds the library and installs its pkg-config, GIR, VAPI and typelib files.
Use `pkg-config --cflags --libs spino-1.2` to compile a C application.

**ABI change.** Rebuild native consumers and install the matching typelib and
VAPI with `libspino-1.2.so.2`. The existing signed and unsigned integer member
and key-value APIs now use `gint64` and `guint64` in C, and `int64_t` and
`uint64_t` in C++. Counts, cursor limits and array positions use `gsize` in C
and `size_t` in C++. Free owned string results with `g_free()` in C.

Use `save_checked`, `load_checked`, `append_checked`, `update_checked` and
`upsert_checked` to handle failures via `GError`. In Python these failures
raise `GLib.Error`. The original void methods log warnings on failure.

### GObject tests

Run `meson test -C builddir --print-errorlogs` for the C regression tests.
Run `bash tests/run_gobject_tests.sh` for a temporary installation and C,
PyGObject and Vala consumer tests. This requires Meson, Ninja, pkg-config,
GLib and GObject Introspection development files, Vala and Python with
PyGObject. Set `PYTHON` to select the Python interpreter.

## C++ tests

Run `bash tests/run_cpp_tests.sh` or `npm test` with a C++17 compiler.
The tests build in a temporary directory and use isolated files for persistence checks.

Run `bash tests/run_cpp_tests.sh --coverage` with GCC, its matching gcov, and
gcovr (tested with 8.6). The command fails below 100% line coverage of first-party
`.cpp` and `.h` files directly in `cppsrc/`. It counts each executable source line
once across template instantiations and skips non-code lines such as closing
braces. The bindings and bundled dependencies are outside this measurement.

### Exhaustive checks within a finite model

The regular suite includes `tests/model_tests.cpp`. It compares results with
independent C++ predicates and a map of expected rows. The suite enumerates
three sets of cases.

* **55,776 queries and index configurations.** Each of two fields is absent
  or has value -1, 0, or 1. For these 16 documents, the suite checks 83
  predicates, their negations, and every ordered pair joined with AND or OR.
  It compares counts and exact IDs under all four secondary index configurations.
* **4,096 operation histories.** Starting empty, each of four steps can append
  0, append 1, change all zeros to ones, upsert ID 0, drop all ones, drop the
  first row, clear the collection, or toggle its value index. The suite checks
  the rows after every step, after journal replay, and after reloading the snapshot.
* **216 deletion and recovery cases.** The suite tries every ordered triple of
  values from 0 through 2, each deletion limit from 0 through 3, and both
  indexed and unindexed traversal. It checks which IDs survive replay.

These bounds make the checks repeatable. Longer histories, other data types,
and arbitrary nesting are outside this enumeration.

## Node.js benchmarks

Run `npm run bench:node` after building the addon. The benchmark compares
JavaScript objects, pre-encoded JSON and JSON encoded inside the timed loop.
It also measures indexed lookups, cursor iteration, `toArray()` and a single
`execute()` call including `JSON.parse()`. Each row reports the median time
for 5,000 small documents over seven runs after a warmup. To compare an older
build, run `npm run bench:node -- /absolute/path/to/spinodb.node`.

For bulk writes, `collection.appendMany(docs)` accepts an array of objects or
JSON strings and returns the number appended. Direct objects support `BigInt`.
The JSON benchmarks use safe integers so both paths return the same values.

## C++ benchmarks

Run `bash benchmarks/run.sh` to compile the core with `-O3 -DNDEBUG` and run
the workloads in [benchmarks/database.cpp](benchmarks/database.cpp). Set
`CXX` to select a C++17 compiler and `TMPDIR` to choose the filesystem for
snapshots and journals. The script removes its temporary files on exit.

The CSV reports median milliseconds **per workload** over seven runs after
one warmup. Each run starts with a new database and uses 5,000 documents.
Point reads and writes run 5,000 times. Counts and range queries run 20
times. Bulk operations run once. The unindexed deletion removes 500 rows,
then the indexed deletion removes 900 more. Catalog operations use 128
collections. `full_round` includes every workload, result checks, setup and
teardown. The benchmark checks results even in release builds.

Compare runs on the same machine and filesystem with the same compiler and
CPU settings. `save` follows replacement upserts, while `save_after_insert`
uses a newly populated collection. Journal writes flush each record. If
rotating a journal externally, disable journaling before moving the file
and re-enable it afterwards so the writer reopens the path.

With C++17 memory resources, document fields, rows and indexes use pooled
storage. These pools can retain memory after a collection is cleared for
reuse by later writes. JSON parsing also reuses scratch space per thread.
Build all C++ consumers with the same standard and library as the core,
and rebuild them after changing the headers.
