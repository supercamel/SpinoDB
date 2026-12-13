#ifndef SPINO_COLLECTION_H
#define SPINO_COLLECTION_H

#include <string>
#include <vector>
#include <memory>
#include <chrono>

#include "dom_node.h"
#include "parser.h"
#include "query_parser.h"
#include "query_executor.h"
#include "cursor.h"
#include "journal.h"
#include "rapidjson/document.h"

#include <iostream>

namespace Spino
{

    using namespace std;
    using std::chrono::duration;
    using std::chrono::duration_cast;
    using std::chrono::high_resolution_clock;
    using std::chrono::milliseconds;

    class Collection
    {
    public:
        Collection(const std::string& name, JournalWriter &jw);
        ~Collection();
        const std::string& get_name() { return name; }
        void create_index(const std::string& name);
        void drop_index(const std::string& name);
        std::string find_one(const std::string& query);
        DomView* find_one_dom(const std::string& query);
        DomView* find_one_dom(const std::string& index_key, const DomView& value);
        shared_ptr<Cursor> find(const std::string& query);
        size_t drop(const std::string& query, size_t limit = 1);

        void upsert(const std::string& query, DomNode *replacement);
        bool upsert(const std::string& query, const std::string& json);

        void update(const std::string& query, DomNode* node);
        bool update(const std::string& query, const std::string& json);

        static bool is_document(const DomNode *node);
        // Bindings can detect deletion and iterator invalidation without retaining rows.
        std::weak_ptr<const uint64_t> revision() const { return version; }
        void append(DomNode *node);
        bool append(const std::string& json);

        size_t size();
        std::vector<Index>* get_indices();
        void print();

        void clear();

        void to_not_bson(std::ostream& out);

    private:
        friend class Database;
        bool replay_drop(const std::string &query, const DomView &ids, uint64_t count);
        void merge_docs(DomNode* node, const DomView* view);
        void drop_one_by_iter(NodeListIterator row, const Index *source = nullptr, IndexIterator position = {});
        void insert_index_entry(Index &index, NodeListIterator row);
        void remove_index_entry(Index &index, NodeListIterator row);
        void journal_document(const DomNode *node, const std::string *query = nullptr);
        rapidjson::StringBuffer sb;
        rapidjson::Writer<rapidjson::StringBuffer> writer;

        std::string name;
#ifdef __cpp_lib_memory_resource
        ContainerType nodes{row_pool()};
#else
        ContainerType nodes;
#endif
        [[maybe_unused]] std::vector<Index> indices;
        std::shared_ptr<uint64_t> version = std::make_shared<uint64_t>(0);
        uint64_t id;
        QueryExecutor executor;
        JournalWriter &jw;
    };

}

#endif
