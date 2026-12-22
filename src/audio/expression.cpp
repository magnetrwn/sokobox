#include "expression.hpp"
#include <cctype>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>
#include <stdexcept>
#include <string_view>

namespace audio {
struct Expression::Parser {
    Expression& program;
    const std::string& source;
    int rate;
    size_t pos = 0;
    std::map<std::string, int> locals, tables;

    [[noreturn]] void error(const std::string& reason) const {
        throw std::invalid_argument("At " + std::to_string(pos + 1) + ": " + reason);
    }

    void space() {
        while (pos < source.size() && std::isspace(static_cast<unsigned char>(source[pos])))
            ++pos;
    }

    bool take(std::string_view token) {
        space();
        if (source.compare(pos, token.size(), token) != 0)
            return false;
        pos += token.size();
        return true;
    }

    void expect(std::string_view token) {
        if (!take(token))
            error("expected " + std::string(token));
    }

    std::string name() {
        space();
        size_t start = pos;
        while (std::isalpha(static_cast<unsigned char>(source[pos])) || source[pos] == '_' ||
               (pos > start && std::isdigit(static_cast<unsigned char>(source[pos]))))
            ++pos;
        return source.substr(start, pos - start);
    }

    double number() {
        space();
        char* end;
        double value = std::strtod(source.c_str() + pos, &end);
        if (end == source.c_str() + pos || !std::isfinite(value))
            error("expected a finite number");
        pos = end - source.c_str();
        return value;
    }

    int emit(Instruction instruction, double value = 0) {
        if (program.code.size() >= 512)
            error("expression too complex");
        program.code.push_back(instruction);
        program.values.push_back(value);
        return int(program.code.size()) - 1;
    }

    int character(int depth) {
        char quote = source[pos++];
        int table = int(program.arrays.size());
        auto& codes = program.arrays.emplace_back();
        while (pos < source.size() && source[pos] != quote) {
            unsigned char ch = source[pos++];
            if (ch >= 128 || ch == '\\')
                error("use plain ASCII in note strings");
            codes.push_back(ch);
        }
        if (pos == source.size()) error("unterminated note string");
        ++pos;
        expect(".");
        expect("charCodeAt");
        expect("(");
        int index = expression(depth);
        expect(")");
        return emit({Op::CharCode, index, 0, table});
    }

    int primary(int depth) {
        if (take("(")) {
            int arg = sequence(depth);
            expect(")");
            return arg;
        }
        if (take("-")) return emit({Op::Neg, expression(depth, 10)});
        if (take("+")) return expression(depth, 10);
        if (take("~")) return emit({Op::Not, expression(depth, 10)});
        if (source[pos] == '"' || source[pos] == '\'')
            return character(depth);
        auto id = name();
        if (id.empty()) return emit({Op::Number}, number());
        if (id == "rate") return emit({Op::Number}, rate);
        if (id == "PI") return emit({Op::Number}, std::acos(-1.0));
        if (locals.count(id)) return emit({Op::Load, 0, 0, locals.at(id)});
        if (tables.count(id)) {
            expect("[");
            int index = expression(depth);
            expect("]");
            return emit({Op::Lookup, index, 0, tables.at(id)});
        }
        static const std::map<std::string, Op> functions = {
            {"sin", Op::Sin}, {"cos", Op::Cos}, {"tan", Op::Tan}, {"asin", Op::Asin},
            {"acos", Op::Acos}, {"atan", Op::Atan}, {"atan2", Op::Atan2}, {"abs", Op::Abs}, {"floor", Op::Floor},
            {"pow", Op::Pow}, {"min", Op::Min}, {"max", Op::Max}};
        if (!functions.count(id))
            error("unknown name " + id);
        auto op = functions.at(id);
        expect("(");
        int a = expression(depth), b = 0;
        if (op == Op::Pow || op == Op::Min || op == Op::Max || op == Op::Atan2) {
            expect(",");
            b = expression(depth);
        }
        expect(")");
        return emit({op, a, b});
    }

    // Assignment binds below the conditional operator and associates right to left.
    int assignment(int depth) {
        size_t start = pos;
        auto id = name();
        space();
        if (id.empty() || source.compare(pos, 2, "==") == 0) {
            pos = start;
            return -1;
        }
        Op op;
        if (take("=")) op = Op::Store;
        else if (take("+=")) op = Op::Add;
        else if (take("-=")) op = Op::Sub;
        else if (take("*=")) op = Op::Mul;
        else if (take("/=")) op = Op::Div;
        else if (take("%=")) op = Op::Mod;
        else {
            pos = start;
            return -1;
        }
        if (id == "PI" || id == "rate" || tables.count(id))
            error("reserved name");
        if (op == Op::Store && take("[")) {
            if (locals.count(id)) error("name already in use");
            tables[id] = int(program.arrays.size());
            auto& table = program.arrays.emplace_back();
            do {
                table.push_back(number());
            } while (take(","));
            expect("]");
            expect(",");
            return expression(depth);
        }
        auto [it, added] = locals.emplace(id, int(program.variables.size()));
        if (added)
            program.variables.push_back(0);
        const int slot = it->second;
        int previous = op == Op::Store ? 0 : emit({Op::Load, 0, 0, slot});
        int value = expression(depth);
        if (op != Op::Store)
            value = emit({op, previous, value});
        return emit({Op::Store, value, 0, slot});
    }

    int sequence(int depth) {
        int result = expression(depth);
        while (take(","))
            result = expression(depth);
        return result;
    }

    int expression(int depth, int minimum = 0) {
        if (depth > 64) error("too deeply nested");
        if (!minimum) {
            int assigned = assignment(depth + 1);
            if (assigned >= 0)
                return assigned;
        }
        int left = primary(depth + 1);
        // Longest tokens first, using JavaScript operator precedence.
        static constexpr struct { std::string_view text; int precedence{}; Op op{}; } ops[] = {
            {"**", 10, Op::Pow}, {">>>", 7, Op::UnsignedRight}, {">>", 7, Op::Right}, {"<<", 7, Op::Left},
            {"<=", 6, Op::LessEqual}, {">=", 6, Op::GreaterEqual}, {"<", 6, Op::Less},
            {">", 6, Op::Greater}, {"==", 5, Op::Equal}, {"!=", 5, Op::Unequal},
            {"|", 2, Op::Or}, {"^", 3, Op::Xor}, {"&", 4, Op::And},
            {"+", 8, Op::Add}, {"-", 8, Op::Sub}, {"*", 9, Op::Mul},
            {"/", 9, Op::Div}, {"%", 9, Op::Mod}};
        for (;;) {
            space();
            auto op = std::find_if(std::begin(ops), std::end(ops), [&](const auto& entry) {
                return source.compare(pos, entry.text.size(), entry.text) == 0;
            });
            if (op == std::end(ops) || op->precedence < minimum)
                break;
            pos += op->text.size();
            int right = expression(depth + 1, op->precedence + (op->op != Op::Pow));
            left = emit({op->op, left, right});
        }
        if (!minimum && take("?")) {
            // Only execute the chosen branch, since either side may write state.
            int branch = emit({Op::JumpFalse, left});
            int yes = expression(depth + 1);
            expect(":");
            int skip = emit({Op::Jump});
            program.code[branch].c = int(program.code.size());
            int no = expression(depth + 1);
            left = emit({Op::Select, left, yes, no});
            program.code[skip].c = left;
        }
        return left;
    }

    int parse() {
        if (source.size() > 16384) error("track exceeds 16 KiB");
        locals.emplace("t", 0);
        int result = sequence(0);
        space();
        if (pos != source.size()) error("unexpected token");
        return result;
    }
};

Expression::Expression(const std::string& source, int rate) {
    output = Parser{*this, source, rate, 0, {}, {}}.parse();
}

namespace {
// Bitwise operations truncate and wrap to 32 bits, including negative inputs.
uint32_t bits(double x) {
    if (!std::isfinite(x)) return 0;
    if (x < -4294967296.0 || x > 4294967296.0)
        x = std::fmod(x, 4294967296.0);
    return uint32_t(int64_t(x));
}
double signed_value(uint32_t x) {
    return x > INT32_MAX ? double(x) - 4294967296.0 : double(x);
}
}

void Expression::reset() {
    std::fill(variables.begin(), variables.end(), 0.0);
}

double Expression::evaluate(uint64_t t) {
    variables[0] = double(t);
    for (size_t i = 0; i < code.size(); ++i) {
        const auto& op = code[i];
        double a = values[op.a], b = values[op.b];
        auto& out = values[i];
        switch (op.op) {
        case Op::Number: break;
        case Op::Load: out = variables[op.c]; break;
        case Op::Store: out = variables[op.c] = a; break;
        case Op::JumpFalse:
            if (!a || std::isnan(a))
                i = op.c - 1;
            break;
        case Op::Jump: i = op.c - 1; break;
        case Op::CharCode: {
            const auto& codes = arrays[op.c];
            double index = std::isnan(a) ? 0 : std::trunc(a);
            out = index >= 0 && index < codes.size() ? codes[size_t(index)] : NAN;
            break;
        }
        case Op::Lookup: {
            const auto& table = arrays[op.c];
            out = a >= 0 && a < table.size() ? table[size_t(a)] : 0;
            break;
        }
        case Op::Select: out = a && !std::isnan(a) ? b : values[op.c]; break;
        case Op::Neg: out = -a; break;
        case Op::Not: out = signed_value(~bits(a)); break;
        case Op::Sin: out = std::sin(a); break;
        case Op::Cos: out = std::cos(a); break;
        case Op::Tan: out = std::tan(a); break;
        case Op::Asin: out = std::asin(a); break;
        case Op::Acos: out = std::acos(a); break;
        case Op::Atan: out = std::atan(a); break;
        case Op::Atan2: out = std::atan2(a, b); break;
        case Op::Abs: out = std::abs(a); break;
        case Op::Floor: out = std::floor(a); break;
        case Op::Pow: out = std::pow(a, b); break;
        case Op::Min: out = std::min(a, b); break;
        case Op::Max: out = std::max(a, b); break;
        case Op::Add: out = a + b; break;
        case Op::Sub: out = a - b; break;
        case Op::Mul: out = a * b; break;
        case Op::Div: out = b ? a / b : NAN; break;
        case Op::Mod: out = b ? std::fmod(a, b) : NAN; break;
        case Op::Left: out = signed_value(bits(a) << (bits(b) & 31)); break;
        case Op::Right: out = std::floor(std::ldexp(signed_value(bits(a)), -int(bits(b) & 31))); break;
        case Op::UnsignedRight: out = bits(a) >> (bits(b) & 31); break;
        case Op::And: out = signed_value(bits(a) & bits(b)); break;
        case Op::Or: out = signed_value(bits(a) | bits(b)); break;
        case Op::Xor: out = signed_value(bits(a) ^ bits(b)); break;
        case Op::Equal: out = a == b; break;
        case Op::Unequal: out = a != b; break;
        case Op::Less: out = a < b; break;
        case Op::Greater: out = a > b; break;
        case Op::LessEqual: out = a <= b; break;
        case Op::GreaterEqual: out = a >= b; break;
        }
    }
    return values[output];
}
} // namespace audio
