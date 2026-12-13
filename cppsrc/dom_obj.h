#ifndef DOM_OBJ_INCLUDED
#define DOM_OBJ_INCLUDED

#include <map>
#if __cplusplus >= 201703L && __has_include(<memory_resource>)
#include <memory_resource>
#endif
#include <string>
#include "objpool.h"
#include "rapidjson/writer.h"
#include "rapidjson/stringbuffer.h"

namespace Spino {
#ifdef __cpp_lib_memory_resource
    using DomMapType = std::pmr::map<std::string, class DomNode*, std::less<>>;
#else
    using DomMapType = std::map<std::string, class DomNode*, std::less<>>;
#endif
    class MemberIterator 
    {
        public:
            MemberIterator(const DomMapType *members, DomMapType::const_iterator it) :
                members(members), it(it)
            {
            }

            bool operator==(const MemberIterator &other) const
            {
                return it == other.it;
            }

            bool operator!=(const MemberIterator &other) const
            {
                return it != other.it;
            }

            const class DomView& operator*() const;
            const class DomView* operator->() const;

            void operator++(int i)
            {
                ++it;
            }

            void operator++()
            {
                ++it;
            }

            bool has_next()
            {
                return it != members->end();
            }

            const char* get_key()
            {
                return it->first.c_str();
            }

            const class DomView& get_value();

        private:
            const DomMapType *members;
            DomMapType::const_iterator it;

    };


    class DomObject
    {
        public:
            DomObject();
            ~DomObject();
            bool has_member(const char* name) const;
            DomNode* find_member(const char* name) const;
            void append(const char* member, class DomNode* val);
            void remove(const char* member);

            const class DomView& get_member(const char* key) const;
            DomNode* get_member_node(const char* key) const;

            MemberIterator member_begin() const;
            MemberIterator member_end() const;

            void stringify(rapidjson::Writer<rapidjson::StringBuffer>& sb) const;

        private:
            DomMapType members;
    };

    typedef ObjectAllocator<DomObject, 1024> DomObjectAllocatorType;
    extern SPINO_POOL_STORAGE DomObjectAllocatorType dom_object_allocator;

}

#endif

