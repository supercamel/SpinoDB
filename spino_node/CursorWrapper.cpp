#include "CursorWrapper.h"

using namespace Binding;

Napi::Object CursorWrapper::Init(Napi::Env env, Napi::Object exports)
{
    Napi::Function func =
        DefineClass(env,
                    "Cursor",
                    {
                        InstanceMethod("next", &CursorWrapper::next),
                        InstanceMethod("hasNext", &CursorWrapper::hasNext),
                        InstanceMethod("count", &CursorWrapper::count),
                        InstanceMethod("setLimit", &CursorWrapper::setLimit),
                        InstanceMethod("toArray", &CursorWrapper::toArray)
                    });
    env.GetInstanceData<Constructors>()->cursor = Napi::Persistent(func);
    return exports;
}

CursorWrapper::CursorWrapper(const Napi::CallbackInfo &info)
    : Napi::ObjectWrap<CursorWrapper>(info)
{
    if (info.Length() != 1 || !info[0].IsExternal())
        throw Napi::TypeError::New(info.Env(), "Use find() to obtain a cursor");
    handle = *info[0].As<Napi::External<CursorHandle>>().Data();
}

Spino::Cursor &CursorWrapper::get(Napi::Env env) const
{
    auto revision = handle.owner.revision.lock();
    if (!revision || *revision != handle.version)
        throw Napi::Error::New(env, "Collection changed, run find() again");
    return *handle.cursor;
}

Napi::Value CursorWrapper::next(const Napi::CallbackInfo &info)
{
    arity(info, 0);
    return toJS(info.Env(), get(info.Env()).next_dom());
}

Napi::Value CursorWrapper::hasNext(const Napi::CallbackInfo &info)
{
    arity(info, 0);
    return Napi::Boolean::New(info.Env(), get(info.Env()).has_next());
}

Napi::Value CursorWrapper::count(const Napi::CallbackInfo &info)
{
    arity(info, 0);
    return jsInteger(info.Env(), get(info.Env()).count());
}

Napi::Value CursorWrapper::setLimit(const Napi::CallbackInfo &info)
{
    arity(info, 1);
    get(info.Env()).set_limit(limit(info[0]));
    return info.This();
}

Napi::Value CursorWrapper::toArray(const Napi::CallbackInfo &info)
{
    arity(info, 0);
    auto env = info.Env();
    auto &cursor = get(env);
    auto result = Napi::Array::New(env);
    uint32_t i = 0;
    if (!cursor.has_next())
        return result;

    // Keep only the first row's field names alive across handle scopes.
    ResultKeys keys;
    auto *first = cursor.next_dom();
    const auto end = first->member_end();
    for (auto it = first->member_begin(); it != end && keys.count < keys.capacity; ++it)
    {
        keys.names[keys.count] = it.get_key();
        keys.keys[keys.count++] = Napi::String::New(env, it.get_key());
    }
    result.Set(i++, toJS(env, first, &keys));
    while (cursor.has_next())
    {
        Napi::HandleScope chunk(env);
        for (size_t n = 0; n < 32 && cursor.has_next(); ++n)
            result.Set(i++, toJS(env, cursor.next_dom(), &keys));
    }
    return result;
}
