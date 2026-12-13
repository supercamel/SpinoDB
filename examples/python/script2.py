#!/usr/bin/python3

import gi
import json
import random

gi.require_version("Spino", "1.2")
from gi.repository import Spino

db = Spino.Database.new()
col = db.get_collection("trains")

for i in range(20):
    year = random.randint(1930, 2020)
    doc = { "name": "TrainyMcTrainface", "year": year }
    col.append(json.dumps(doc))

result = col.find("{}").run_script("""
trains <- [];
function result(doc) {
    local r = {year = doc.year};
    if(trains.len() < 5) {
        trains.append(r);
        trains.sort(@(a,b) a.year <=> b.year);
    }
    else {
        if(r.year < trains[4].year) {
            trains[4] = r;
            trains.sort(@(a,b) a.year <=> b.year);
	}
    }
}

function finalize() {
    return trains;
}
""")

print(result)
