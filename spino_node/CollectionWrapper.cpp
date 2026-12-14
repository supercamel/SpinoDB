#include "CollectionWrapper.h"
#include "CursorWrapper.h"

using namespace Binding;

Napi::Object CollectionWrapper::Init(Napi::Env env, Napi::Object exports)
{
    exports.Set("bindQuery", Napi::Function::New(env, bindQuery));
    Napi::Function func =
        DefineClass(env,
                    "Collection",
                    {InstanceMethod("getName", &CollectionWrapper::getName),
                     InstanceMethod("createIndex", &CollectionWrapper::createIndex),
                     InstanceMethod("dropIndex", &CollectionWrapper::dropIndex),
                     InstanceMethod("findOne", &CollectionWrapper::findOne),
                     InstanceMethod("find", &CollectionWrapper::find),
                     InstanceMethod("append", &CollectionWrapper::append),
                     InstanceMethod("appendMany", &CollectionWrapper::appendMany),
                     InstanceMethod("upsert", &CollectionWrapper::upsert),
                     InstanceMethod("update", &CollectionWrapper::update),
                     InstanceMethod("drop", &CollectionWrapper::drop),
                     InstanceMethod("size", &CollectionWrapper::size)});
    env.GetInstanceData<Constructors>()->collection = Napi::Persistent(func);
    return exports;
}

namespace
{
    // Bound the number of live JS handles even when reading a large array.
    template<class F>
    void forEachElement(Napi::Array array, F visit)
    {
        const auto length = array.Length();
        for (uint32_t i = 0; i < length;)
        {
            Napi::HandleScope chunk(array.Env());
            const auto end = i + std::min<uint32_t>(length - i, 32);
            for (; i < end; ++i)
                visit(array.Get(i));
        }
    }

    struct Parent
    {
        Napi::Value value;
        const Parent *previous;
    };

    Spino::OwnedNode fromJS(Napi::Value value, napi_valuetype type, const Parent *parent)
    {
        auto env = value.Env();
        Spino::OwnedNode node(Spino::dom_node_allocator.make());
        switch (type)
        {
        case napi_bigint:
        {
            bool exact;
            auto n = value.As<Napi::BigInt>().Uint64Value(&exact);
            if (exact)
                node->set_uint(n);
            else
                node->set_int(integer<int64_t>(value));
            break;
        }
        case napi_number:
        {
            const double n = value.As<Napi::Number>().DoubleValue();
            if (!std::isfinite(n))
                throw Napi::RangeError::New(env, "Expected a finite number");
            if (n != std::trunc(n))
                node->set_double(n);
            else if (std::abs(n) > maxSafe)
                throw Napi::RangeError::New(env, "Use BigInt for integers outside the safe range");
            else if (n < 0)
                node->set_int(static_cast<int64_t>(n));
            else
                node->set_uint(static_cast<uint64_t>(n));
            break;
        }
        case napi_string:
        {
            Utf8 s(value);
            node->set_string(s.data(), s.length, true);
            break;
        }
        case napi_boolean:
            node->set_bool(value.As<Napi::Boolean>().Value());
            break;
        case napi_object:
        {
            for (auto ancestor = parent; ancestor; ancestor = ancestor->previous)
                if (ancestor->value.StrictEquals(value))
                    throw Napi::TypeError::New(env, "Circular document");
            const Parent current{value, parent};
            if (value.IsArray())
            {
                node->set_array();
                forEachElement(value.As<Napi::Array>(), [&](Napi::Value field) {
                    auto child = fromJS(field, field.Type(), &current);
                    node->push_back(child.get());
                    child.release();
                });
                break;
            }

            node->set_object();
            auto obj = value.As<Napi::Object>();
            napi_value names;
            NAPI_THROW_IF_FAILED_VOID(env, napi_get_all_property_names(env, obj, napi_key_own_only,
                static_cast<napi_key_filter>(napi_key_enumerable | napi_key_skip_symbols),
                napi_key_numbers_to_strings, &names));
            forEachElement(Napi::Array(env, names), [&](Napi::Value key) {
                // An earlier getter may have deleted a later property.
                if (!obj.HasOwnProperty(key))
                    return;
                auto field = obj.Get(key);
                auto fieldType = field.Type();
                if (fieldType == napi_undefined)
                    return;
                Utf8 name(key);
                if (std::memchr(name.data(), 0, name.length))
                    throw Napi::TypeError::New(env, "Unexpected null character in field name");
                auto child = fromJS(field, fieldType, &current);
                node->add_member(name.data(), child.get());
                child.release();
            });
            break;
        }
        case napi_null:
        case napi_undefined:
            break;
        default:
            throw Napi::TypeError::New(env, "Unsupported document value");
        }
        return node;
    }

    Spino::OwnedNode document(Napi::Value value)
    {
        Spino::OwnedNode node;
        const auto type = value.Type();
        if (type == napi_string)
        {
            const auto json = Utf8(value).str();
            if (json.find('\0') != std::string::npos)
                throw Napi::TypeError::New(value.Env(), "Unexpected null character in JSON");
            node.reset(Spino::DomNode::from_json(json));
        }
        else
        {
            node = fromJS(value, type, nullptr);
        }
        if (!Spino::Collection::is_document(node.get()))
            throw Napi::TypeError::New(value.Env(), "Expected a document with an optional unsigned integer _id");
        return node;
    }
}

Napi::Value CollectionWrapper::bindQuery(const Napi::CallbackInfo &info)
{
    const auto query = argument(info, 2);
    if (!info[1].IsArray())
        throw Napi::TypeError::New(info.Env(), "Expected an array of query parameters");
    Spino::DomNode params;
    params.set_array();
    forEachElement(info[1].As<Napi::Array>(), [&](Napi::Value value) {
        const auto type = value.Type();
        if (type != napi_string && type != napi_boolean && type != napi_number && type != napi_bigint)
            throw Napi::TypeError::New(info.Env(), "Expected a scalar query parameter");
        auto scalar = fromJS(value, type, nullptr);
        params.push_back(scalar.get());
        scalar.release();
    });
    return Napi::String::New(info.Env(), Spino::bind_query(query, params));
}

Napi::Value Binding::toJS(Napi::Env env, const Spino::DomView *node, const ResultKeys *keys)
{
    if (!node)
        return env.Null();
    switch (node->get_type())
    {
        case Spino::DOM_NODE_TYPE_OBJECT:
        {
            auto obj = Napi::Object::New(env);
            auto it = node->member_begin();
            const auto end = node->member_end();
            while (it != end)
            {
                Napi::HandleScope chunk(env);
                napi_property_descriptor fields[ResultKeys::capacity];
                size_t count = 0;
                for (; it != end && count < ResultKeys::capacity; ++it)
                {
                    const char *name = it.get_key();
                    napi_value key = nullptr;
                    if (keys && count < keys->count && keys->names[count] == name)
                    {
                        key = keys->keys[count];
                        name = nullptr;
                    }
                    fields[count++] = {name, key, nullptr, nullptr, nullptr,
                                       toJS(env, &it.get_value()), napi_default_jsproperty, nullptr};
                }
                NAPI_THROW_IF_FAILED_VOID(env, napi_define_properties(env, obj, count, fields));
                keys = nullptr;
            }
            return obj;
        }
        case Spino::DOM_NODE_TYPE_ARRAY:
        {
            auto array = Napi::Array::New(env);
            uint32_t i = 0;
            auto it = node->element_begin();
            const auto end = node->element_end();
            while (it != end)
            {
                Napi::HandleScope chunk(env);
                for (size_t n = 0; n < 32 && it != end; ++n, ++it)
                    array.Set(i++, toJS(env, &it.get_value()));
            }
            return array;
        }
        case Spino::DOM_NODE_TYPE_LONG_STRING:
        case Spino::DOM_NODE_TYPE_SHORT_STRING:
            return Napi::String::New(env, node->get_string(), node->get_string_length());
        case Spino::DOM_NODE_TYPE_INT:
            return jsInteger(env, node->get_int());
        case Spino::DOM_NODE_TYPE_UINT:
            return jsInteger(env, node->get_uint());
        case Spino::DOM_NODE_TYPE_DOUBLE:
            return Napi::Number::New(env, node->get_double());
        case Spino::DOM_NODE_TYPE_BOOL:
            return Napi::Boolean::New(env, node->get_bool());
        default:
            return env.Null();
    }
}

CollectionWrapper::CollectionWrapper(const Napi::CallbackInfo &info)
    : Napi::ObjectWrap<CollectionWrapper>(info)
{
    if (info.Length() != 1 || !info[0].IsExternal())
        throw Napi::TypeError::New(info.Env(), "Use getCollection() to obtain a collection");
    handle = *info[0].As<Napi::External<CollectionHandle>>().Data();
}

Spino::Collection &CollectionWrapper::get(Napi::Env env) const
{
    if (handle.revision.expired())
        throw Napi::Error::New(env, "Collection is no longer available");
    return *handle.collection;
}

Napi::Value CollectionWrapper::getName(const Napi::CallbackInfo &info)
{
    arity(info, 0);
    return Napi::String::New(info.Env(), get(info.Env()).get_name());
}

Napi::Value CollectionWrapper::createIndex(const Napi::CallbackInfo &info)
{
    get(info.Env()).create_index(argument(info));
    return info.Env().Null();
}

Napi::Value CollectionWrapper::dropIndex(const Napi::CallbackInfo &info)
{
    get(info.Env()).drop_index(argument(info));
    return info.Env().Null();
}

Napi::Value CollectionWrapper::findOne(const Napi::CallbackInfo &info)
{
    auto *row = get(info.Env()).find_one_dom(argument(info));
    if (!row)
        return Napi::String::New(info.Env(), "");
    return toJS(info.Env(), row);
}

Napi::Value CollectionWrapper::find(const Napi::CallbackInfo &info)
{
    auto env = info.Env();
    auto cursor = get(env).find(argument(info));
    CursorHandle result{handle, cursor, *handle.revision.lock()};
    return env.GetInstanceData<Constructors>()->cursor.New({
        Napi::External<CursorHandle>::New(env, &result)});
}

Napi::Value CollectionWrapper::append(const Napi::CallbackInfo &info)
{
    arity(info, 1);
    auto node = document(info[0]);
    get(info.Env()).append(node.get());
    node.release();
    return info.Env().Null();
}

Napi::Value CollectionWrapper::appendMany(const Napi::CallbackInfo &info)
{
    arity(info, 1);
    auto env = info.Env();
    if (!info[0].IsArray())
        throw Napi::TypeError::New(env, "Expected an array of documents");

    // Finish conversion before changing the collection. Getters can throw or
    // even drop this collection, so only borrow it after reading all JS values.
    auto array = info[0].As<Napi::Array>();
    std::vector<Spino::OwnedNode> docs;
    docs.reserve(array.Length());
    forEachElement(array, [&](Napi::Value value) { docs.push_back(document(value)); });

    auto &collection = get(env);
    for (auto &doc : docs)
        collection.append(doc.release());
    return Napi::Number::New(env, docs.size());
}

Napi::Value CollectionWrapper::upsert(const Napi::CallbackInfo &info)
{
    auto query = argument(info, 2);
    auto node = document(info[1]);
    get(info.Env()).upsert(query, node.get());
    node.release();
    return info.Env().Null();
}

Napi::Value CollectionWrapper::update(const Napi::CallbackInfo &info)
{
    auto query = argument(info, 2);
    auto node = document(info[1]);
    get(info.Env()).update(query, node.get());
    return info.Env().Null();
}

Napi::Value CollectionWrapper::drop(const Napi::CallbackInfo &info)
{
    bool limited = info.Length() == 2;
    auto query = argument(info, limited ? 2 : 1);
    auto count = get(info.Env()).drop(query, limited ? limit(info[1]) : SIZE_MAX);
    return jsInteger(info.Env(), count);
}

Napi::Value CollectionWrapper::size(const Napi::CallbackInfo &info)
{
    arity(info, 0);
    return jsInteger(info.Env(), get(info.Env()).size());
}
