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

#include "query_parser.h"

#include <charconv>
#include <cmath>
#include <set>
#include "collection.h"

using namespace std;

using namespace Spino;

QueryParser::QueryParser(const std::vector<Index> &indicies, const std::string& query_string) : indicies(indicies), query_string(query_string)
{
    instructions.reserve(10);
}

struct QueryParser::Bindings
{
    ElementIterator values;
    std::string output;
    size_t copied = 0;

    TOKEN append(const std::string &query, size_t position)
    {
        if (!values.has_next())
            throw parse_error("Missing query parameter");
        const auto &value = values.next();
        TOKEN type;
        if (value.is_string())
            type = TOK_STRING_LITERAL;
        else if (value.get_type() == DOM_NODE_TYPE_BOOL)
            type = TOK_BOOL_LITERAL;
        else if (value.is_numeric() && std::isfinite(value.get_numeric_as_double()))
            type = TOK_NUMERIC_LITERAL;
        else
            throw parse_error("Expected a string, boolean or finite number as query parameter");

        // Only the template is lexed here. A serialized value always occupies
        // one complete literal and cannot introduce another placeholder.
        output.append(query, copied, position - copied);
        output += value.stringify();
        copied = position + 1;
        return type;
    }
};

std::string Spino::bind_query(const std::string &query, const DomView &params)
{
    if (params.get_type() != DOM_NODE_TYPE_ARRAY)
        throw parse_error("Expected an array of query parameters");

    const std::vector<Index> no_indices;
    QueryParser parser(no_indices, query);
    QueryParser::Bindings bindings{params.element_begin(), {}};
    parser.bindings = &bindings;
    parser.parse_expression(false);
    parser.expect(TOK_EOF, "Unexpected text after query");
    if (bindings.values.has_next())
        throw parse_error("Unused query parameter");
    bindings.output.append(query, bindings.copied);
    return std::move(bindings.output);
}


Token QueryParser::peek()
{
    if (!has_lookahead)
    {
        lookahead = lex();
        has_lookahead = true;
    }
    return lookahead;
}

/**
 * The lexer progressively reads the input text and turns it into Tokens.
 * Each call to lex() will return a token and move along the input string.
 * When there is nothing left to read, lex() will return a token with value TOK_EOF
 */
inline Token QueryParser::lex()
{
    if (has_lookahead)
    {
        has_lookahead = false;
        return lookahead;
    }
    // while there are characters left to consume
    while (cursor != query_string.length())
    {
        // get the current character
        switch (curc())
        {
        // chew up white space
        case '\r':
        case '\n':
        case ' ':
        case '\t':
            next();
            continue;
        case '{':
            next();
            return Token(TOK_LH_BRACE, nullptr, 0);
        case '}':
            next();
            return Token(TOK_RH_BRACE, nullptr, 0);
        case '[':
            next();
            return Token(TOK_LH_BRACKET, nullptr, 0);
        case ']':
            next();
            return Token(TOK_RH_BRACKET, nullptr, 0);
        case ':':
            next();
            return Token(TOK_COLON, nullptr, 0);
        case '.':
            next();
            return Token(TOK_PERIOD, nullptr, 0);
        case ',':
            next();
            return Token(TOK_COMMA, nullptr, 0);
        case '?':
            next();
            return Token(TOK_PARAMETER);
        case '"':
            return read_string_literal();
        case '$':
        {
            next();
            const char *start = cursor_ptr();
            size_t ident = read_identifier();
            if ((ident == 2) && (strncmp(start, "eq", 2) == 0))
            {
                return Token(TOK_EQUAL, nullptr, 0);
            }
            else if ((ident == 2) && (strncmp(start, "gt", 2) == 0))
            {
                return Token(TOK_GREATER_THAN, nullptr, 0);
            }
            else if ((ident == 2) && (strncmp(start, "lt", 2) == 0))
            {
                return Token(TOK_LESS_THAN, nullptr, 0);
            }
            else if ((ident == 3) && (strncmp(start, "and", 3) == 0))
            {
                return Token(TOK_AND, nullptr, 0);
            }
            else if ((ident == 2) && (strncmp(start, "or", 2) == 0))
            {
                return Token(TOK_OR, nullptr, 0);
            }
            else if ((ident == 2) && (strncmp(start, "ne", 2) == 0))
            {
                return Token(TOK_NE, nullptr, 0);
            }
            else if ((ident == 3) && (strncmp(start, "nin", 3) == 0))
            {
                return Token(TOK_NIN, nullptr, 0);
            }
            else if ((ident == 3) && (strncmp(start, "not", 3) == 0))
            {
                return Token(TOK_NOT, nullptr, 0);
            }
            else if ((ident == 2) && (strncmp(start, "in", 2) == 0))
            {
                return Token(TOK_IN, nullptr, 0);
            }
            else if ((ident == 6) && (strncmp(start, "exists", 6) == 0))
            {
                return Token(TOK_EXISTS, nullptr, 0);
            }
            else if ((ident == 4) && (strncmp(start, "type", 4) == 0))
            {
                return Token(TOK_TYPE, nullptr, 0);
            }
            else if ((ident == 10) && (strncmp(start, "startsWith", 10) == 0))
            {
                return Token(TOK_STARTS_WITH, nullptr, 0);
            }
            else if ((ident == 5) && (strncmp(start, "regex", 5) == 0))
            {
                return Token(TOK_REGEX, nullptr, 0);
            }
            else if ((ident == 5) && (strncmp(start, "range", 5) == 0))
            {
                return Token(TOK_RANGE, nullptr, 0);
            }
            else
            {
                throw parse_error("Unknown $ operator " + string(start, ident));
            }
        }
        break;
        }
        // if the current character is alphabetic (a-z, A-Z)
        if (isalpha(static_cast<unsigned char>(curc())) || curc() == '_')
        {
            const char *start = cursor_ptr();
            // read an identifier
            size_t ident = read_identifier();
            // if its true/false then it's a boolean literal
            if (((ident == 4) && (strncmp(start, "true", 4) == 0)) ||
                ((ident == 5) && (strncmp(start, "false", 5) == 0)))
            {
                return Token(TOK_BOOL_LITERAL, start, ident);
            }
            // otherwise it's a field name

            return Token(TOK_FIELD_NAME, start, ident);
        }
        // if it's a number
        else if (isdigit(static_cast<unsigned char>(curc())) || (curc() == '-'))
        {
            // read a numeric literal
            const char *start = cursor_ptr();
            double value = read_numeric_literal();
            Token tok = Token(TOK_NUMERIC_LITERAL, start, cursor_ptr() - start);
            tok.value = value;
            return tok;
        }
        // else throw an error because dunno what this is supposed to be
        throw parse_error("Expected character " + std::string(1,curc()));
    }
    return Token(TOK_EOF, nullptr, 0);
}

// read identifier is usually for reading a field name
// like 'person.name'
size_t QueryParser::read_identifier()
{
    size_t counter = 0;
    while ((cursor < query_string.length()) &&
           (isalnum(static_cast<unsigned char>(curc())) || (curc() == '_') || (curc() == '.')))
    {
        next();
        counter++;
    }
    return counter;
}

// read_string_literal() reads a string . .
// such a "Hello world"
Token QueryParser::read_string_literal()
{
    const char *start = &cursor_ptr()[1];
    Token tok(TOK_STRING_LITERAL);
    tok.raw = start;

    size_t count = 0;
    next();
    while (cursor < query_string.length())
    {
        if (static_cast<unsigned char>(curc()) < 0x20)
            throw parse_error("Unescaped control character in query string");
        // parse escape sequences
        if( curc() == '\\' )
        {
            next();
            switch( curc() )
            {
            case '"':
            case '\\':
            case '/':
                break;
            case 'b':
                break;
            case 'f':
                break;
            case 'n':
                break;
            case 'r':
                break;
            case 't':
                break;
            case 'u':
                break;
            default:
                throw parse_error("Invalid escape sequence");
            }
            count++;
            tok.string_needs_unescape = true;
        }
        else if (curc() == '"')
        {
            next();
            tok.len = count;
            return tok;
        }
        next();

        count++;
    }
    throw parse_error("Unexpected end of query");
}

// Preserve large integer literals for both index bounds and predicate evaluation.
// Synthetic instruction counts and fractional literals remain doubles.
void Token::set_number(DomNode &out) const
{
    if (raw && std::abs(value) >= 0x1p53)
    {
        const auto *end = raw + len;
        bool negative = *raw == '-';
        uint64_t magnitude;
        auto result = std::from_chars(raw + negative, end, magnitude);
        if (result.ptr == end)
        {
            if (result.ec != std::errc() || (negative && magnitude > (uint64_t{1} << 63)))
                throw parse_error("Integer literal out of range");
            if (negative)
                out.set_int(-static_cast<int64_t>(magnitude - 1) - 1);
            else
                out.set_uint(magnitude);
            return;
        }
    }
    out.set_double(value);
}

double QueryParser::read_numeric_literal()
{
    // Query numbers use a dot for decimals and a comma between operands,
    // regardless of the locale of the application reading the journal.
    double result;
    auto parsed = std::from_chars(cursor_ptr(), query_string.data() + query_string.size(), result);
    if (parsed.ec != std::errc() || !std::isfinite(result))
        throw parse_error("Invalid numeric literal");
    cursor = parsed.ptr - query_string.data();
    return result;
}

Token QueryParser::expect(TOKEN type, const char* message)
{
    auto token = lex();
    if (token.token != type)
        throw parse_error(message);
    return token;
}

// Select candidates only. The executor still needs every predicate, including
// indexed comparisons, to evaluate the enclosing logical expression.
void QueryParser::select_index(const Token& field, size_t operand)
{
    auto op = instructions.back().token;
    if (op != TOK_EQUAL && op != TOK_GREATER_THAN && op != TOK_LESS_THAN && op != TOK_RANGE)
        return;

    std::string name(field.raw, field.len);
    if (field.string_needs_unescape)
        name = unescape(name);
    for (const auto& idx : indicies)
    {
        if (idx.field_name != name)
            continue;

        const auto& literal = instructions[operand];
        DomNode value;
        if (literal.token == TOK_STRING_LITERAL)
        {
            std::string text(literal.raw, literal.len);
            if (literal.string_needs_unescape)
                text = unescape(text);
            value.set_string(text.c_str(), text.size(), true);
        }
        else if (literal.token == TOK_BOOL_LITERAL)
            value.set_bool(literal.raw[0] == 't');
        else
            literal.set_number(value);

        if (op == TOK_EQUAL)
            range = idx.index.equal_range(value);
        else if (op == TOK_GREATER_THAN)
            range = {idx.index.upper_bound(value), idx.index.end()};
        else if (op == TOK_LESS_THAN)
            range = {idx.index.begin(), idx.index.lower_bound(value)};
        else
        {
            DomNode upper;
            instructions[operand + 1].set_number(upper);
            range.first = idx.index.lower_bound(value);
            range.second = upper < value ? range.first : idx.index.upper_bound(upper);
        }
        selected = &idx;
        return;
    }
}

std::vector<Token>* QueryParser::parse_query(IndexIteratorRange &_range)
{
    cursor = 0;
    has_lookahead = false;
    instructions.clear();
    selected = nullptr;
    parse_expression(true);
    expect(TOK_EOF, "Unexpected text after query");
    // A top-level empty query needs no per-document evaluation.
    if (instructions.size() == 1 && instructions.front().token == TOK_BOOL_LITERAL)
        instructions.clear();
    if (selected)
        _range = range;
    else
        _range = {indicies[0].index.begin(), indicies[0].index.end()};
    return &instructions;
}

void QueryParser::parse_expression(bool allow_index)
{
    expect(TOK_LH_BRACE, "Missing opening brace");
    auto tok = lex();
    if (tok.token == TOK_RH_BRACE)
    {
        instructions.emplace_back(TOK_BOOL_LITERAL, "true", 4);
        return;
    }
    expect(TOK_COLON, "Expected a colon after field or logical operator");
    if (tok.token == TOK_FIELD_NAME || tok.token == TOK_STRING_LITERAL)
    {
        if (tok.string_needs_unescape && unescape(std::string(tok.raw, tok.len)).find('\0') != std::string::npos)
            throw parse_error("Unexpected null character in field name");
        tok.token = TOK_FIELD_NAME;
        instructions.push_back(tok);
        size_t operand = instructions.size();
        parse_operator_expression();
        if (allow_index && !selected)
            select_index(tok, operand);
    }
    else if (tok.token == TOK_AND || tok.token == TOK_OR)
    {
        expect(TOK_LH_BRACKET, "Expected list after logical operator");
        // Each logical branch either determines the result and skips to
        // the end of this group, or discards its result and continues.
        std::vector<size_t> branches;
        for (;;)
        {
            parse_expression(allow_index && tok.token == TOK_AND);
            const auto delimiter = lex();
            if (delimiter.token == TOK_RH_BRACKET)
                break;
            if (delimiter.token != TOK_COMMA)
                throw parse_error("Missing end of expression list");
            branches.push_back(instructions.size());
            instructions.push_back(tok);
        }
        for (auto branch : branches)
            instructions[branch].jump = instructions.size();
    }
    else if (tok.token == TOK_NOT)
    {
        parse_expression(false);
        instructions.push_back(tok);
    }
    else
        throw parse_error("Unexpected token");
    expect(TOK_RH_BRACE, "Missing closing brace");
}

void QueryParser::parse_operator_expression()
{
    if (peek().token != TOK_LH_BRACE)
    {
        parse_literal();
        instructions.emplace_back(TOK_EQUAL);
        return;
    }
    lex();
    auto op = lex();
    expect(TOK_COLON, "Expected colon after operator");
    switch (op.token)
    {
    case TOK_EQUAL:
    case TOK_NE:
    case TOK_GREATER_THAN:
    case TOK_LESS_THAN:
        parse_literal();
        break;
    case TOK_STARTS_WITH:
        parse_literal(TOK_STRING_LITERAL);
        break;
    case TOK_RANGE:
        expect(TOK_LH_BRACKET, "Expected range");
        parse_literal(TOK_NUMERIC_LITERAL);
        expect(TOK_COMMA, "Expected comma after lower bound");
        parse_literal(TOK_NUMERIC_LITERAL);
        expect(TOK_RH_BRACKET, "Missing end of range");
        break;
    case TOK_REGEX:
    {
        auto pattern = expect(TOK_STRING_LITERAL, "Expected string as regex parameter");
        std::string raw(pattern.raw, pattern.len);
        try
        {
            if (raw.rfind("(?i)", 0) == 0)
                op.regex = make_shared<std::regex>(raw.substr(4), std::regex_constants::icase);
            else
                op.regex = make_shared<std::regex>(raw);
        }
        catch (const std::regex_error &err)
        {
            throw parse_error(std::string("Invalid regex: ") + err.what());
        }
        break;
    }
    case TOK_IN:
    case TOK_NIN:
    {
        size_t start = instructions.size();
        parse_literal_list();
        Token count(TOK_NUMERIC_LITERAL);
        count.value = instructions.size() - start;
        instructions.push_back(count);
        break;
    }
    case TOK_EXISTS:
        parse_literal(TOK_BOOL_LITERAL);
        break;
    case TOK_TYPE:
    {
        auto type = expect(TOK_FIELD_NAME, "Expected type name after $type");
        static const std::set<std::string> names = {"number","string","bool","array","object","null"};
        if (!names.count(std::string(type.raw, type.len)))
            throw parse_error("Invalid type name");
        type.token = TOK_STRING_LITERAL;
        instructions.push_back(type);
        break;
    }
    default:
        throw parse_error("Expected a $ operator");
    }
    expect(TOK_RH_BRACE, "Missing closing brace after operator");
    instructions.push_back(op);
}

/**
 * Parses a literal value such as a string, number or true/false
 */
void QueryParser::parse_literal(std::optional<TOKEN> required)
{
    auto tok = lex();
    if (tok.token == TOK_PARAMETER && bindings)
        tok.token = bindings->append(query_string, cursor - 1);
    if (required && tok.token != *required)
        throw parse_error(std::string("Expected a literal of type ") + token_to_string(*required));
    switch (tok.token)
    {
    case TOK_STRING_LITERAL:
    case TOK_NUMERIC_LITERAL:
    case TOK_BOOL_LITERAL:
        instructions.push_back(tok);
        break;
    default:
        throw parse_error("Expected either a comparison operator or a literal value");
    }
}

/**
 * A literal list has the form
 * [ <literal1>, <literal2>,...<literal_N> ]
 */
void QueryParser::parse_literal_list()
{
    expect(TOK_LH_BRACKET, "Expected lh bracket");
    Token tok(TOK_COMMA);

    do
    {
        parse_literal();

        tok = lex();
        if ((tok.token != TOK_RH_BRACKET) && (tok.token != TOK_COMMA))
        {
            throw parse_error("Unexpected token in literal list");
        }
    } while (tok.token != TOK_RH_BRACKET);
}

/**
 * A field name has the form
 * "field_name"
 * or
 * "field_name"."subfield_name"."subsubfield_name"
 */
/*
void QueryParser::parse_field_name() 
{

}
*/
