#pragma once

#include <napi.h>
#include <cmath>
#include "database.h"

namespace Binding
{
    // Each Node environment owns its own JavaScript constructors.
    struct Constructors
    {
        Napi::FunctionReference collection;
        Napi::FunctionReference cursor;
    };

    struct CollectionHandle
    {
        std::shared_ptr<Spino::Database> database;
        Spino::Collection *collection;
        std::weak_ptr<const uint64_t> revision;
    };

    struct CursorHandle
    {
        CollectionHandle owner;
        std::shared_ptr<Spino::Cursor> cursor;
        uint64_t version;
    };

    inline void arity(const Napi::CallbackInfo &info, size_t count)
    {
        if (info.Length() != count)
            throw Napi::TypeError::New(info.Env(), "Expected " + std::to_string(count) + " arguments");
    }

    // Read short names and string values in one Node-API call. A truncated
    // UTF-8 write can leave up to three bytes unused before the terminator.
    struct Utf8
    {
        char buffer[128];
        std::string large;
        size_t length;

        explicit Utf8(Napi::Value value)
        {
            auto env = value.Env();
            NAPI_THROW_IF_FAILED_VOID(env, napi_get_value_string_utf8(
                env, value, buffer, sizeof(buffer), &length));
            if (length >= sizeof(buffer) - 4)
            {
                large = value.As<Napi::String>().Utf8Value();
                length = large.size();
            }
        }

        std::string str() && {
            return large.empty() ? std::string(buffer, length) : std::move(large);
        }

        const char *data() const { return large.empty() ? buffer : large.c_str(); }
    };

    inline std::string text(Napi::Value value)
    {
        if (!value.IsString())
            throw Napi::TypeError::New(value.Env(), "Expected a string");
        return Utf8(value).str();
    }

    // Names, paths, queries and JSON text pass through C string APIs.
    inline std::string argument(const Napi::CallbackInfo &info, size_t count = 1)
    {
        arity(info, count);
        auto result = text(info[0]);
        if (result.find('\0') != std::string::npos)
            throw Napi::TypeError::New(info.Env(), "Unexpected null character");
        return result;
    }

    inline double number(Napi::Value value)
    {
        if (!value.IsNumber())
            throw Napi::TypeError::New(value.Env(), "Expected a number");
        double n = value.As<Napi::Number>().DoubleValue();
        if (!std::isfinite(n))
            throw Napi::RangeError::New(value.Env(), "Expected a finite number");
        return n;
    }

    constexpr int64_t maxSafe = 9007199254740991LL;

    template<typename T>
    T integer(Napi::Value value)
    {
        if (value.IsBigInt())
        {
            bool exact;
            T n;
            if constexpr (std::is_signed_v<T>)
                n = value.As<Napi::BigInt>().Int64Value(&exact);
            else
                n = value.As<Napi::BigInt>().Uint64Value(&exact);
            if (exact)
                return n;
        }
        else
        {
            double n = number(value);
            if (std::trunc(n) == n && std::abs(n) <= maxSafe && (std::is_signed_v<T> || n >= 0))
                return static_cast<T>(n);
        }
        throw Napi::RangeError::New(value.Env(), "Expected a safe integer or an in-range 64-bit BigInt");
    }

    inline size_t limit(Napi::Value value)
    {
        auto n = integer<uint64_t>(value);
        if (n > SIZE_MAX)
            throw Napi::RangeError::New(value.Env(), "Limit exceeds platform size");
        return static_cast<size_t>(n);
    }

    template<typename T>
    Napi::Value jsInteger(Napi::Env env, T n)
    {
        if constexpr (std::is_signed_v<T>)
        {
            if (n < -maxSafe || n > maxSafe)
                return Napi::BigInt::New(env, static_cast<int64_t>(n));
        }
        else if (n > static_cast<uint64_t>(maxSafe))
            return Napi::BigInt::New(env, static_cast<uint64_t>(n));
        return Napi::Number::New(env, static_cast<double>(n));
    }

    // Local to one toArray() call. Reuse property names for rows of the same shape.
    struct ResultKeys
    {
        static constexpr size_t capacity = 16;
        std::string names[capacity];
        napi_value keys[capacity];
        size_t count = 0;
    };

    Napi::Value toJS(Napi::Env env, const Spino::DomView *node, const ResultKeys *keys = nullptr);
}
