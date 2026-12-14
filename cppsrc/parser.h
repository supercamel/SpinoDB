#ifndef SPINO_JSON_PARSER_H
#define SPINO_JSON_PARSER_H

#include <exception>
#include <memory>
#include <vector>
#include "dom_node.h"
#include "rapidjson/reader.h"
#include "rapidjson/rapidjson.h"
#include "rapidjson/document.h"
#include "rapidjson/filereadstream.h"
#include "rapidjson/error/en.h"

namespace Spino
{
    class json_parse_error : public exception
    {
    public:
        json_parse_error()
        {
            msg = "JSON parse error";
        }

        json_parse_error(std::string _msg)
        {
            msg = _msg;
        }

        virtual const char *what() const throw()
        {
            return msg.c_str();
        }

    private:
        std::string msg;
    };

    class Parser : public rapidjson::BaseReaderHandler<rapidjson::UTF8<>, Parser>
    {
    public:
        Parser()
        {
            stack.reserve(16);
        }

        ~Parser()
        {
        }

        bool Null()
        {
            OwnedNode node(dom_node_allocator.make());
            node->set_null();
            stack.push_back(std::move(node));
            return true;
        }

        bool Bool(bool b)
        {
            OwnedNode node(dom_node_allocator.make());
            node->set_bool(b);
            stack.push_back(std::move(node));
            return true;
        }

        bool Int(int i)
        {
            OwnedNode node(dom_node_allocator.make());
            node->set_int(i);
            stack.push_back(std::move(node));
            return true;
        }

        bool Uint(unsigned u)
        {
            OwnedNode node(dom_node_allocator.make());
            node->set_uint(u);
            stack.push_back(std::move(node));
            return true;
        }

        bool Int64(int64_t i)
        {
            OwnedNode node(dom_node_allocator.make());
            node->set_int(i);
            stack.push_back(std::move(node));
            return true;
        }

        bool Uint64(uint64_t u)
        {
            OwnedNode node(dom_node_allocator.make());
            node->set_uint(u);
            stack.push_back(std::move(node));
            return true;
        }

        bool Double(double d)
        {
            OwnedNode node(dom_node_allocator.make());
            node->set_double(d);
            stack.push_back(std::move(node));
            return true;
        }

        bool String(const char *str, rapidjson::SizeType length, bool copy)
        {
            OwnedNode node(dom_node_allocator.make());
            node->set_string(str, length, copy);
            stack.push_back(std::move(node));
            return true;
        }

        bool StartObject()
        {
            OwnedNode node(dom_node_allocator.make());
            node->set_object();
            stack.push_back(std::move(node));
            return true;
        }

        bool Key(const char *str, rapidjson::SizeType length, bool copy)
        {
            // Member lookup and storage use null-terminated names.
            if (std::memchr(str, '\0', length))
                return false;
            OwnedNode node(dom_node_allocator.make());
            node->set_string(str, length, copy);
            stack.push_back(std::move(node));
            return true;
        }

        bool EndObject(rapidjson::SizeType memberCount)
        {
            size_t stack_len = stack.size();
            size_t obj_pos = stack_len - memberCount * 2 - 1;
            DomNode *obj = stack[obj_pos].get();
            for (size_t i = obj_pos + 1; i < stack_len; i += 2)
            {
                if (!stack[i]->is_string())
                    return false;
                obj->add_member(stack[i]->get_string(), stack[i + 1].get());
                stack[i + 1].release();
            }

            stack.resize(obj_pos + 1);

            return true;
        }

        bool StartArray()
        {
            OwnedNode node(dom_node_allocator.make());
            node->set_array();
            stack.push_back(std::move(node));
            return true;
        }

        bool EndArray(rapidjson::SizeType elementCount)
        {
            size_t stack_len = stack.size();
            size_t arr_pos = stack_len - elementCount - 1;
            DomNode *arr = stack[arr_pos].get();
            for (size_t i = arr_pos + 1; i < stack_len; i++)
            {
                arr->push_back(stack[i].get());
                stack[i].release();
            }

            stack.resize(arr_pos + 1);

            return true;
        }

        // must free the result with
        // dom_node_allocator.delete_object(result);
        DomNode *parse(const std::string &str)
        {
            if (str.find('\0') != std::string::npos)
                throw json_parse_error("Unexpected null character in JSON");
            rapidjson::StringStream ss(str.c_str());
            return parse_stream(ss);
        }

        DomNode* parse_file(const std::string& file_path) 
        {
            struct FileCloser
            {
                void operator()(FILE *file) const
                {
                    if (file != nullptr)
                    {
                        fclose(file);
                    }
                }
            };

            std::unique_ptr<FILE, FileCloser> fp(fopen(file_path.c_str(), "rb"));
            if (!fp)
            {
                throw json_parse_error("json parse error: unable to open file " + file_path);
            }
 
            constexpr size_t buffer_sz = 65536;
            std::vector<char> read_buffer(buffer_sz);
            rapidjson::FileReadStream is(fp.get(), read_buffer.data(), buffer_sz);
            DomNode* result = parse_stream(is);
            return result;
        }

    private:
        template <typename T> DomNode* parse_stream(T& stream) 
        {
            stack.clear();
            reader.Parse(stream, *this);
            if (reader.HasParseError() || stack.empty())
            {
                std::string err_msg = "json parse error: ";
                err_msg += rapidjson::GetParseError_En(reader.GetParseErrorCode());
                err_msg += " at ";
                err_msg += std::to_string(reader.GetErrorOffset());

                stack.clear();
                throw json_parse_error(err_msg);
            }
            DomNode *result = stack[0].release();
            stack.clear();
            return result;
        }
        rapidjson::Reader reader;
        std::vector<OwnedNode> stack;
    };
}

#endif
