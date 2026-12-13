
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

#include <napi.h>
#include "SpinoWrapper.h"
#include "CollectionWrapper.h"
#include "CursorWrapper.h"


namespace SpinoDB
{

    Napi::Object InitAll(Napi::Env env, Napi::Object exports)
    {
        env.SetInstanceData(new Binding::Constructors());
        exports.Set(Napi::String::New(env, "escape"),
                    Napi::Function::New(env, DatabaseWrapper::Escape));
        exports.Set(Napi::String::New(env, "unescape"),
                    Napi::Function::New(env, DatabaseWrapper::Unescape));

        CursorWrapper::Init(env, exports);
        // init the collection wrapper and database wrapper
        CollectionWrapper::Init(env, exports);
        return DatabaseWrapper::Init(env, exports);
    }

    NODE_API_MODULE(addon, InitAll)

}
