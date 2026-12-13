#include "dom_node.h"
#include "dom_obj.h"
#include "dom_arr.h"
#include "parser.h"
#include <new>

namespace Spino
{
    DomView::DomView()
    {
        type = DOM_NODE_TYPE_NULL;
        memset(value.bytes, 0, 16);
        value.u = 0;
    }

    DomNode::DomNode()
    {
        type = DOM_NODE_TYPE_NULL;
        memset(value.bytes, 0, 16);
        value.u = 0;
    }

    DomNode::DomNode(int i)
    {
        set_int(i);
    }

    DomNode::DomNode(uint32_t u)
    {
        set_uint(u);
    }

    DomNode::DomNode(int64_t i)
    {
        type = DOM_NODE_TYPE_INT;
        value.i = i;
    }

    DomNode::DomNode(uint64_t u)
    {
        type = DOM_NODE_TYPE_UINT;
        value.u = u;
    }

    DomNode::DomNode(double d)
    {
        type = DOM_NODE_TYPE_DOUBLE;
        value.d = d;
    }

    DomNode::DomNode(const std::string &str)
    {
        set_string(str.c_str(), str.length(), true);
    }

    DomNode::DomNode(const char *str, size_t len, bool copy)
    {
        set_string(str, len, copy);
    }

    DomNode::DomNode(bool b)
    {
        type = DOM_NODE_TYPE_BOOL;
        value.b = b;
    }

    DomNode &DomNode::operator=(DomNode &other)
    {
        if (this == &other)
            return *this;
        destroy();
        type = other.type;
        value = other.value;
        other.type = DOM_NODE_TYPE_INVALID;
        other.value.u = 0;
        return *this;
    }

    // assignment operator
    DomView &DomView::operator=(const DomView &other)
    {
        type = other.type;
        value = other.value;
        return *this;
    }

    // Distinct integers can round to the same double. In a tie above the
    // safe-integer range both operands are integral, including any double.
    int DomView::compare_large_numbers(const DomView &other, double rounded) const
    {
        if (type == DOM_NODE_TYPE_DOUBLE && other.type == DOM_NODE_TYPE_DOUBLE)
            return 0;
        if (rounded < 0)
        {
            const auto a = type == DOM_NODE_TYPE_INT ? value.i : static_cast<int64_t>(rounded);
            const auto b = other.type == DOM_NODE_TYPE_INT ? other.value.i : static_cast<int64_t>(rounded);
            return (a > b) - (a < b);
        }
        // UINT64_MAX rounds up to 2^64, outside the range of uint64_t.
        if (rounded == 0x1p64)
            return (type == DOM_NODE_TYPE_DOUBLE) - (other.type == DOM_NODE_TYPE_DOUBLE);
        auto exact = [rounded](const DomView &v) -> uint64_t {
            if (v.type == DOM_NODE_TYPE_UINT)
                return v.value.u;
            return v.type == DOM_NODE_TYPE_INT ? static_cast<uint64_t>(v.value.i) : static_cast<uint64_t>(rounded);
        };
        const auto a = exact(*this), b = exact(other);
        return (a > b) - (a < b);
    }

    bool DomView::operator==(const DomView &other) const
    {
        if ((type == DOM_NODE_TYPE_UINT) && (other.type == DOM_NODE_TYPE_UINT))
        {
            return value.u == other.value.u;
        }
        else if ((type == DOM_NODE_TYPE_INT) && (other.type == DOM_NODE_TYPE_INT))
        {
            return value.i == other.value.i;
        }
        else if (is_numeric() && other.is_numeric())
        {
            const double a = get_numeric_as_double();
            return a == other.get_numeric_as_double() &&
                   ((a > -0x1p53 && a < 0x1p53) || compare_large_numbers(other, a) == 0);
        }
        else if (is_string() && other.is_string())
        {
            uint32_t len_a = get_string_length();
            uint32_t len_b = other.get_string_length();
            if (len_a != len_b)
            {
                return false;
            }

            return memcmp(get_string(), other.get_string(), len_a) == 0;
        }
        return false;
    }

    bool DomView::operator>=(const DomView &other) const
    {
        if (is_numeric() && other.is_numeric())
        {
            return other < *this || *this == other;
        }
        else if (is_string() && other.is_string())
        {
            return strcmp(get_string(), other.get_string()) >= 0;
        }
        return false;
    }

    bool DomView::operator<=(const DomView &other) const
    {
        if (is_numeric() && other.is_numeric())
        {
            return *this < other || *this == other;
        }
        else if (is_string() && other.is_string())
        {
            return strcmp(get_string(), other.get_string()) <= 0;
        }
        return false;
    }

    bool DomView::operator>(const DomView &other) const
    {
        if (is_numeric() && other.is_numeric())
        {
            return other < *this;
        }
        else if (is_string() && other.is_string())
        {
            return strcmp(get_string(), other.get_string()) > 0;
        }
        return false;
    }

    bool DomView::equals(DomView* other) const
    {
        return *this == *other;
    }

    void DomNode::set_invalid()
    {
        destroy();
        type = DOM_NODE_TYPE_INVALID;
    }

    void DomNode::set_object()
    {
        destroy();
        type = DOM_NODE_TYPE_OBJECT;
        // value.ptr = (void*)(new DomObject());
        value.ptr = (void *)(dom_object_allocator.make());
    }

    DomObject *DomView::get_object() const
    {
        return (DomObject *)(value.ptr);
    }

    const DomView* DomView::find_member(const char* name) const
    {
        return type == DOM_NODE_TYPE_OBJECT ? get_object()->find_member(name) : nullptr;
    }

    bool DomView::has_member(const std::string &name) const
    {
        return get_object()->has_member(name.c_str());
    }

    const DomView &DomView::get_member(const std::string &name) const
    {
        if (type == DOM_NODE_TYPE_OBJECT)
        {
            return get_object()->get_member(name.c_str());
        }
        else
        {
            throw std::runtime_error("DomView::get_member() called on non-object");
        }
    }

    const DomView &DomView::get_element(size_t index) const
    {
        if (type == DOM_NODE_TYPE_ARRAY)
        {
            return get_array()->get_index(index);
        }
        else
        {
            throw std::runtime_error("DomView::get_element() called on non-array");
        }
    }

    ElementIterator DomView::element_begin() const
    {
        if (type == DOM_NODE_TYPE_ARRAY)
        {
            return get_array()->element_begin();
        }
        else
        {
            throw std::runtime_error("DomView::element_begin() called on non-array");
        }
    }

    ElementIterator DomView::element_end() const
    {
        if (type == DOM_NODE_TYPE_ARRAY)
        {
            return get_array()->element_end();
        }
        else
        {
            throw std::runtime_error("DomView::element_end() called on non-array");
        }
    }

    MemberIterator DomView::member_begin() const
    {
        if (type == DOM_NODE_TYPE_OBJECT)
        {
            return get_object()->member_begin();
        }
        else
        {
            throw std::runtime_error("DomView::member_begin() called on non-object");
        }
    }

    MemberIterator DomView::member_end() const
    {
        if (type == DOM_NODE_TYPE_OBJECT)
        {
            return get_object()->member_end();
        }
        else
        {
            throw std::runtime_error("DomView::member_end() called on non-object");
        }
    }

    DomNode* DomNode::from_json(const std::string& json)
    {
        // Parsing transfers the root to the caller. Reuse only the SAX
        // reader's scratch storage and the empty stack on successive calls.
        thread_local Parser parser;
        return parser.parse(json);
    }

    DomNode* DomNode::from_json_file(const std::string& json) 
    {
        Parser parser;
        DomNode* node = parser.parse_file(json);
        return node;
    }

    void DomNode::set_array()
    {
        destroy();
        type = DOM_NODE_TYPE_ARRAY;
        value.ptr = (void *)(new DomArray());
    }

    DomArray *DomView::get_array() const
    {
        return (DomArray *)(value.ptr);
    }

    void DomNode::set_int(int64_t i)
    {
        destroy();
        type = DOM_NODE_TYPE_INT;
        value.i = i;
    }

    void DomNode::set_uint(uint64_t u)
    {
        destroy();
        type = DOM_NODE_TYPE_UINT;
        value.u = u;
    }

    void DomNode::set_double(double d)
    {
        destroy();
        type = DOM_NODE_TYPE_DOUBLE;
        value.d = d;
    }

    double DomView::get_double() const
    {
        return value.d;
    }

    void DomNode::set_bool(bool b)
    {
        destroy();
        type = DOM_NODE_TYPE_BOOL;
        value.b = b;
    }

    bool DomView::get_bool() const
    {
        return value.b;
    }

    void DomNode::set_string(const char *c, size_t len, bool copy)
    {
        destroy();
        if (len == 0)
        {
            len = strlen(c);
        }

        if (len <= MAX_SHORT_STRING_LEN)
        {
            type = DOM_NODE_TYPE_SHORT_STRING;
            memcpy(value.sstr.str, c, len);
            value.sstr.str[len] = 0;
            value.sstr.len = len;
        }
        else
        {
            type = DOM_NODE_TYPE_LONG_STRING;
            if (copy)
            {
                value.str.str = (char*)malloc(len + 1);
                memcpy((void*)value.str.str, c, len);
                ((char *)(value.str.str))[len] = 0;
                value.str.len = len;
            }
            else
            {
                value.str.str = c;
                value.str.len = len;
            }
        }
    }

    void DomNode::set_null()
    {
        destroy();
    }

    void DomNode::copy(const DomView *other)
    {
        destroy();
        auto other_type = other->get_type();
        if (other_type == DOM_NODE_TYPE_LONG_STRING)
        {
            set_string(other->get_string(), other->value.str.len, true);
        }
        else if (other_type == DOM_NODE_TYPE_SHORT_STRING)
        {
            memcpy(value.sstr.str, other->value.sstr.str, other->value.sstr.len);
            value.sstr.len = other->value.sstr.len;
            value.sstr.str[value.sstr.len] = 0;
            type = DOM_NODE_TYPE_SHORT_STRING;
            
        }
        else if (other_type == DOM_NODE_TYPE_BOOL)
        {
            set_bool(other->get_bool());
        }
        else if (other_type == DOM_NODE_TYPE_DOUBLE)
        {
            set_double(other->get_double());
        }
        else if (other_type == DOM_NODE_TYPE_INT)
        {
            set_int(other->get_int());
        }
        else if (other_type == DOM_NODE_TYPE_UINT)
        {
            set_uint(other->get_uint());
        }
        else if (other_type == DOM_NODE_TYPE_ARRAY)
        {
            set_array();
            DomArray *self = get_array();
            DomArray *other_arr = other->get_array();
            for (auto it = other_arr->element_begin(); it != other_arr->element_end(); it++)
            {
                DomNode *n = dom_node_allocator.make();
                n->copy(&(*it));
                self->push_back(n);
            }
        }
        else if (other_type == DOM_NODE_TYPE_OBJECT)
        {
            set_object();
            DomObject *self = get_object();
            DomObject *other_obj = other->get_object();
            for (auto it = other_obj->member_begin(); it != other_obj->member_end(); it++)
            {
                DomNode *n = dom_node_allocator.make();
                n->copy(&(it.get_value()));
                self->append(it.get_key(), n);
            }
        }
        else if(other_type == DOM_NODE_TYPE_NULL)
        {
            set_null();
        }
        else if(other_type == DOM_NODE_TYPE_INVALID)
        {
            type = DOM_NODE_TYPE_INVALID;
            value.u = 0;
        }
    }

    void DomNode::from_not_bson(std::ifstream &fin, DOM_NODE_TYPE node_type)
    {
        switch (node_type)
        {
        case DOM_NODE_TYPE_OBJECT: // object
        {
            char typec = fin.get();
            while (typec != 0 && fin)
            {
                DomNode *child = dom_node_allocator.make();
                std::string key;
                std::getline(fin, key, '\0');

                if(typec == DOM_NODE_TYPE_ARRAY) {
                    child->set_array();
                }
                else if(typec == DOM_NODE_TYPE_OBJECT) {
                    child->set_object();
                }
                child->from_not_bson(fin, (DOM_NODE_TYPE)typec);
                add_member(key, child);
                typec = fin.get(); 
            } 
        }
        break;

        case DOM_NODE_TYPE_ARRAY: // array
        {
            char typec = fin.get();
            while (typec != 0 && fin)
            {
                DomNode *child = dom_node_allocator.make();
                fin.get();

                if(typec == DOM_NODE_TYPE_ARRAY) {
                    child->set_array();
                }
                else if(typec == DOM_NODE_TYPE_OBJECT) {
                    child->set_object();
                }
                child->from_not_bson(fin, (DOM_NODE_TYPE)typec);
                get_array()->push_back(child);
                typec = fin.get();
            }
        }
        break;
        case DOM_NODE_TYPE_BOOL:
        {
            set_bool(fin.get());
        }
        break;
        case DOM_NODE_TYPE_INT:
        {
            fin.read((char *)value.bytes, 8);
            type = DOM_NODE_TYPE_INT;
        }
        break;
        case DOM_NODE_TYPE_UINT:
        {
            fin.read((char *)&value.bytes[0], 8);
            type = DOM_NODE_TYPE_UINT;
        }
        break;
        case DOM_NODE_TYPE_DOUBLE:
        {
            fin.read((char *)value.bytes, 8);
            type = DOM_NODE_TYPE_DOUBLE;
        }
        break;
        case DOM_NODE_TYPE_LONG_STRING:
        case DOM_NODE_TYPE_SHORT_STRING:
        {
            uint32_t length = 0;
            if (node_type == DOM_NODE_TYPE_SHORT_STRING)
                length = static_cast<unsigned char>(fin.get());
            else
                fin.read(reinterpret_cast<char*>(&length), sizeof(length));
            std::string text(length, '\0');
            fin.read(text.data(), length);
            set_string(text.c_str(), length, true);
            break;
        }
        case DOM_NODE_TYPE_NULL:
            set_null();
            break;
        default:
            fin.setstate(std::ios::failbit);
            break;
        }
    }

    void DomView::to_not_bson_buff(std::vector<char> &buff) const
    {
        switch (type)
        {
        case DOM_NODE_TYPE_OBJECT: // object
        {
            for (auto it = get_object()->member_begin(); it != get_object()->member_end(); it++)
            {
                buff.push_back(it.get_value().get_type());
                const auto *key = it.get_key();
                buff.insert(buff.end(), key, key + strlen(key) + 1);
                it.get_value().to_not_bson_buff(buff);
            }
            buff.push_back(0x00);
        }
        break;

        case DOM_NODE_TYPE_ARRAY: // array
        {
            for (auto it = get_array()->element_begin(); it != get_array()->element_end(); it++)
            {
                buff.push_back(it->get_type());
                buff.push_back(0x00);
                it->to_not_bson_buff(buff);
            }
            buff.push_back(0x00);
        }
        break;
        case DOM_NODE_TYPE_BOOL:
        {
            buff.push_back(get_bool());
        }
        break;
        case DOM_NODE_TYPE_INT:
        {
            buff.insert(buff.end(), value.bytes, value.bytes + 8);
        }
        break;
        case DOM_NODE_TYPE_UINT:
        {
            buff.insert(buff.end(), value.bytes, value.bytes + 8);
        }
        break;
        case DOM_NODE_TYPE_DOUBLE:
        {
            buff.insert(buff.end(), value.bytes, value.bytes + 8);
        }
        break;
        case DOM_NODE_TYPE_LONG_STRING:
        {
            uint32_t len = value.str.len;
            buff.insert(buff.end(), (char*)&len, ((char*)&len) + 4);
            buff.insert(buff.end(), value.str.str, value.str.str + len);
        }
        break;
        case DOM_NODE_TYPE_SHORT_STRING:
        {
            buff.push_back(value.sstr.len);
            buff.insert(buff.end(), value.sstr.str, value.sstr.str + value.sstr.len);
        }
        break;
        default:
            break;
        }
    }

    void DomView::to_not_bson(std::ostream &fout) const
    {
        switch (get_type())
        {
        case DOM_NODE_TYPE_INVALID:
        case DOM_NODE_TYPE_END:
        case DOM_NODE_TYPE_NULL:
            break;
        case DOM_NODE_TYPE_BOOL:
        {
            if (get_bool())
            {
                fout.put(0x01);
            }
            else
            {
                fout.put(0x00);
            }
        }
        break;
        case DOM_NODE_TYPE_INT:
        {
            const uint8_t *pi = &value.bytes[0];
            fout.write((char *)pi, 8);
        }
        break;
        case DOM_NODE_TYPE_UINT:
        {
            const uint8_t *pi = &value.bytes[0];
            fout.write((char *)pi, 8);
        }
        break;
        case DOM_NODE_TYPE_DOUBLE:
        {
            const uint8_t *pi = &value.bytes[0];
            fout.write((char *)pi, 8);
        }
        break;
        case DOM_NODE_TYPE_LONG_STRING:
        {
            uint32_t len = value.str.len;
            fout.write((char *)&len, 4);
            fout.write(value.str.str, len);
        }
        break;
        case DOM_NODE_TYPE_SHORT_STRING:
        {
            fout.put(value.sstr.len);
            fout.write(value.sstr.str, value.sstr.len);
        }
        break;
        case DOM_NODE_TYPE_ARRAY:
        {
            const DomArray *arr = get_array();
            auto it = arr->element_begin();
            while (it != arr->element_end())
            {
                fout.put(it->get_type());
                fout.put(0x00);
                it->to_not_bson(fout);
                ++it;
            }
            fout.put(0x00);
        }
        break;
        case DOM_NODE_TYPE_OBJECT:
        {
            const DomObject *obj = get_object();
            auto it = obj->member_begin();
            while (it != obj->member_end())
            {
                fout.put(it.get_value().get_type());
                fout.write(it.get_key(), strlen(it.get_key()));
                fout.put(0x00);
                it.get_value().to_not_bson(fout);
                ++it;
            }
            fout.put(0x00);
        }
        }
    }

    void DomView::stringify(rapidjson::Writer<rapidjson::StringBuffer>& sb) const
    {
        switch (type)
        {
        case DOM_NODE_TYPE_INT:
            sb.Int64(value.i);
            break;
        case DOM_NODE_TYPE_UINT:
            sb.Uint64(value.u);
            break;
        case DOM_NODE_TYPE_DOUBLE:
            sb.Double(value.d);
            break;
        case DOM_NODE_TYPE_BOOL:
            sb.Bool(value.b);
            break;
        case DOM_NODE_TYPE_NULL:
            sb.Null();
            break;
        case DOM_NODE_TYPE_LONG_STRING:
        case DOM_NODE_TYPE_SHORT_STRING:
            sb.String(get_string(), get_string_length());
            break;
        case DOM_NODE_TYPE_OBJECT:
            get_object()->stringify(sb);
            break;
        case DOM_NODE_TYPE_ARRAY:
            get_array()->stringify(sb);
            break;
        default:
            break;
        }
    }

    std::string DomView::stringify() const 
    {
        rapidjson::StringBuffer sb;
        rapidjson::Writer<rapidjson::StringBuffer> writer(sb);
        stringify(writer);
        return sb.GetString();
    }

    DomNode::~DomNode()
    {
        destroy();
    }

    void DomNode::destroy()
    {
        switch (type)
        {
        case DOM_NODE_TYPE_INT:
        case DOM_NODE_TYPE_UINT:
        case DOM_NODE_TYPE_DOUBLE:
        case DOM_NODE_TYPE_BOOL:
        case DOM_NODE_TYPE_NULL:
        case DOM_NODE_TYPE_INVALID:
        case DOM_NODE_TYPE_SHORT_STRING:
        case DOM_NODE_TYPE_END:
            break;
        case DOM_NODE_TYPE_LONG_STRING:
        {
            free((void*)value.str.str);
        }
        break;
        case DOM_NODE_TYPE_ARRAY:
        {
            delete get_array();
        }
        break;
        case DOM_NODE_TYPE_OBJECT:
        {
            // delete get_object();
            dom_object_allocator.delete_object(get_object());
        }
        break;
        }
        type = DOM_NODE_TYPE_NULL;
    }

    void DomNode::add_member(const char *name, DomNode *node)
    {
        if (type == DOM_NODE_TYPE_OBJECT)
        {
            get_object()->append(name, node);
        }
        else
        {
            cout << "add_member: not an object" << endl;
        }
    }

    void DomNode::remove_member(const std::string &name)
    {
        if (type == DOM_NODE_TYPE_OBJECT)
        {
            get_object()->remove(name.c_str());
        }
        else
        {
            cout << "remove_member: not an object" << endl;
        }
    }

    void DomNode::push_back(DomNode *node)
    {
        if (type == DOM_NODE_TYPE_ARRAY)
        {
            get_array()->push_back(node);
        }
        else
        {
            cout << "push_back: not an array" << endl;
        }
    }

    void DomNode::pop_back()
    {
        if (type == DOM_NODE_TYPE_ARRAY)
        {
            get_array()->pop_back();
        }
        else
        {
            cout << "pop_back: not an array" << endl;
        }
    }

    DomNode* DomNode::get_element_node(size_t index)
    {
        if (type == DOM_NODE_TYPE_ARRAY)
        {
            return get_array()->get_index_node(index);
        }
        else
        {
            cout << "get_element: not an array" << endl;
            return nullptr;
        }
    }

    DomNode* DomNode::get_member_node(const std::string &name)
    {
        if (type == DOM_NODE_TYPE_OBJECT)
        {
            return get_object()->get_member_node(name.c_str());
        }
        else
        {
            cout << "get_member: not an object" << endl;
            return nullptr;
        }
    }

    ElementIterator DomNode::erase(ElementIterator iter) {
        if (type == DOM_NODE_TYPE_ARRAY)
        {
            return get_array()->erase(iter);
        }
        else
        {
            cout << "erase: not an array" << endl;
        }
        return iter;
    }

    SPINO_POOL_STORAGE DomNodeAllocatorType dom_node_allocator;

}
