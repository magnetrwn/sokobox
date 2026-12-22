#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace audio {
// Each instruction writes one register. Local names reuse their defining register.
class Expression {
    enum class Op {
        Number, Time, Lookup, Select, Neg, Not, Sin, Cos, Abs, Floor, Pow, Min, Max,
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
    std::vector<std::vector<double>> arrays;
    int output{};

  public:
    Expression(const std::string& source, int rate);
    double evaluate(uint64_t t);
};
} // namespace audio
