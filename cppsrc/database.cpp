#include "database.h"
#include <memory>
#include <algorithm>

namespace Spino
{
    // Importing a snapshot and replaying a journal must never log new changes.
    class PauseJournal
    {
        JournalWriter &writer;
        bool enabled;
    public:
        explicit PauseJournal(JournalWriter &jw) : writer(jw), enabled(jw.get_enabled())
        {
            writer.set_enabled(false);
        }
        ~PauseJournal() { writer.set_enabled(enabled); }
    };

    Database::Database()
    {
        kvstore = new Collection("__SpinoKeyValueStore__", jw);
        kvstore->create_index("k");
    }

    Database::~Database() {
        for(auto& col : collections) {
            delete col;
        }
        delete kvstore;
    }

    Collection* Database::get_collection(const std::string &name)
    {
        if (name == "__SpinoKeyValueStore__")
            return kvstore;
        auto found = by_name.find(name);
        if (found != by_name.end())
            return found->second;

        auto *col = new Collection(name, jw);
        collections.push_back(col);
        by_name.emplace(name, col);
        return col;
    }

    bool Database::has_collection(const std::string &name) const
    {
        return by_name.find(name) != by_name.end();
    }

    vector <string> Database::listCollections() const {
        vector <string> collectionNames;
        collectionNames.reserve(collections.size());
        for (auto collection: collections) {
            collectionNames.push_back(collection->get_name());
        }
        return collectionNames;
    }


    void Database::drop_collection(const std::string &name)
    {
        auto found = by_name.find(name);
        if (found == by_name.end())
            return;

        // The caller may have passed a reference to this collection's name.
        std::unique_ptr<Collection> col(found->second);
        by_name.erase(found);
        collections.erase(std::find(collections.begin(), collections.end(), col.get()));
        if (jw.get_enabled())
        {
            rapidjson::StringBuffer sb;
            rapidjson::Writer<rapidjson::StringBuffer> writer(sb);
            writer.StartObject();
            writer.Key("cmd");
            writer.String("dropCollection");
            writer.Key("collection");
            writer.String(col->get_name().c_str());
            writer.EndObject();
            jw.append(sb.GetString(), sb.GetSize());
        }
    }

    const DomView *Database::lookup_key(const std::string &key) const
    {
        DomNode probe(key);
        // The internal collection is accessible via get_collection, so callers
        // can remove its secondary index. Preserve lookup semantics in that case.
        for (const auto &index : kvstore->indices)
        {
            if (index.field_name == "k")
            {
                auto range = index.index.equal_range(probe);
                for (auto it = range.first; it != range.second; ++it)
                    if (it->first == probe)
                        return *it->second;
                return nullptr;
            }
        }
        return kvstore->find_one_dom("{k:\"" + escape(key) + "\"}");
    }

    void Database::store_value(const std::string &key, OwnedNode value)
    {
        OwnedNode doc(dom_node_allocator.make());
        doc->set_object();
        doc->add_member("v", value.release());
        auto *key_node = dom_node_allocator.make(key);
        doc->add_member("k", key_node);

        // Keep the existing drop/append journal format and generated IDs.
        auto index = std::find_if(kvstore->indices.begin(), kvstore->indices.end(),
            [](const Index &i) { return i.field_name == "k"; });
        if (jw.get_enabled() || index == kvstore->indices.end())
            kvstore->drop("{k:\"" + escape(key) + "\"}", SIZE_MAX);
        else
        {
            auto range = index->index.equal_range(*key_node);
            for (auto it = range.first; it != range.second;)
            {
                auto current = it++;
                if (current->first == *key_node)
                    kvstore->drop_one_by_iter(current->second, &*index, current);
            }
        }
        kvstore->append(doc.release());
    }

    const DomView *Database::get_value(const std::string &key) const
    {
        const auto *row = lookup_key(key);
        return row ? row->find_member("v") : nullptr;
    }

    void Database::set_bool_value(const std::string &key, bool value)
    {
        store_value(key, OwnedNode(dom_node_allocator.make(value)));
    }

    bool Database::get_bool_value(const std::string &key) const
    {
        const auto *v = get_value(key);
        return v && v->get_type() == DOM_NODE_TYPE_BOOL ? v->get_bool() : false;
    }

    void Database::set_int_value(const std::string &key, int64_t value)
    {
        store_value(key, OwnedNode(dom_node_allocator.make(value)));
    }

    int64_t Database::get_int_value(const std::string &key) const
    {
        const auto *v = get_value(key);
        if (v && v->get_type() == DOM_NODE_TYPE_UINT && v->get_uint() <= INT64_MAX)
            return static_cast<int64_t>(v->get_uint());
        return v && v->get_type() == DOM_NODE_TYPE_INT ? v->get_int() : 0;
    }

    void Database::set_uint_value(const std::string &key, uint64_t value)
    {
        store_value(key, OwnedNode(dom_node_allocator.make(value)));
    }

    uint64_t Database::get_uint_value(const std::string &key) const
    {
        const auto *v = get_value(key);
        if (v && v->get_type() == DOM_NODE_TYPE_INT && v->get_int() >= 0)
            return static_cast<uint64_t>(v->get_int());
        return v && v->get_type() == DOM_NODE_TYPE_UINT ? v->get_uint() : 0;
    }

    void Database::set_double_value(const std::string &key, double value)
    {
        store_value(key, OwnedNode(dom_node_allocator.make(value)));
    }

    double Database::get_double_value(const std::string &key) const
    {
        const auto *v = get_value(key);
        return v && v->get_type() == DOM_NODE_TYPE_DOUBLE ? v->get_double() : 0.0;
    }

    void Database::set_string_value(const std::string &key, const std::string &value)
    {
        store_value(key, OwnedNode(dom_node_allocator.make(value)));
    }

    const char *Database::get_string_value(const std::string &key) const
    {
        const auto *v = get_value(key);
        return v && v->is_string() ? v->get_string() : "";
    }

    bool Database::has_key(const std::string &key) const
    {
        return lookup_key(key) != nullptr;
    }

    FILE_ERROR Database::save(const std::string &path) const
    {
        ofstream out(path, ios::out | ios::binary);
        if (!out)
        {
            return FILE_ERROR_WRITE_ERROR;
        }

        out.put(DOM_NODE_TYPE_ARRAY);
        const std::string &keystore_name = kvstore->get_name();
        out.write(keystore_name.c_str(), keystore_name.length() + 1);
        kvstore->to_not_bson(out);
        out.put(0x00);

        for (auto &col : collections)
        {
            out.put(DOM_NODE_TYPE_ARRAY);
            const std::string &col_name = col->get_name();
            out.write(col_name.c_str(), col_name.length() + 1);
            col->to_not_bson(out);
            out.put(0x00);
        }
        out.put(0x00);
        out.flush();
        out.close();
        if (!out)
            return FILE_ERROR_WRITE_ERROR;

        // clear the journal
        if (jw.get_enabled())
        {
            std::ofstream ofs;
            ofs.open(jw.get_path(), std::ofstream::out | std::ofstream::trunc);
            ofs.close();
        }

        return FILE_ERROR_NONE;
    }

    FILE_ERROR Database::load(const std::string &path)
    {
        ifstream ifile(path, ios::in | ios::binary);
        if (!ifile)
        {
            return FILE_ERROR_PARSE_ERROR;
        }

        // Stage collections with this database's journal. A failed load must
        // leave the current rows, indexes and outstanding handles untouched.
        PauseJournal pause(jw);
        auto keys = std::make_unique<Collection>("__SpinoKeyValueStore__", jw);
        keys->create_index("k");
        std::vector<std::unique_ptr<Collection>> loaded;
        std::unordered_map<std::string, Collection*> names;
        int marker = ifile.get();
        if (marker != DOM_NODE_TYPE_ARRAY)
            return FILE_ERROR_PARSE_ERROR;
        while (marker == DOM_NODE_TYPE_ARRAY)
        {
            std::string name;
            if (!std::getline(ifile, name, '\0') || ifile.eof())
                return FILE_ERROR_PARSE_ERROR;
            Collection *col = keys.get();
            if (name != keys->get_name())
            {
                loaded.push_back(std::make_unique<Collection>(name, jw));
                col = loaded.back().get();
                if (!names.emplace(name, col).second)
                    return FILE_ERROR_PARSE_ERROR;
            }
            while ((marker = ifile.get()) == DOM_NODE_TYPE_OBJECT)
            {
                OwnedNode doc(dom_node_allocator.make());
                doc->set_object();
                doc->from_not_bson(ifile, DOM_NODE_TYPE_OBJECT);
                if (!ifile || !Collection::is_document(doc.get()))
                    return FILE_ERROR_PARSE_ERROR;
                col->append(doc.get());
                doc.release();
            }
            if (marker != 0)
                return FILE_ERROR_PARSE_ERROR;
            marker = ifile.get();
        }
        if (marker != 0 || ifile.peek() != EOF)
            return FILE_ERROR_PARSE_ERROR;

        collections.reserve(loaded.size());
        delete kvstore;
        kvstore = keys.release();
        for (auto *col : collections)
            delete col;
        collections.clear();
        for (auto &col : loaded)
            collections.push_back(col.release());
        by_name.swap(names);
        return FILE_ERROR_NONE;
    }

    void Database::save_not_bson_collection(const std::string &col_name, const std::string &path) const
    {
        for (auto &col : collections)
        {
            if (col_name == col->get_name())
            {
                ofstream out(path, ios::out | ios::binary);
                auto cursor = col->find("{}");

                while (cursor->has_next())
                {
                    out.put(DOM_NODE_TYPE_OBJECT);
                    cursor->next_dom()->to_not_bson(out);
                }
                out.put(0x00);
            }
        }
    }

    void Database::save_not_bson_keystore(const std::string &path) const
    {
        ofstream out(path, ios::out | ios::binary);

        auto cursor = kvstore->find("{}");
        while (cursor->has_next())
        {
            out.put(DOM_NODE_TYPE_OBJECT);
            cursor->next_dom()->to_not_bson(out);
        }
        out.put(0x00);
    }

    void Database::load_not_bson_collection(const std::string &col_name, const std::string &path)
    {
        auto col = get_collection(col_name);

        ifstream ifile(path, ios::in | ios::binary);

        while (ifile.get() == DOM_NODE_TYPE_OBJECT)
        {
            DomNode *doc = dom_node_allocator.make();
            doc->set_object();
            doc->from_not_bson(ifile, DOM_NODE_TYPE_OBJECT);
            col->append(doc);
        }
    }

    void Database::save_json(const std::string &path) const
    {
        ofstream ofile;
        ofile.open(path);
        ofile << "{";

        save_json_collection(ofile, kvstore);

        if (collections.size())
        {
            ofile << ",";
            auto iter = collections.begin();
            while (iter != collections.end())
            {
                save_json_collection(ofile, *iter);
                iter++;
                if (iter != collections.end())
                {
                    ofile << ",";
                }
            }
        }

        ofile << "}";
        ofile.close();
    }

    void Database::enable_journal(const std::string &jpath)
    {
        jw.set_enabled(true);
        jw.set_path(jpath);
    }

    void Database::disable_journal()
    {
        jw.set_enabled(false);
    }

    FILE_ERROR Database::consolidate(const std::string &path)
    {
        // Read the journal file and execute the commands.
        std::ifstream file(jw.get_path());
        if (file.is_open())
        {
            PauseJournal pause(jw);
            std::string line;
            while (std::getline(file, line))
            {
                std::string result = execute_command(line, true);
                if(result != "{\"msg\":\"OK\"}") {
                    std::cerr << "Journal replay failed: " << result << std::endl;
                    return FILE_ERROR_PARSE_ERROR;
                }
            }
            file.close();
        }

        // write the db to disk
        // noting that save will also erase the journal
        return save(path);
    }

    std::string Database::execute(const std::string &json)
    {
        return execute_command(json, false);
    }

    std::string Database::execute_command(const std::string &json, bool replay)
    {
        OwnedNode doc(DomNode::from_json(json));
        std::string result;

        result = "{\"error\":\"unknown command\"}";
        const auto *command = doc->find_member("cmd");
        if (!command)
        {
            result = "{\"error\":\"Missing cmd field\"}";
            return result;
        }

        if (!command->is_string())
        {
            result = "{\"error\":\"cmd field must be of type string\"}";
            return result;
        }

        const std::string cmd(command->get_string(), command->get_string_length());
        // These command fields cross null-terminated interfaces. Document
        // values and query parameters retain their full string lengths.
        for (const char *field : {"collection", "field", "query", "document", "key"})
        {
            const auto *value = doc->find_member(field);
            if (value && value->is_string() && std::memchr(value->get_string(), '\0', value->get_string_length()))
                return "{\"error\":\"Unexpected null character in command field\"}";
        }

        if (const auto *params = doc->find_member("params"))
        {
            auto *query = doc->get_member_node("query");
            if (!query || !query->is_string() ||
                (cmd != "findOne" && cmd != "find" && cmd != "update" && cmd != "upsert" && cmd != "drop"))
                return "{\"error\":\"params requires a query command with a string query\"}";
            try
            {
                const auto bound = bind_query(query->get_string(), *params);
                query->set_string(bound.c_str(), bound.size());
            }
            catch (const parse_error &error)
            {
                return "{\"error\":\"" + escape(error.what()) + "\"}";
            }
        }

        if (cmd == "count")
        {
            size_t count = collections.size();
            if (const auto *name = doc->find_member("collection"))
            {
                if (!name->is_string())
                    return "{\"error\":\"collection must be a string\"}";
                count = get_collection(name->get_string())->size();
            }
            return "{\"r\":1,\"count\":" + std::to_string(count) + "}";
        }

        else if (cmd == "dropCollection")
        {
            if (doc->has_member("collection") && doc->get_member("collection").is_string())
            {
                drop_collection(doc->get_member("collection").get_string());
                result = "{\"msg\":\"OK\"}";
            }
            else
            {
                result = "{\"error\":\"dropCollection command is missing a collection name\"}";
            }
        }

        else if (cmd == "createIndex")
        {
            if (doc->has_member("collection") && (doc->has_member("field")))
            {
                DomView colnode = doc->get_member("collection");
                DomView fieldnode = doc->get_member("field");
                if ((!colnode.is_string()) || (!fieldnode.is_string()))
                {
                    result = "{\"error\":\"both collection and field must be of type string\"}";
                    goto cleanup;
                }

                auto col = get_collection(colnode.get_string());
                col->create_index(fieldnode.get_string());
                result = "{\"msg\":\"OK\"}";
            }
            else
            {
                result = "{\"error\":\"Missing collection or 'field' field in createIndex command\"}";
            }
        }

        else if (cmd == "dropIndex")
        {
            if (doc->has_member("collection") && (doc->has_member("field")))
            {
                DomView colnode = doc->get_member("collection");
                DomView fieldnode = doc->get_member("field");
                if ((!colnode.is_string()) || (!fieldnode.is_string()))
                {
                    result = "{\"error\":\"both collection and field must be of type string\"}";
                    goto cleanup;
                }

                auto col = get_collection(colnode.get_string());
                col->drop_index(fieldnode.get_string());
                result = "{\"msg\":\"OK\"}";
            }
            else
            {
                result = "{\"error\":\"Missing collection or 'field' field in createIndex command\"}";
            }
        }

        else if (cmd == "findOne")
        {
            if (doc->has_member("collection") && doc->has_member("query"))
            {
                DomView colnode = doc->get_member("collection");
                DomView querynode = doc->get_member("query");
                if ((!colnode.is_string()) || (!querynode.is_string()))
                {
                    result = "{\"error\":\"both collection and query must be of type string\"}";
                    goto cleanup;
                }

                auto col = get_collection(colnode.get_string());
                result = col->find_one(querynode.get_string());
                goto cleanup;
            }
            else
            {
                result = "{\"error\":\"Collection and query fields are required\"}";
            }
        }

        else if (cmd == "find")
        {
            if (doc->has_member("collection") && doc->has_member("query"))
            {
                DomView colnode = doc->get_member("collection");
                DomView querynode = doc->get_member("query");
                if ((!colnode.is_string()) || (!querynode.is_string()))
                {
                    result = "{\"error\":\"both collection and query must be of type string\"}";
                    goto cleanup;
                }

                size_t limit = 20;
                if (doc->has_member("limit"))
                {
                    DomView limitnode = doc->get_member("limit");
                    if (limitnode.get_type() == DOM_NODE_TYPE_UINT)
                    {
                        limit = limitnode.get_uint();
                    }
                }

                auto col = get_collection(colnode.get_string());
                auto cursor = col->find(querynode.get_string());
                cursor->set_limit(limit);
                string r = "[";
                while (cursor->has_next())
                {
                    r += cursor->next();
                    if (cursor->has_next())
                    {
                        r += ",";
                    }
                }
                r += "]";
                result = r;
            }
            else
            {
                result = "{\"error\":\"Collection and query fields are required\"}";
            }
        }

        else if (cmd == "append")
        {
            if (doc->has_member("collection") && doc->has_member("document"))
            {
                DomView colnode = doc->get_member("collection");
                DomView docnode = doc->get_member("document");
                if ((!colnode.is_string()) || (!docnode.is_string()))
                {
                    result = "{\"error\":\"both collection and document must be of type string\"}";
                    goto cleanup;
                }

                auto col = get_collection(colnode.get_string());
                if (col->append(docnode.get_string()))
                {
                    result = "{\"msg\":\"OK\"}";
                }
                else
                {
                    result = "{\"error\":\"parse error\"}";
                }
            }
            else
            {
                result = "{\"error\":\"Collection and document fields are required\"}";
            }
        }

        else if (cmd == "update")
        {
            if (doc->has_member("collection") && doc->has_member("query") && doc->has_member("document"))
            {
                DomView colnode = doc->get_member("collection");
                DomView querynode = doc->get_member("query");
                DomView docnode = doc->get_member("document");
                if ((!colnode.is_string()) || (!querynode.is_string()) || (!docnode.is_string()))
                {
                    result = "{\"error\":\"both collection and document must be of type string\"}";
                    goto cleanup;
                }

                auto col = get_collection(colnode.get_string());
                result = col->update(querynode.get_string(), docnode.get_string())
                    ? "{\"msg\":\"OK\"}" : "{\"error\":\"invalid document\"}";
            }
            else
            {
                result = "{\"error\":\"Collection, query and document fields are required\"}";
            }
        }

        else if (cmd == "upsert")
        {
            if (doc->has_member("collection") && doc->has_member("query") && doc->has_member("document"))
            {
                DomView colnode = doc->get_member("collection");
                DomView querynode = doc->get_member("query");
                DomView docnode = doc->get_member("document");
                if ((!colnode.is_string()) || (!querynode.is_string()) || (!docnode.is_string()))
                {
                    result = "{\"error\":\"both collection and document must be of type string\"}";
                    goto cleanup;
                }

                auto col = get_collection(colnode.get_string());
                result = col->upsert(querynode.get_string(), docnode.get_string())
                    ? "{\"msg\":\"OK\"}" : "{\"error\":\"invalid document\"}";
            }
            else
            {
                result = "{\"error\":\"Collection, query and document fields are required\"}";
            }
        }

        else if (cmd == "drop")
        {
            if (doc->has_member("collection") && doc->has_member("query") && doc->has_member("limit"))
            {
                DomView colnode = doc->get_member("collection");
                DomView querynode = doc->get_member("query");
                DomView limitnode = doc->get_member("limit");

                if (!colnode.is_string() || !querynode.is_string() ||
                    limitnode.get_type() != DOM_NODE_TYPE_UINT || limitnode.get_uint() > SIZE_MAX)
                {
                    result = "{\"error\":\"collection and query must be strings and limit must be an unsigned integer\"}";
                    goto cleanup;
                }

                auto col = get_collection(colnode.get_string());
                if (replay && doc->has_member("ids"))
                {
                    const auto &ids = doc->get_member("ids");
                    if (ids.get_type() != DOM_NODE_TYPE_ARRAY ||
                        !col->replay_drop(querynode.get_string(), ids, limitnode.get_uint()))
                        return "{\"error\":\"Journal deletion does not match the snapshot\"}";
                }
                else
                    col->drop(querynode.get_string(), limitnode.get_uint() ? limitnode.get_uint() : SIZE_MAX);
                result = "{\"msg\":\"OK\"}";

            }
            else
            {
                result = "{\"error\":\"Collection, query and limit fields are required\"}";
            }
        }

        else if (cmd == "getValue")
        {
            if (doc->has_member("key"))
            {
                DomView keynode = doc->get_member("key");

                if (!keynode.is_string())
                {
                    result = "{\"error\":\"key field must be a string\"}";
                    goto cleanup;
                }

                auto *row = lookup_key(keynode.get_string());
                result = row ? row->stringify() : "";
            }
            else
            {
                result = "{\"error\":\"key field is required\"}";
            }
        }

        else if (cmd == "setValue")
        {
            if (doc->has_member("key") && doc->get_member("key").is_string() && doc->has_member("value"))
            {
                OwnedNode value(dom_node_allocator.make());
                value->copy(&doc->get_member("value"));
                store_value(doc->get_member("key").get_string(), std::move(value));
                result = "{\"msg\":\"OK\"}";
            }
            else
            {
                result = "{\"error\":\"key and value fields are required\"}";
            }
        }

        cleanup:
            return result;
    }

    void Database::save_json_collection(ofstream &ofile, Collection* col) const
    {
        ofile << "\"" << escape(col->get_name()) << "\":[";
        auto cursor = col->find("{}");
        while (cursor->has_next())
        {
            ofile << cursor->next();
            if (cursor->has_next())
            {
                ofile << ",";
            }
        }
        ofile << "]";
    }
}
