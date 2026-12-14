// The bytecode of a game file's conditions, values and action lines, which the compiler writes and
// the evaluator runs. Each operation stands in one byte, followed by its operands: a slot, a field
// or a state as 2 bytes, a list's size as 1 byte, a constant as 8 bytes, low byte first.
#pragma once
#include <stddef.h>
#include <stdint.h>

/// The bytes of a slot, a field or a state in the bytecode.
constexpr size_t EXPRESSION_U16_BYTES = 2;
/// The bytes of a constant in the bytecode.
constexpr size_t EXPRESSION_I64_BYTES = 8;

/// The operations of the bytecode.
enum class ExpressionOp : uint8_t {
    END,
    CONSTANT,   // 8-byte value; pushes it
    VARIABLE,   // slot; pushes the variable
    ITEM,       // slot, size; pops an index, pushes the list's entry
    FIELD,      // field; pushes the event's field
    STATE,      // state; pushes the state
    SUM,        // slot, size; pushes the sum of the list
    COUNT,      // slot, size; pushes how many entries are not 0
    FIND,       // slot, size; pops a value, pushes the index of its first entry or -1
    NEGATE,     // pops one value, pushes the result
    NOT,
    ABS,
    ADD,   // pops two values, pushes the result
    SUBTRACT,
    MULTIPLY,
    DIVIDE,
    REMAINDER,
    EQUAL,
    UNEQUAL,
    LESS,
    LESS_OR_EQUAL,
    GREATER,
    GREATER_OR_EQUAL,
    AND,
    OR,
    MIN,
    MAX,
    RANDOM,     // pops the highest and the lowest value, pushes a draw between them
    SET,        // slot; pops a value into the variable
    INCREASE,   // slot; pops a value and adds it, times the multiplier
    DECREASE,   // slot; pops a value and subtracts it
    SET_ITEM,   // slot, size; pops a value and an index into the list's entry
    INCREASE_ITEM,
    DECREASE_ITEM,
    COMMAND,   // id, count; pops the arguments and runs the command
};
