//  Copyright 2021 Sam Cowen <samuel.cowen@camelsoftware.com>
//
//  Permission is hereby granted, free of charge, to any person obtaining a
//  copy of this software and associated documentation files (the "Software"),
//  to deal in the Software without restriction, including without limitation
//  the rights to use, copy, modify, merge, publish, distribute, sublicense,
//  and/or sell copies of the Software, and to permit persons to whom the
//  Software is furnished to do so, subject to the following conditions:
//
//  The above copyright notice and this permission notice shall be included in
//  all copies or substantial portions of the Software.
//
//  THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS
//  OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
//  FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
//  AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
//  LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
//  FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
//  DEALINGS IN THE SOFTWARE.

#include "SpinoWrapper.h"
#include "CollectionWrapper.h"

using namespace Binding;

Napi::Object DatabaseWrapper::Init(Napi::Env env, Napi::Object exports)
{
    Napi::Function func =
        DefineClass(env,
                    "Spino",
                    {InstanceMethod("getCollection", &DatabaseWrapper::getCollection),
                    InstanceMethod("hasCollection", &DatabaseWrapper::hasCollection),
                    InstanceMethod("listCollections", &DatabaseWrapper::listCollections),
                    InstanceMethod("dropCollection", &DatabaseWrapper::dropCollection),
                    InstanceMethod("setBoolValue", &DatabaseWrapper::setBoolValue),
                    InstanceMethod("getBoolValue", &DatabaseWrapper::getBoolValue),
                    InstanceMethod("setIntValue", &DatabaseWrapper::setIntValue),
                    InstanceMethod("getIntValue", &DatabaseWrapper::getIntValue),
                    InstanceMethod("setUintValue", &DatabaseWrapper::setUintValue),
                    InstanceMethod("getUintValue", &DatabaseWrapper::getUintValue),
                    InstanceMethod("setDoubleValue", &DatabaseWrapper::setDoubleValue),
                    InstanceMethod("getDoubleValue", &DatabaseWrapper::getDoubleValue),
                    InstanceMethod("setStringValue", &DatabaseWrapper::setStringValue),
                    InstanceMethod("getStringValue", &DatabaseWrapper::getStringValue),
                    InstanceMethod("hasKey", &DatabaseWrapper::hasKey),
                    InstanceMethod("save", &DatabaseWrapper::save),
                    InstanceMethod("load", &DatabaseWrapper::load),
                    InstanceMethod("enableJournal", &DatabaseWrapper::enableJournal),
                    InstanceMethod("disableJournal", &DatabaseWrapper::disableJournal),
                    InstanceMethod("consolidate", &DatabaseWrapper::consolidate),
                    InstanceMethod("execute", &DatabaseWrapper::execute)
                    });
    exports.Set("Spino", func);
    return exports;
}

DatabaseWrapper::DatabaseWrapper(const Napi::CallbackInfo &info)
    : Napi::ObjectWrap<DatabaseWrapper>(info), db(std::make_shared<Spino::Database>())
{
    arity(info, 0);
}

Napi::Value DatabaseWrapper::getCollection(const Napi::CallbackInfo &info)
{
    auto env = info.Env();
    auto *collection = db->get_collection(argument(info));
    CollectionHandle handle{db, collection, collection->revision()};
    return env.GetInstanceData<Constructors>()->collection.New({
        Napi::External<CollectionHandle>::New(env, &handle)});
}

Napi::Value DatabaseWrapper::hasCollection(const Napi::CallbackInfo &info)
{
    return Napi::Boolean::New(info.Env(), db->has_collection(argument(info)));
}

Napi::Value DatabaseWrapper::listCollections(const Napi::CallbackInfo &info)
{
    arity(info, 0);
    auto names = db->listCollections();
    auto result = Napi::Array::New(info.Env(), names.size());
    for (size_t i = 0; i < names.size(); ++i)
        result.Set(i, names[i]);
    return result;
}

Napi::Value DatabaseWrapper::dropCollection(const Napi::CallbackInfo &info)
{
    db->drop_collection(argument(info));
    return info.Env().Undefined();
}

Napi::Value DatabaseWrapper::setBoolValue(const Napi::CallbackInfo &info)
{
    const auto key = argument(info, 2);
    if (!info[1].IsBoolean())
        throw Napi::TypeError::New(info.Env(), "Expected a boolean");
    db->set_bool_value(key, info[1].As<Napi::Boolean>().Value());
    return info.Env().Undefined();
}

Napi::Value DatabaseWrapper::getBoolValue(const Napi::CallbackInfo &info)
{
    return Napi::Boolean::New(info.Env(), db->get_bool_value(argument(info)));
}

Napi::Value DatabaseWrapper::setIntValue(const Napi::CallbackInfo &info)
{
    const auto key = argument(info, 2);
    db->set_int_value(key, integer<int64_t>(info[1]));
    return info.Env().Undefined();
}

Napi::Value DatabaseWrapper::getIntValue(const Napi::CallbackInfo &info)
{
    return jsInteger(info.Env(), db->get_int_value(argument(info)));
}

Napi::Value DatabaseWrapper::setUintValue(const Napi::CallbackInfo &info)
{
    const auto key = argument(info, 2);
    db->set_uint_value(key, integer<uint64_t>(info[1]));
    return info.Env().Undefined();
}

Napi::Value DatabaseWrapper::getUintValue(const Napi::CallbackInfo &info)
{
    return jsInteger(info.Env(), db->get_uint_value(argument(info)));
}

Napi::Value DatabaseWrapper::setDoubleValue(const Napi::CallbackInfo &info)
{
    const auto key = argument(info, 2);
    db->set_double_value(key, number(info[1]));
    return info.Env().Undefined();
}

Napi::Value DatabaseWrapper::getDoubleValue(const Napi::CallbackInfo &info)
{
    return Napi::Number::New(info.Env(), db->get_double_value(argument(info)));
}

Napi::Value DatabaseWrapper::setStringValue(const Napi::CallbackInfo &info)
{
    const auto key = argument(info, 2);
    db->set_string_value(key, text(info[1]));
    return info.Env().Undefined();
}

Napi::Value DatabaseWrapper::getStringValue(const Napi::CallbackInfo &info)
{
    const auto *v = db->get_value(argument(info));
    return v && v->is_string() ? toJS(info.Env(), v) : Napi::String::New(info.Env(), "");
}

Napi::Value DatabaseWrapper::hasKey(const Napi::CallbackInfo &info)
{
    return Napi::Boolean::New(info.Env(), db->has_key(argument(info)));
}

Napi::Value DatabaseWrapper::save(const Napi::CallbackInfo &info)
{
    if (db->save(argument(info)) != Spino::FILE_ERROR_NONE)
        throw Napi::Error::New(info.Env(), "Could not save database");
    return info.Env().Undefined();
}

Napi::Value DatabaseWrapper::load(const Napi::CallbackInfo &info)
{
    return Napi::Boolean::New(info.Env(), db->load(argument(info)) == Spino::FILE_ERROR_NONE);
}

Napi::Value DatabaseWrapper::consolidate(const Napi::CallbackInfo &info)
{
    if (db->consolidate(argument(info)) != Spino::FILE_ERROR_NONE)
        throw Napi::Error::New(info.Env(), "Could not consolidate journal");
    return info.Env().Undefined();
}

Napi::Value DatabaseWrapper::enableJournal(const Napi::CallbackInfo &info)
{
    auto path = argument(info);
    if (!std::ofstream(path, std::ios::app))
        throw Napi::Error::New(info.Env(), "Could not open journal");
    db->enable_journal(path);
    return info.Env().Undefined();
}

Napi::Value DatabaseWrapper::disableJournal(const Napi::CallbackInfo &info)
{
    arity(info, 0);
    db->disable_journal();
    return info.Env().Undefined();
}

Napi::Value DatabaseWrapper::execute(const Napi::CallbackInfo &info)
{
    return Napi::String::New(info.Env(), db->execute(argument(info)));
}

Napi::Value DatabaseWrapper::Escape(const Napi::CallbackInfo &info)
{
    arity(info, 1);
    return Napi::String::New(info.Env(), Spino::escape(text(info[0])));
}

Napi::Value DatabaseWrapper::Unescape(const Napi::CallbackInfo &info)
{
    return Napi::String::New(info.Env(), Spino::unescape(argument(info)));
}
