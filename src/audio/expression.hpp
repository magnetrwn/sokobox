#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace audio {
// Each instruction writes one register. Variable slots persist between samples.
class Expression {
    enum class Op {
        Number, Load, Store, Lookup, CharCode, JumpFalse, Jump, Select, Neg, Not,
        Sin, Cos, Tan, Asin, Acos, Atan, Atan2, Abs, Floor, Pow, Min, Max,
        Add, Sub, Mul, Div, Mod, Left, Right, UnsignedRight, And, Or, Xor,
        Equal, Unequal, Less, Greater, LessEqual, GreaterEqual
    };
    struct Instruction {
        Op op{};
        int a{}, b{}, c{};
    };
    struct Parser;
    std::vector<Instruction> code;
    std::vector<double> values;
    std::vector<double> variables{0.0}; // slot zero holds the current sample index
    std::vector<std::vector<double>> arrays;
    int output{};

  public:
    Expression(const std::string& source, int rate);
    void reset();
    double evaluate(uint64_t t);
};
} // namespace audio
