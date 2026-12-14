//  Copyright 2022 Sam Cowen <samuel.cowen@camelsoftware.com>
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

#include "query_executor.h"

namespace Spino
{
    QueryExecutor::QueryExecutor()
    {
        missing.set_invalid();
    }

    void QueryExecutor::set_instructions(const std::vector<Token>* tokens)
    {
        // Own the operands so the parser and its query string can go away.
        if (program.size() != tokens->size())
            program = std::vector<Instruction>(tokens->size());
        stack.reserve(tokens->size());
        for (size_t i = 0; i < tokens->size(); ++i)
        {
            const auto &token = (*tokens)[i];
            auto &step = program[i];
            step.op = token.token;
            step.jump = token.jump;
            step.regex = token.regex;
            switch (step.op)
            {
            case TOK_STRING_LITERAL:
            case TOK_FIELD_NAME:
                if (token.string_needs_unescape)
                {
                    auto text = unescape(std::string(token.raw, token.len));
                    step.value.set_string(text.c_str(), text.size(), true);
                }
                else
                    step.value.set_string(token.len ? token.raw : "", token.len, true);
                break;
            case TOK_NUMERIC_LITERAL:
                token.set_number(step.value);
                break;
            case TOK_BOOL_LITERAL:
                step.value.set_bool(token.raw[0] == 't');
                break;
            default:
                break;
            }
        }
    }

    static bool type_matches(const DomView &value, const char *type)
    {
        if (strcmp(type, "number") == 0)
            return value.is_numeric() && value.get_type() != DOM_NODE_TYPE_BOOL;
        if (strcmp(type, "string") == 0)
            return value.is_string();
        return strcmp(type, dom_node_type_to_string(value.get_type())) == 0;
    }

    bool QueryExecutor::execute_query(DomNode *document)
    {
        if (program.empty())
            return true;

        // Direct field equality is the most common single predicate.
        if (program.size() == 3 && program[0].op == TOK_FIELD_NAME && program[2].op == TOK_EQUAL)
        {
            const auto *field = document->find_member(program[0].value.get_string());
            return field && *field == program[1].value;
        }

        // During evaluation every operand is a borrowed view. No field, even
        // a nested object or array, needs a deep copy just to test a predicate.
        stack.clear();
        auto pop = [&]() {
            const auto *value = stack.back();
            stack.pop_back();
            return value;
        };
        auto push = [&](bool result) { stack.push_back(result ? &yes : &no); };

        for (size_t pc = 0; pc < program.size();)
        {
            const auto &step = program[pc++];
            switch (step.op)
            {
            case TOK_FIELD_NAME:
            {
                const auto *value = document->find_member(step.value.get_string());
                stack.push_back(value ? value : &missing);
                break;
            }
            case TOK_STRING_LITERAL:
            case TOK_NUMERIC_LITERAL:
            case TOK_BOOL_LITERAL:
                stack.push_back(&step.value);
                break;
            case TOK_EQUAL:
            case TOK_NE:
            {
                const auto *rhs = pop();
                push((*pop() == *rhs) == (step.op == TOK_EQUAL));
                break;
            }
            case TOK_RANGE:
            {
                const auto *upper = pop();
                const auto *lower = pop();
                const auto *value = pop();
                push(*value >= *lower && *value <= *upper);
                break;
            }
            case TOK_GREATER_THAN:
            case TOK_LESS_THAN:
            {
                const auto *rhs = pop();
                const auto *lhs = pop();
                push(step.op == TOK_GREATER_THAN ? *lhs > *rhs : *lhs < *rhs);
                break;
            }
            case TOK_EXISTS:
            {
                const bool expected = pop()->get_bool();
                push((pop()->get_type() != DOM_NODE_TYPE_INVALID) == expected);
                break;
            }
            case TOK_AND:
            case TOK_OR:
                if (!step.jump)
                {
                    // Callers can also provide the original counted postfix
                    // instructions directly, without parser-generated jumps.
                    const size_t count = static_cast<size_t>(pop()->get_double());
                    const size_t first = stack.size() - count;
                    bool result = step.op == TOK_AND;
                    for (size_t i = first; i < stack.size(); ++i)
                    {
                        if (stack[i]->get_bool() != result)
                        {
                            result = !result;
                            break;
                        }
                    }
                    stack.resize(first);
                    push(result);
                }
                else if (stack.back()->get_bool() == (step.op == TOK_OR))
                    pc = step.jump;
                else
                    stack.pop_back();
                break;
            case TOK_TYPE:
            {
                const auto *type = pop()->get_string();
                push(type_matches(*pop(), type));
                break;
            }
            case TOK_STARTS_WITH:
            {
                const auto *prefix = pop();
                const auto *value = pop();
                const auto length = prefix->get_string_length();
                push(value->is_string() && value->get_string_length() >= length &&
                     memcmp(value->get_string(), prefix->get_string(), length) == 0);
                break;
            }
            case TOK_IN:
            case TOK_NIN:
            {
                const auto count = static_cast<size_t>(pop()->get_double());
                const auto field = stack.size() - count - 1;
                bool found = false;
                for (size_t i = field + 1; i < stack.size(); ++i)
                {
                    if (*stack[field] == *stack[i])
                    {
                        found = true;
                        break;
                    }
                }
                stack.resize(field);
                push(found == (step.op == TOK_IN));
                break;
            }
            case TOK_NOT:
                push(!pop()->get_bool());
                break;
            case TOK_REGEX:
            {
                const auto *value = pop();
                push(value->is_string() && std::regex_match(value->get_string(),
                     value->get_string() + value->get_string_length(), *step.regex));
                break;
            }
            default:
                break;
            }
        }
        return stack.back()->get_bool();
    }
}
