#ifndef SPINO_CURSOR_H
#define SPINO_CURSOR_H

#include "query_parser.h"
#include "query_executor.h"
#include "rapidjson/writer.h"
#include "rapidjson/stringbuffer.h"
#include "spino_squirrel.h"

#include <iostream>
using namespace std;


namespace Spino
{
    class Cursor
    {
    public:
        Cursor(std::vector<Index>* indices, const std::string &query)
        {
            QueryParser parser(*indices, query);
            const auto *instructions = parser.parse_query(range);
            if (instructions->empty())
                full_scan = indices;
            executor.set_instructions(instructions);
            iter = range.first;
            seek_match();
        }

        bool has_next() const
        {
            return n_results < limit && iter != range.second;
        }

        const char *next()
        {
            const DomView *result = next_dom();
            sb.Clear();
            writer.Reset(sb);
            if (result != nullptr)
            {
                result->stringify(writer);
                return sb.GetString();
            }
            else 
            {
                return nullptr;
            }
        }

        DomView *next_dom()
        {
            if (!has_next())
                return nullptr;
            DomNode *result = *iter->second;
            ++n_results;
            ++iter;
            if (n_results < limit)
                seek_match();
            return result;
        }

        std::string run_script(std::string script) {
            HSQUIRRELVM v;
            v = sq_open(1024); 
            sq_setprintfunc(v, squirrelPrintFunc, squirrelErrorFunc);
            sq_setcompilererrorhandler(v, squirrelCompileError);

            loadSquirrelStdLib(v);

            sq_pushroottable(v);
            sq_compilebuffer(
                    v, script.c_str(), script.length(), "cursor script", true);
            sq_pushroottable(v);
            sq_call(v, 1, SQFalse, SQFalse);


            while(has_next()) {
                sq_pushroottable(v);
                sq_pushstring(v,"result",-1);
                sq_get(v,-2); //get the function from the root table
                sq_pushroottable(v); //'this' (function environment object)
                squirrelPushJsonObj(v, next_dom());
                sq_call(v,2,SQFalse,SQFalse);
                sq_pop(v,2); //pops the roottable and the function
            }

            sq_pushroottable(v);
            sq_pushstring(v, "stringify", -1);
            sq_get(v, -2);
            sq_pushstring(v, "finalize", -1);
            sq_get(v, -3);
            sq_pushroottable(v);
            sq_call(v, 1, SQTrue, SQFalse);

            if(sq_gettype(v, -1) != OT_STRING) {
                sq_call(v, 2, SQTrue, SQFalse);
            }

            std::string ret;
            const char* pcstr;
            sq_getstring(v, -1, &pcstr);
            ret = pcstr;
            sq_pop(v, 2);
            sq_close(v);
            return ret;
        }

        size_t count()
        {
            if (full_scan)
                return std::min(limit, full_scan->front().index.size());
            // The cursor has already evaluated the consumed prefix and located
            // the next match. Counting must not move it or scan that prefix again.
            if (!has_next())
                return std::min(n_results, limit);
            size_t r = n_results + 1;
            auto itr = std::next(iter);
            while (itr != range.second && r < limit)
            {
                if (executor.execute_query(*itr->second))
                {
                    r++;
                }
                itr++;
            }
            return r;
        }

        IndexIterator get_iter()
        {
            return iter;
        }

        void set_limit(size_t l)
        {
            if (l > n_results && n_results >= limit)
                seek_match();
            limit = l;
        }

    private:
        void seek_match()
        {
            while (iter != range.second && !executor.execute_query(*iter->second))
                ++iter;
        }

        const std::vector<Index>* full_scan = nullptr;
        IndexIterator iter;
        IndexIteratorRange range;
        QueryExecutor executor;
        size_t limit = SIZE_MAX;
        size_t n_results = 0;
        rapidjson::StringBuffer sb;
        rapidjson::Writer<rapidjson::StringBuffer> writer;
    };
}

#endif
