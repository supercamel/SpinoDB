#include "collection.h"
#include "rapidjson/writer.h"
#include "rapidjson/stringbuffer.h"
#include <set>

namespace Spino
{
    Collection::Collection(const std::string &name, JournalWriter &jw) : name(name), jw(jw)
    {
        indices.push_back({"_id"});
        id = 0;
    }

    Collection::~Collection()
    {
        while (nodes.size())
        {
            auto *node = nodes.back();
            dom_node_allocator.delete_object(node);
            nodes.pop_back();
        }
    }

    void Collection::create_index(const std::string &name)
    {
        ++*version;
        indices.emplace_back(name);
        auto &index = indices.back();
        for (auto it = nodes.begin(); it != nodes.end(); ++it)
            insert_index_entry(index, it);
    }

    void Collection::drop_index(const std::string &name)
    {
        if (name == "_id")
            return; // Full scans always use this index.
        for (auto &idx : indices)
        {
            if (idx.field_name == name)
            {
                ++*version;
                indices.erase(indices.begin() + (&idx - &indices[0]));
                return;
            }
        }
    }

    std::string Collection::find_one(const std::string& query)
    {
        const auto *doc = find_one_dom(query);
        if (!doc)
            return "";
        sb.Clear();
        writer.Reset(sb);
        doc->stringify(writer);
        return std::string(sb.GetString(), sb.GetSize());
    }

    DomView *Collection::find_one_dom(const std::string &query)
    {
        QueryParser parser(indices, query);
        IndexIteratorRange range;
        executor.set_instructions(parser.parse_query(range));
        for (auto it = range.first; it != range.second; ++it)
        {
            if (executor.execute_query(*it->second))
                return *it->second;
        }
        return nullptr;
    }

    DomView *Collection::find_one_dom(const std::string &index_key, const DomView &value)
    {
        for (auto &idx : indices)
        {
            if (idx.field_name == index_key)
            {
                auto result = idx.index.find(value);
                if (result != idx.index.end())
                {
                    return *result->second;
                }
            }
        }
        return nullptr;
    }

    shared_ptr<Cursor> Collection::find(const std::string &query)
    {
        return std::make_shared<Cursor>(get_indices(), query);
    }

    size_t Collection::drop(const std::string &query, size_t limit)
    {
        size_t ret = 0;
        const bool limited = jw.get_enabled() && limit < nodes.size();
        std::vector<uint64_t> removed;

        // Upsert relies on drop validating the query even for an empty collection.
        QueryParser parser(indices, query);
        IndexIteratorRange range;
        executor.set_instructions(parser.parse_query(range));
        // Erasing from a multimap invalidates only the erased entry.
        for (auto it = range.first; it != range.second && ret < limit;)
        {
            const auto current = it++;
            const auto row = current->second;
            if (!executor.execute_query(*row))
                continue;
            if (limited)
                removed.push_back((*row)->get_member("_id").get_uint());
            drop_one_by_iter(row, &parser.scan_index(), current);
            ++ret;
        }

        if (ret && jw.get_enabled()) {

            rapidjson::StringBuffer sb;
            rapidjson::Writer<rapidjson::StringBuffer> writer(sb);
            writer.StartObject();
            writer.Key("cmd");
            writer.String("drop");
            writer.Key("collection");
            writer.String(name.c_str());
            writer.Key("query");
            writer.String(query.c_str());
            writer.Key("limit");
            writer.Uint64(ret);
            // Secondary indexes are not persisted. A limit can select different
            // rows when the same predicate is evaluated in primary-key order.
            if (limited && ret == limit)
            {
                writer.Key("ids");
                writer.StartArray();
                for (auto id : removed)
                    writer.Uint64(id);
                writer.EndArray();
            }

            writer.EndObject();
            jw.append(sb.GetString(), sb.GetSize());
        }
        return ret;
    }

    bool Collection::replay_drop(const std::string &query, const DomView &ids, uint64_t count)
    {
        std::multiset<uint64_t> wanted;
        for (auto it = ids.element_begin(); it != ids.element_end(); ++it)
        {
            if (it->get_type() != DOM_NODE_TYPE_UINT)
                return false;
            wanted.insert(it->get_uint());
        }
        if (wanted.size() != count)
            return false;

        // Verify the entire selection before modifying the collection.
        std::vector<NodeListIterator> matches;
        auto cursor = find(query);
        while (!wanted.empty() && cursor->has_next())
        {
            auto row = cursor->get_iter()->second;
            auto id = cursor->next_dom()->get_member("_id").get_uint();
            auto found = wanted.find(id);
            if (found != wanted.end())
            {
                matches.push_back(row);
                wanted.erase(found);
            }
        }
        if (!wanted.empty())
            return false;
        for (auto row : matches)
            drop_one_by_iter(row);
        return true;
    }

    bool Collection::is_document(const DomNode *node)
    {
        if (!node || node->get_type() != DOM_NODE_TYPE_OBJECT)
            return false;
        const auto *key = node->find_member("_id");
        return !key || key->get_type() == DOM_NODE_TYPE_UINT;
    }

    void Collection::upsert(const std::string &query, DomNode *replacement)
    {
        if (!is_document(replacement))
            return;
        drop(query);
        append(replacement);
    }

    bool Collection::upsert(const std::string &query, const std::string &json)
    {
        OwnedNode dom(DomNode::from_json(json));
        if (!is_document(dom.get()))
            return false;
        upsert(query, dom.get());
        dom.release();
        return true;
    }

    bool Collection::update(const std::string& query, const std::string& json)
    {
        OwnedNode dom(DomNode::from_json(json));
        if (!is_document(dom.get()))
            return false;
        update(query, dom.get());
        return true;
    }

    void Collection::update(const std::string &query, DomNode* node)
    {
        if (!is_document(node))
            return;
        QueryParser query_parser(indices, query);
        IndexIteratorRange range;
        executor.set_instructions(query_parser.parse_query(range));

        // Only fields present in the patch can invalidate an index key.
        std::vector<Index*> affected;
        for (auto &index : indices)
            if (node->has_member(index.field_name))
                affected.push_back(&index);

        // Defer changes to indexed fields so the scan remains stable.
        std::vector<NodeListIterator> matches;
        bool updated = false;
        for (auto it = range.first; it != range.second; ++it)
        {
            if (!executor.execute_query(*it->second))
                continue;
            updated = true;
            if (affected.empty())
                merge_docs(*it->second, node);
            else
                matches.push_back(it->second);
        }
        for (auto match : matches)
        {
            for (auto *index : affected)
                remove_index_entry(*index, match);
            merge_docs(*match, node);
            for (auto *index : affected)
                insert_index_entry(*index, match);
        }
        if (updated)
            ++*version;
        if (updated && jw.get_enabled())
            journal_document(node, &query);
    }

    void Collection::journal_document(const DomNode *node, const std::string *query)
    {
        sb.Clear();
        writer.Reset(sb);
        node->stringify(writer);

        rapidjson::StringBuffer record;
        rapidjson::Writer<rapidjson::StringBuffer> out(record);
        out.StartObject();
        out.Key("cmd");
        out.String(query ? "update" : "append");
        out.Key("collection");
        out.String(name.c_str());
        if (query)
        {
            out.Key("query");
            out.String(query->c_str());
        }
        out.Key("document");
        out.String(sb.GetString(), sb.GetSize());
        out.EndObject();
        jw.append(record.GetString(), record.GetSize());
    }

    void Collection::append(DomNode *node)
    {
        if (!node || node->get_type() != DOM_NODE_TYPE_OBJECT)
            return;

        const auto *key = node->find_member("_id");
        if (!key)
            node->add_member("_id", dom_node_allocator.make(id++));
        else if (key->get_type() != DOM_NODE_TYPE_UINT)
            return;
        else if (key->get_uint() >= id)
            id = key->get_uint() + 1;

        ++*version;
        nodes.emplace_back(node);

        auto end = nodes.end();
        end--;

        for (auto &index : indices)
            insert_index_entry(index, end);

        if (jw.get_enabled())
            journal_document(node);
    }

    bool Collection::append(const std::string &json)
    {
        OwnedNode node(DomNode::from_json(json));
        if (!is_document(node.get()))
            return false;
        append(node.release());
        return true;
    }

    size_t Collection::size()
    {
        return nodes.size();
    }

    void Collection::print()
    {
        for (const auto *node : nodes)
            std::cout << node->stringify() << '\n';
    }

    std::vector<Index>* Collection::get_indices() { return &indices; }

    void Collection::clear()
    {
        if (jw.get_enabled())
        {
            drop("{}", SIZE_MAX);
            return;
        }
        for (auto &node : nodes)
        {
            dom_node_allocator.delete_object(node);
        }
        ++*version;
        nodes.clear();

        for (auto &index : indices)
        {
            index.index.clear();
        }
    }

    void Collection::drop_one_by_iter(NodeListIterator iter, const Index *source, IndexIterator position)
    {
        // A scan already located the exact entry, even for duplicate keys.
        for (auto &index : indices)
        {
            if (&index == source)
                index.index.erase(position);
            else
                remove_index_entry(index, iter);
        }

        dom_node_allocator.delete_object(*iter);
        ++*version;
        nodes.erase(iter);
    }

    void Collection::insert_index_entry(Index &index, NodeListIterator row)
    {
        if (const auto *value = (*row)->find_member(index.field_name.c_str()))
            index.index.emplace_hint(index.index.end(), *value, row);
    }

    void Collection::remove_index_entry(Index &index, NodeListIterator row)
    {
        if (const auto *value = (*row)->find_member(index.field_name.c_str()))
        {
            auto range = index.index.equal_range(*value);
            for (auto it = range.first; it != range.second; ++it)
            {
                if (it->second == row)
                {
                    index.index.erase(it);
                    break;
                }
            }
        }
    }

    void Collection::to_not_bson(std::ostream &os)
    {
        if (nodes.empty())
            return;

        // Reuse one buffer, batching small writes without buffering the database.
        std::vector<char> buffer;
        constexpr size_t batch = 64 * 1024;
        buffer.reserve(batch);
        for (const auto *node : nodes)
        {
            buffer.push_back(DOM_NODE_TYPE_OBJECT);
            node->to_not_bson_buff(buffer);
            if (buffer.size() >= batch)
            {
                os.write(buffer.data(), buffer.size());
                buffer.clear();
            }
        }
        if (!buffer.empty())
            os.write(buffer.data(), buffer.size());
    }

    void Collection::merge_docs(DomNode* dst, const DomView* src)
    {
        for (auto iter = src->member_begin(); iter != src->member_end(); ++iter)
        {
            auto *current = dst->get_member_node(iter.get_key());
            const auto &value = iter.get_value();
            if (!current)
            {
                OwnedNode added(dom_node_allocator.make());
                added->copy(&value);
                dst->add_member(iter.get_key(), added.get());
                added.release();
            }
            else if (value.get_type() == DOM_NODE_TYPE_OBJECT && current->get_type() == DOM_NODE_TYPE_OBJECT)
                merge_docs(current, &value);
            else
                current->copy(&value);
        }
    }
}
