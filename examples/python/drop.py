#!/usr/bin/python3

import gi
import json
import time

gi.require_version("Spino", "1.2")
from gi.repository import Spino


db = Spino.Database.new()
col = db.get_collection("test")
col.create_index("i")

print("appending documents")

doc = { "name": "Camel", "species": "Human" }
col.append(json.dumps(doc))

doc = { "name": "Bruce", "species": "Shark" }
col.append(json.dumps(doc))

print("executing command")

response = db.execute(json.dumps({
    "cmd": "drop",
    "collection": "test",
    "query": "{$and:[{name:?},{species:?}]}",
    "params": ["Bruce", "Shark"],
    "limit": 1
}))
assert json.loads(response) == {"msg": "OK"}

print("execute completed")

cursor = col.find("{}")

while(cursor.has_next()):
    print(cursor.next())

# add a million documents
for i in range(0, 1000000):
    doc = { "name": "Camel", "i": i }
    col.append(json.dumps(doc))

# Time one deletion by indexed value.
target = 999999
start = time.time()
col.drop_one(Spino.bind_query("{i:?}", json.dumps([target])))
end = time.time()
print("dropped one indexed document in " + str(end - start) + " seconds")
