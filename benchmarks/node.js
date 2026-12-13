'use strict'

// Run with npm run bench:node. Pass an absolute path to an older .node
// binary as the first argument to compare the same workloads across builds.
const { Spino } = require(process.argv[2] || '..')
const { performance } = require('node:perf_hooks')
const assert = require('node:assert/strict')

const rows = 5000
const docs = Array.from({ length: rows }, (_, number) => ({
  number, bucket: number % 10, label: 'document number ' + number, active: true
}))
const json = docs.map(doc => JSON.stringify(doc))
const queries = docs.map(doc => '{number:' + doc.number + '}')
const request = JSON.stringify({ cmd: 'find', collection: 'bench', query: '{}', limit: rows })
const samples = new Map()

function measure(name, run) {
  const start = performance.now()
  const result = run()
  const elapsed = performance.now() - start
  if (!samples.has(name)) samples.set(name, [])
  samples.get(name).push(elapsed)
  return result
}

function checkRows(result) {
  assert.equal(result.length, rows)
  for (let i = 0; i < rows; ++i) {
    assert.equal(result[i].number, i)
    assert.equal(result[i].label, docs[i].label)
  }
}

function insert(name, write) {
  const collection = new Spino().getCollection('bench')
  measure(name, () => write(collection))
  assert.equal(collection.size(), rows)
  assert.equal(collection.findOne('{_id:' + (rows - 1) + '}').number, rows - 1)
}

function run() {
  const db = new Spino()
  const collection = db.getCollection('bench')
  measure('append_object', () => {
    for (const doc of docs) collection.append(doc)
  })
  assert.equal(collection.size(), rows)
  collection.createIndex('number')
  const sum = measure('find_one', () => {
    let total = 0
    for (const query of queries) total += collection.findOne(query).number
    return total
  })
  assert.equal(sum, rows * (rows - 1) / 2)
  checkRows(measure('to_array', () => collection.find('{}').toArray()))
  checkRows(measure('iterate', () => {
    const cursor = collection.find('{}')
    const results = []
    for (let row; (row = cursor.next()) !== null;) results.push(row)
    return results
  }))
  checkRows(measure('execute_parse', () => JSON.parse(db.execute(request))))
  insert('append_json', c => { for (const doc of json) c.append(doc) })
  insert('stringify_append', c => { for (const doc of docs) c.append(JSON.stringify(doc)) })
  if (collection.appendMany) {
    insert('append_many_objects', c => c.appendMany(docs))
    insert('append_many_json', c => c.appendMany(json))
    insert('stringify_append_many', c => c.appendMany(docs.map(doc => JSON.stringify(doc))))
  }
}

run()
samples.clear()
for (let i = 0; i < 7; i++) {
  global.gc()
  run()
}
console.log('workload,rows,median_ms')
for (const [name, times] of samples) {
  times.sort((a, b) => a - b)
  console.log([name, rows, times[3].toFixed(3)].join(','))
}
