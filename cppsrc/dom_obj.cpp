#include "dom_obj.h"
#include "dom_node.h"
#if __cplusplus >= 201703L
#include <string_view>
#endif

namespace Spino {
    const DomView& MemberIterator::operator*() const
    {
        return *(it->second);
    }

    const DomView* MemberIterator::operator->() const
    {
        return it->second;
    }

    const DomView& MemberIterator::get_value()
    {
        return *(it->second);
    }

#ifdef __cpp_lib_memory_resource
    // Like the DOM node pool, reuse storage for small allocations across documents.
    // Construct the resource on first use so it outlives objects that use it.
    static std::pmr::memory_resource* field_pool()
    {
        static SPINO_POOL_STORAGE std::pmr::unsynchronized_pool_resource pool;
        return &pool;
    }

    DomObject::DomObject() : members(field_pool()) {}
#else
    DomObject::DomObject() = default;
#endif

    DomObject::~DomObject() {
        for(auto& i : members) {
            dom_node_allocator.delete_object(i.second);
        }
    }

    DomNode* DomObject::find_member(const char* key) const
    {
#ifdef __cpp_lib_string_view
        // Compute the key length once for the entire tree traversal.
        auto it = members.find(std::string_view(key));
#else
        auto it = members.find(key);
#endif
        return it == members.end() ? nullptr : it->second;
    }

    bool DomObject::has_member(const char* key) const
    {
        return find_member(key) != nullptr;
    }

    void DomObject::append(const char* key, DomNode* val)
    {
        // The first occurrence owns the field. Release a redundant value.
        if (!members.emplace(key, val).second)
            dom_node_allocator.delete_object(val);
    }

    void DomObject::remove(const char* key) 
    {
        auto result = members.find(key);
        if(result != members.end()) {
            dom_node_allocator.delete_object(result->second);
            members.erase(result);
        }
    }

    const DomView& DomObject::get_member(const char* key) const
    {
        return *(members.find(key)->second);
    }

    DomNode* DomObject::get_member_node(const char* key) const
    {
        return find_member(key);
    }

    MemberIterator DomObject::member_begin() const
    {
        return MemberIterator(&members, members.begin());
    }

    MemberIterator DomObject::member_end() const
    {
        return MemberIterator(&members, members.end());
    }


    void DomObject::stringify(rapidjson::Writer<rapidjson::StringBuffer>& sb) const
    {
        sb.StartObject();

        for(auto& i : members) {
            sb.Key(i.first.c_str(), i.first.size());
            i.second->stringify(sb);
        }
        sb.EndObject();
    }

    SPINO_POOL_STORAGE DomObjectAllocatorType dom_object_allocator;
}
