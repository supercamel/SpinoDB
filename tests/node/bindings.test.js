'use strict'

const { test } = require('node:test')
const assert = require('node:assert/strict')
const { mkdtempSync, readFileSync, rmSync, writeFileSync } = require('node:fs')
const { tmpdir } = require('node:os')
const { join } = require('node:path')
const { Worker } = require('node:worker_threads')
const { Spino, bindQuery, escape, unescape } = require('../..')

const min = -(1n << 63n)
const max = (1n << 63n) - 1n
const unsignedMax = (1n << 64n) - 1n

function files(t) {
  const dir = mkdtempSync(join(tmpdir(), 'spinodb-node-'))
  t.after(() => rmSync(dir, { recursive: true, force: true }))
  return { dir, snapshot: join(dir, 'data.db'), journal: join(dir, 'changes.log') }
}

test('collections are named, shared within a database and isolated across databases', () => {
  const db = new Spino()
  assert.deepEqual(db.listCollections(), [])
  const people = db.getCollection('people')
  const cities = db.getCollection('都市')
  assert.equal(cities.getName(), '都市')
  db.getCollection('people').append({ name: 'Ada' })
  assert.equal(people.size(), 1)
  assert.deepEqual(db.listCollections(), ['people', '都市'])
  assert.equal(db.hasCollection('people'), true)
  assert.equal(new Spino().hasCollection('people'), false)
  db.dropCollection('people')
  db.dropCollection('people')
  assert.equal(db.hasCollection('people'), false)
  assert.deepEqual(db.listCollections(), ['都市'])
  assert.equal(db.getCollection('people').size(), 0)
  assert.throws(() => people.size(), /no longer available/)
})

test('typed values have defaults and survive overwrites and Unicode keys', () => {
  const db = new Spino()
  const key = 'a"\\b🍐'
  for (const [type, initial, value] of [
    ['String', '', 'a\0b \nOlá 🌏 and a longer string'],
    ['Int', 0, -5_000_000_000],
    ['Uint', 0, 5_000_000_000],
    ['Double', 0, -1.25],
    ['Bool', false, true]
  ]) {
    assert.equal(db['get' + type + 'Value']('missing'), initial)
    db['set' + type + 'Value'](key, value)
    assert.equal(db['get' + type + 'Value'](key), value)
    assert.equal(db.hasKey(key), true)
  }
  assert.equal(db.hasKey('missing'), false)
  assert.equal(db.getStringValue(key), '')
  assert.equal(db.getIntValue(key), 0)
  assert.equal(db.getDoubleValue(key), 0)
  db.setBoolValue(key, false)
  assert.equal(db.getBoolValue(key), false)
})

for (const [type, low, high] of [['Int', min, max], ['Uint', 0n, unsignedMax]]) {
  test(type + ' round-trips all integer boundary classes without narrowing', () => {
    const db = new Spino()
    const set = n => db['set' + type + 'Value']('n', n)
    const get = () => db['get' + type + 'Value']('n')
    const safe = Number.MAX_SAFE_INTEGER
    for (const n of [low, high, 0, 1n, 2 ** 32, safe, BigInt(safe), BigInt(safe) + 1n,
      ...(low < 0n ? [-safe, -BigInt(safe) - 1n, -4294967297] : [])]) {
      set(n)
      assert.equal(get(), n >= -safe && n <= safe ? Number(n) : n)
    }
    set(42)
    for (const n of [low - 1n, high + 1n, 2n ** 100n, safe + 1, -safe - 1,
      0.25, NaN, Infinity, -Infinity, ...(low === 0n ? [-1] : [])]) {
      assert.throws(() => set(n), RangeError)
      assert.equal(get(), 42)
    }
    for (const n of ['1', null, false, undefined, {}]) assert.throws(() => set(n), TypeError)
  })
}

test('nested documents round-trip arrays, own properties and repeated references', () => {
  const c = new Spino().getCollection('c')
  const shared = { n: 4.5, bool: true, empty: [], text: 'A\0B 🍎' }
  const doc = {
    _id: 5000000000, items: [[null, , undefined], shared], copy: shared,
    missing: undefined, ['__proto__']: 'ordinary field', 2: 'numeric key',
    min, max, unsignedMax
  }
  Object.setPrototypeOf(doc, { inherited: 'omit' })
  Object.defineProperty(doc, 'hidden', { value: 1 })
  c.append(doc)
  const expected = {
    _id: doc._id, items: [[null, null, null], shared], copy: shared,
    ['__proto__']: 'ordinary field', 2: 'numeric key', min, max, unsignedMax
  }
  assert.deepEqual(c.findOne('{}'), expected)
  const out = c.find('{}').next()
  out.copy.n = 8
  shared.n = 1
  assert.equal(out.items[1].n, 4.5)
  assert.equal(c.findOne('{}').copy.n, 4.5)
  c.append('{"data":[1,2,{"s":"value"}],"v":18446744073709551615}')
  assert.deepEqual(c.findOne('{_id:5000000001}'), {
    _id: 5000000001, data: [1, 2, { s: 'value' }], v: unsignedMax
  })
})

test('indexed and unindexed predicates distinguish adjacent 64-bit values', () => {
  const c = new Spino().getCollection('c')
  const values = [min, min + 1n, 2n ** 53n, 2n ** 53n + 1n, max, unsignedMax - 1n, unsignedMax]
  values.forEach(n => c.append({ n }))
  for (const indexed of [false, true]) {
    if (indexed) c.createIndex('n')
    for (const [i, n] of values.entries()) {
      assert.deepEqual(c.find('{n:' + n + '}').toArray(), [{ _id: i, n }])
      assert.equal(c.find('{n:{$lt:' + n + '}}').count(), i)
      assert.equal(c.find('{n:{$gt:' + n + '}}').count(), values.length - i - 1)
      assert.equal(c.find('{n:{$range:[' + n + ',' + n + ']}}').count(), 1)
    }
  }
  c.update('{n:' + max + '}', { changed: true })
  assert.equal(c.find('{changed:true}').count(), 1)
  assert.equal(c.drop('{n:' + unsignedMax + '}'), 1)
})

test('JSON and JS updates merge objects, replace arrays and maintain indexes', () => {
  const c = new Spino().getCollection('c')
  c.append({ a: 1, data: { keep: true, edit: 0 }, list: [1] })
  c.append('{"a":1}')
  c.createIndex('a')
  c.update('{a:1}', { a: 2, data: { edit: 1 }, list: [null, [3]] })
  assert.equal(c.findOne('{a:1}'), '')
  assert.equal(c.find('{a:2}').count(), 2)
  c.update('{_id:0}', '{"data":{"more":"text"}}')
  assert.deepEqual(c.findOne('{_id:0}'), {
    _id: 0, a: 2, data: { keep: true, edit: 1, more: 'text' }, list: [null, [3]]
  })
  c.upsert('{_id:0}', { _id: 10, a: 3 })
  assert.deepEqual(c.findOne('{a:3}'), { _id: 10, a: 3 })
  c.upsert('{a:4}', '{"a":4}')
  c.dropIndex('a')
  assert.deepEqual(c.findOne('{a:4}'), { _id: 11, a: 4 })
  assert.equal(c.size(), 3)
})

test('drop returns exact counts and defaults to all matches', () => {
  const c = new Spino().getCollection('c')
  for (let n = 0; n < 8; n++) c.append({ n, even: n % 2 === 0 })
  assert.equal(c.drop('{}', 0), 0)
  assert.equal(c.drop('{even:true}', 2n), 2)
  assert.equal(c.drop('{even:true}'), 2)
  assert.equal(c.drop('{even:true}'), 0)
  assert.equal(c.drop('{}', 2 ** 32), 4)
  assert.equal(c.size(), 0)
})

test('count is non-consuming, limits can resume iteration and toArray drains the remainder', () => {
  const c = new Spino().getCollection('c')
  for (let n = 0; n < 8; n++) c.append({ n, even: n % 2 === 0 })
  const cursor = c.find('{even:true}')
  assert.equal(cursor.setLimit(0), cursor)
  assert.equal(cursor.count(), 0)
  assert.equal(cursor.hasNext(), false)
  assert.equal(cursor.next(), null)
  assert.equal(cursor.setLimit(2n).count(), 2)
  assert.equal(cursor.next().n, 0)
  assert.equal(cursor.count(), 2)
  assert.equal(cursor.hasNext(), true)
  assert.equal(cursor.next().n, 2)
  assert.equal(cursor.next(), null)
  assert.deepEqual(cursor.setLimit(2 ** 32).toArray().map(row => row.n), [4, 6])
  assert.equal(cursor.count(), 4)
  assert.deepEqual(cursor.toArray(), [])
  assert.equal(cursor.next(), null)
})

test('write errors preserve existing documents and propagate JavaScript exceptions', () => {
  const c = new Spino().getCollection('c')
  c.append({ x: 1 })
  const cycle = { a: [] }
  cycle.a.push(cycle)
  for (const write of [d => c.append(d), d => c.update('{}', d), d => c.upsert('{}', d)]) {
    for (const doc of [null, undefined, 1, [], '[]', '{', 'null', 'false', { _id: -1 },
      '{"_id":"oops"}', { _id: 1.25 }, cycle, { n: unsignedMax + 1n }, { n: min - 1n },
      { n: NaN }, { n: Infinity }, { n: 2 ** 53 }, { n: Symbol() }, { f() {} }, { 'a\0b': 1 }]) {
      assert.throws(() => write(doc))
    }
    const error = new Error('getter')
    assert.throws(() => write({ get x() { throw error } }), e => e === error)
    assert.deepEqual(c.find('{}').toArray(), [{ _id: 0, x: 1 }])
  }
  for (const run of [() => c.find('{'), () => c.findOne('{'), () => c.drop('{'),
    () => c.update('{', { x: 2 }), () => c.upsert('{', { x: 2 })]) assert.throws(run)
  assert.deepEqual(c.findOne('{}'), { _id: 0, x: 1 })
})

test('arity and type errors leave collections and cursor positions unchanged', () => {
  const db = new Spino()
  const c = db.getCollection('c')
  c.append({ x: 1 })
  const cursor = c.find('{}')
  for (const [obj, methods] of [
    [db, ['listCollections', 'disableJournal']],
    [c, ['getName', 'size']],
    [cursor, ['count', 'next', 'hasNext', 'toArray']]
  ]) {
    for (const name of methods) assert.throws(() => obj[name](1), TypeError, name)
  }
  for (const [obj, methods] of [
    [db, ['getCollection', 'dropCollection', 'hasCollection', 'hasKey', 'getBoolValue',
      'getIntValue', 'getUintValue', 'getStringValue', 'getDoubleValue', 'save', 'load',
      'enableJournal', 'consolidate', 'execute']],
    [c, ['createIndex', 'dropIndex', 'findOne', 'find', 'drop']]
  ]) {
    for (const name of methods) {
      for (const args of [[], [1], [null], ['a\0b'], ['x', false, 0]]) {
        assert.throws(() => obj[name](...args), TypeError, name)
      }
    }
  }
  for (const name of ['setIntValue', 'setUintValue', 'setDoubleValue', 'setStringValue', 'setBoolValue']) {
    for (const args of [[], ['k'], [1, 0], ['k', null], ['k', 0, 2]]) {
      assert.throws(() => db[name](...args), TypeError, name)
    }
  }
  for (const name of ['update', 'upsert']) {
    assert.throws(() => c[name]('{}'), TypeError)
    assert.throws(() => c[name](false, {}), TypeError)
  }
  for (const n of [-1, -1n, 1.5, 2 ** 53, unsignedMax + 1n, null, '1', NaN]) {
    assert.throws(() => c.drop('{}', n))
    assert.throws(() => cursor.setLimit(n))
  }
  assert.throws(() => new Spino('x'), TypeError)
  assert.throws(() => new c.constructor(), TypeError)
  assert.throws(() => new cursor.constructor(), TypeError)
  assert.throws(() => c.append(), TypeError)
  assert.throws(() => cursor.setLimit(), TypeError)
  assert.throws(() => db.setDoubleValue('k', Infinity), RangeError)
  assert.equal(db.hasKey('k'), false)
  assert.deepEqual(cursor.toArray(), [{ _id: 0, x: 1 }])
})

test('escape and unescape preserve JSON string content and report errors', () => {
  for (const s of ['', '"\\\t\n\r', '東京\0🍏', 'simple']) {
    assert.equal(unescape(escape(s)), s)
    assert.equal(JSON.parse('"' + escape(s) + '"'), s)
  }
  assert.throws(() => unescape('\\q'), /escape/)
  for (const fn of [escape, unescape]) {
    assert.throws(() => fn(), TypeError)
    assert.throws(() => fn(null), TypeError)
    assert.throws(() => fn('', ''), TypeError)
  }
})

test('bound values remain single literals across reads, writes and indexes', () => {
  const c = new Spino().getCollection('items')
  const names = ['', 'a', 'a\0b', '"quoted" \\ and ?\t\n', '$gt', 'items: [1, 2]', '東京🍐'.repeat(50)]
  names.push(JSON.stringify({ label: '?' }), String.fromCharCode(...Array.from({ length: 32 }, (_, i) => i)))
  c.appendMany(names.map((name, i) => ({ name, n: unsignedMax - BigInt(i) })))
  for (const indexed of [false, true]) {
    if (indexed) c.createIndex('name')
    for (const [i, name] of names.entries()) {
      const n = unsignedMax - BigInt(i)
      const query = bindQuery('{$and:[{name:?},{n:?}]}', [name, n])
      assert.deepEqual(c.find(query).toArray(), [{ _id: i, name, n }])
      assert.equal(c.findOne(bindQuery('{name:?}', [name]))._id, i)
    }
  }
  const one = bindQuery('{name:?}', [names[3]])
  c.update(one, { changed: true })
  assert.deepEqual(c.find('{changed:true}').toArray().map(d => d._id), [3])
  c.upsert(one, { name: 'replacement', n: min })
  assert.equal(c.size(), names.length)
  assert.equal(c.findOne(one), '')
  assert.equal(c.drop(bindQuery('{n:?}', [min]), 1), 1)
  assert.equal(c.drop(bindQuery('{name:?}', ['a\0b'])), 1)
  assert.deepEqual(c.find('{}').toArray().map(d => d._id), [0, 1, 4, 5, 6, 7, 8])
})

test('invalid query parameters leave rows, cursors and journals intact', t => {
  const { journal } = files(t)
  const db = new Spino()
  db.enableJournal(journal)
  const c = db.getCollection('items')
  c.append({ n: 7 })
  const cursor = c.find('{}')
  const before = readFileSync(journal)
  for (const value of [null, undefined, {}, [], Symbol(), () => 7, { toString() { return '7' } }]) {
    assert.throws(() => c.drop(bindQuery('{n:?}', [value])), TypeError)
  }
  for (const value of [NaN, Infinity, 2 ** 53, unsignedMax + 1n, min - 1n]) {
    assert.throws(() => c.update(bindQuery('{n:?}', [value]), { n: 8 }), RangeError)
  }
  for (const args of [[], ['{}'], [1, []], ['{}', {}], ['{}\0', []], ['{}', [], []]]) {
    assert.throws(() => bindQuery(...args), TypeError)
  }
  for (const args of [['{n:?}', []], ['{n:?}', [1, 2]], ['{?:7}', ['n']],
    ['{n:{$regex:?}}', ['7']], ['{n:{$range:[?,?]}}', [1, '7']]]) {
    assert.throws(() => c.upsert(bindQuery(...args), { n: 8 }))
  }
  assert.equal(c.drop(bindQuery('{n:?}', ['7'])), 0)
  assert.deepEqual(cursor.toArray(), [{ _id: 0, n: 7 }])
  assert.deepEqual(readFileSync(journal), before)
  db.disableJournal()
})

test('execute keeps its string protocol and shares collections with direct calls', () => {
  const db = new Spino()
  const c = db.getCollection('c')
  const run = (cmd, args) => JSON.parse(db.execute(JSON.stringify({ cmd, collection: 'c', ...args })))
  assert.deepEqual(run('append', { document: '{"n":42}' }), { msg: 'OK' })
  assert.equal(c.findOne('{}').n, 42)
  const cursor = c.find('{}')
  assert.deepEqual(run('findOne', { query: '{}' }), { _id: 0, n: 42 })
  assert.equal(cursor.count(), 1)
  assert.ok(run('unknown').error)
  assert.throws(() => db.execute('{'))
  run('update', { query: '{}', document: '{"n":7}' })
  assert.throws(() => cursor.next(), /changed/)
  assert.equal(c.findOne('{}').n, 7)
  run('dropCollection')
  assert.throws(() => c.size(), /no longer available/)
})

test('only writes and index changes on the source collection invalidate cursors', () => {
  for (const change of [
    c => c.append({ n: 2 }), c => c.upsert('{}', { n: 3 }), c => c.update('{}', { n: 2 }),
    c => c.drop('{}'), c => c.createIndex('other'), c => c.dropIndex('n'),
    (_, db) => db.dropCollection('c')
  ]) {
    const db = new Spino()
    const c = db.getCollection('c')
    c.append({ n: 1 })
    c.createIndex('n')
    const cursor = c.find('{n:1}')
    db.getCollection('other').append({})
    db.setBoolValue('other', true)
    c.drop('{n:0}')
    c.update('{n:0}', { n: 3 })
    assert.equal(cursor.count(), 1)
    change(db.getCollection('c'), db)
    for (const name of ['count', 'next', 'hasNext', 'toArray']) {
      assert.throws(() => cursor[name](), /changed/)
    }
    assert.throws(() => cursor.setLimit(1), /changed/)
  }
})

test('a getter may drop the collection during document conversion', () => {
  const db = new Spino()
  const c = db.getCollection('c')
  assert.throws(() => c.append({ get x() { db.dropCollection('c'); return 42 } }), /no longer available/)
  assert.equal(db.hasCollection('c'), false)
})

test('collections and cursors keep the database alive across garbage collection', async () => {
  let c = new Spino().getCollection('c')
  await new Promise(resolve => setImmediate(resolve))
  global.gc()
  c.append({ value: 'kept' })
  const cursor = c.find('{}')
  c = null
  await new Promise(resolve => setImmediate(resolve))
  global.gc()
  assert.equal(cursor.next().value, 'kept')
})

test('snapshots preserve typed values, and successful reloads retire old handles', t => {
  const { dir, snapshot } = files(t)
  const db = new Spino()
  const c = db.getCollection('c')
  c.append({ _id: max, numbers: [min, unsignedMax], label: 'A\0B' })
  const cursor = c.find('{}')
  db.setIntValue('i', min)
  db.setUintValue('u', unsignedMax)
  db.setDoubleValue('d', 4.5)
  db.setBoolValue('b', true)
  db.setStringValue('s', 'Olá 🌏')
  assert.equal(db.load(snapshot), false)
  assert.throws(() => db.save(dir), /save/)
  assert.throws(() => db.enableJournal(dir), /journal/)
  assert.throws(() => db.consolidate(dir), /consolidate/)
  assert.equal(cursor.count(), 1)
  db.save(snapshot)
  const partial = join(dir, 'interrupted.db')
  writeFileSync(partial, readFileSync(snapshot).subarray(0, -1))
  assert.equal(db.load(partial), false)
  assert.equal(cursor.count(), 1)
  assert.equal(c.size(), 1)
  db.setIntValue('i', 2)
  assert.equal(db.load(snapshot), true)
  assert.throws(() => c.getName(), /no longer available/)
  assert.throws(() => cursor.count(), /changed/)
  assert.deepEqual(db.getCollection('c').findOne('{}'), { _id: max, numbers: [min, unsignedMax], label: 'A\0B' })
  assert.equal(db.getIntValue('i'), min)
  assert.equal(db.getUintValue('u'), unsignedMax)
  assert.equal(db.getDoubleValue('d'), 4.5)
  assert.equal(db.getBoolValue('b'), true)
  assert.equal(db.getStringValue('s'), 'Olá 🌏')
})

test('journal replay restores writes, updates and limited drops at full precision', t => {
  const { journal, snapshot } = files(t)
  const db = new Spino()
  db.enableJournal(journal)
  db.setIntValue('i', max)
  db.setUintValue('u', unsignedMax)
  const c = db.getCollection('c')
  c.append({ n: min })
  c.append({ n: max })
  c.update('{n:' + max + '}', { items: [unsignedMax] })
  c.drop('{}', 1)
  db.disableJournal()
  const records = readFileSync(journal, 'utf8')
  assert.ok(records.length)
  c.append({ ignored: true })
  assert.equal(readFileSync(journal, 'utf8'), records)
  const recovered = new Spino()
  recovered.enableJournal(journal)
  recovered.consolidate(snapshot)
  assert.equal(readFileSync(journal, 'utf8'), '')
  recovered.disableJournal()
  assert.equal(recovered.load(snapshot), true)
  assert.deepEqual(recovered.getCollection('c').find('{}').toArray(), [{ _id: 1, n: max, items: [unsignedMax] }])
  assert.equal(recovered.getIntValue('i'), max)
  assert.equal(recovered.getUintValue('u'), unsignedMax)
  writeFileSync(journal, '{"cmd":"unknown"}\n')
  recovered.enableJournal(journal)
  assert.throws(() => recovered.consolidate(snapshot), /consolidate/)
  assert.equal(readFileSync(journal, 'utf8'), '{"cmd":"unknown"}\n')
  recovered.disableJournal()
})

test('worker environments use independent constructors and allocation pools', async () => {
  const source = `
    const { workerData } = require('node:worker_threads')
    const { Spino } = require(workerData)
    const c = new Spino().getCollection('c')
    c.createIndex('i')
    for (let i = 0; i < 1000; i++) c.append({ i, data: [{ n: BigInt(i) }] })
    const docs = c.find('{i:{$gt:499}}').toArray()
    require('node:assert/strict').equal(docs[499].data[0].n, 999)
  `
  await Promise.all([1, 2, 3].map(() => new Promise((resolve, reject) => {
    const worker = new Worker(source, { eval: true, workerData: require.resolve('../..') })
    worker.once('error', reject)
    worker.once('exit', code => code ? reject(new Error('Worker exited with ' + code)) : resolve())
  })))
  assert.equal(new Spino().getCollection('c').find('{}').count(), 0)
})

test('object and JSON inputs agree across predicate types and indexes', () => {
  const docs = [
    { name: 'Ada', age: 31, active: true, tags: ['A'] },
    { name: 'Amy', age: 21, active: false, info: {} },
    { name: 'Ben', age: 41, info: null },
    {}
  ]
  const predicates = [
    ['{tags:{$type:array}}', [0]], ['{active:{$type:bool}}', [0, 1]],
    ['{info:{$type:object}}', [1]], ['{info:{$type:null}}', [2]],
    ['{info:{$exists:false}}', [0, 3]], ['{age:{$type:number}}', [0, 1, 2]],
    ['{name:{$regex:"^A.*"}}', [0, 1]], ['{name:{$startsWith:"Be"}}', [2]],
    ['{age:{$in:[21,41]}}', [1, 2]], ['{name:{$nin:["Amy","Ben"]}}', [0, 3]],
    ['{$and:[{age:{$range:[20,35]}},{active:true}]}', [0]],
    ['{$or:[{name:"Amy"},{age:41}]}', [1, 2]], ['{$not:{name:"Ada"}}', [1, 2, 3]]
  ]
  for (const encode of [x => x, JSON.stringify]) {
    const c = new Spino().getCollection('c')
    docs.forEach(doc => c.append(encode(doc)))
    for (const indexed of [false, true]) {
      if (indexed) {
        c.createIndex('age')
        c.createIndex('name')
      }
      for (const [query, expected] of predicates) {
        const cursor = c.find(query)
        assert.equal(cursor.count(), expected.length, query)
        assert.deepEqual(cursor.toArray().map(doc => doc._id).sort(), expected, query)
      }
    }
  }
})

test('all 64 bit positions round-trip through keys, documents and exact indexed queries', () => {
  const db = new Spino()
  const c = db.getCollection('bits')
  const numbers = new Set()
  for (let bit = 0n; bit < 64n; bit++) {
    for (const delta of [-1n, 0n, 1n]) {
      const n = (1n << bit) + delta
      numbers.add(n)
      if (-n >= min) numbers.add(-n)
    }
  }
  c.createIndex('n')
  for (const n of numbers) {
    const expected = Number.isSafeInteger(Number(n)) ? Number(n) : n
    const type = n < 0n ? 'Int' : 'Uint'
    db['set' + type + 'Value']('key', n)
    assert.equal(db['get' + type + 'Value']('key'), expected)
    c.append({ n })
  }
  for (const n of numbers) {
    const rows = c.find('{n:' + n + '}').toArray()
    assert.equal(rows.length, 1)
    assert.equal(BigInt(rows[0].n), n)
  }
})

test('appendMany accepts mixed documents and preserves order, indexes and exact integers', () => {
  const c = new Spino().getCollection('batch')
  c.createIndex('n')
  c.append({ n: 0 })
  const cursor = c.find('{}')
  assert.equal(c.appendMany([]), 0)
  assert.equal(cursor.count(), 1)
  const docs = Array.from({ length: 105 }, (_, i) => ({
    n: i + 1,
    nested: { values: [null, i, min, unsignedMax] },
    ...(i % 2 ? { label: 'odd' } : { ['key' + i]: true })
  }))
  assert.equal(c.appendMany([...docs, '{"n":106}']), 106)
  assert.throws(() => cursor.next(), /changed/)
  assert.equal(c.size(), 107)
  assert.equal(c.findOne('{n:106}')._id, 106)
  assert.deepEqual(c.find('{n:{$range:[1,105]}}').toArray(),
    docs.map((doc, i) => ({ ...doc, _id: i + 1 })))
})

test('batch conversion failures insert no rows and leave the journal and cursor intact', t => {
  const { snapshot, journal } = files(t)
  const db = new Spino()
  db.enableJournal(journal)
  const c = db.getCollection('events')
  const cursor = c.find('{}')
  const prefix = Array.from({ length: 66 }, (_, i) => ({ n: i }))
  const cycle = {}
  cycle.self = cycle
  for (const invalid of [null, false, [], '{', { n: 2 ** 53 }, { _id: -1 }, cycle]) {
    assert.throws(() => c.appendMany([...prefix, invalid]))
  }
  assert.throws(() => c.appendMany([, {}]))
  assert.throws(() => c.appendMany({}), TypeError)
  assert.throws(() => c.appendMany(), TypeError)
  assert.throws(() => c.appendMany([], 1), TypeError)
  const error = Error('getter failed')
  assert.throws(() => c.appendMany([{}, { get n() { throw error } }]), e => e === error)
  assert.equal(c.size(), 0)
  assert.equal(cursor.count(), 0)
  assert.equal(readFileSync(journal, 'utf8'), '')
  assert.equal(c.appendMany([{ n: min }, { n: unsignedMax }]), 2)
  db.disableJournal()
  const recovered = new Spino()
  recovered.enableJournal(journal)
  recovered.consolidate(snapshot)
  assert.deepEqual(recovered.getCollection('events').find('{}').toArray(),
    [{ _id: 0, n: min }, { _id: 1, n: unsignedMax }])
  recovered.disableJournal()
  assert.throws(() => c.appendMany([{}, { get n() { db.dropCollection('events'); return 1 } }]), /no longer available/)
})

test('wide documents, varying field sets and large nested arrays survive batched conversion', () => {
  const c = new Spino().getCollection('wide')
  const fields = Object.fromEntries(Array.from({ length: 70 }, (_, i) => ['field' + i, i]))
  const values = Array.from({ length: 131 }, (_, i) => [i, null, { nested: -i - 1 }])
  const docs = Array.from({ length: 70 }, (_, i) => i % 3 === 0
    ? { ...fields, values, ['__proto__']: i, '': 'blank', 1: 'one' }
    : i % 3 === 1 ? { fallback: i, ['__proto__']: { i } } : {})
  c.appendMany(docs)
  const result = c.find('{}').toArray()
  assert.deepEqual(result, docs.map((doc, _id) => ({ ...doc, _id })))
  assert.equal(Object.getPrototypeOf(result[1]), Object.prototype)
  result[0].field0 = 123
  delete result[0].field1
  assert.equal(result[0].field0, 123)
  assert.equal(Object.hasOwn(result[0], 'field1'), false)
  assert.deepEqual(c.findOne('{_id:0}'), { ...docs[0], _id: 0 })
})

test('UTF-8 names and values preserve multibyte sequences at conversion buffer boundaries', () => {
  const db = new Spino()
  const c = db.getCollection('unicode')
  for (const length of [0, 120, 123, 124, 125, 126, 127, 128, 129, 4096]) {
    const key = 'x'.repeat(length) + '🍐'
    const text = key + '\0é'
    db.setStringValue(key, text)
    assert.equal(db.getStringValue(key), text)
    c.append({ [key]: text, length })
    assert.equal(c.findOne('{length:' + length + '}')[key], text)
    assert.throws(() => c.append({ [key + '\0']: false }), TypeError)
  }
})

test('a getter removing a later own field cannot introduce an inherited value', () => {
  const c = new Spino().getCollection('getters')
  const doc = { get a() { delete this.b; return 1 }, b: 2, [Symbol('hidden')]: true }
  Object.setPrototypeOf(doc, { b: 3 })
  c.append(doc)
  assert.deepEqual(c.findOne('{}'), { _id: 0, a: 1 })
})
