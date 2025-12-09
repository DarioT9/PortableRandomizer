#include "structs.h"
#include "constraints.h"
#include <iostream>
#include <sstream>
#include <cmath>

// VARIABLE VALUE IMPLEMENTATIONS

int VariableValue::asIntegerOr(int defaultVal) const {
    if (!hasValue()) return defaultVal;
    if (auto* ptr = std::get_if<int>(&*value)) return *ptr;
    if (auto* ptr = std::get_if<bool>(&*value)) return *ptr ? 1 : 0;
    if (auto* ptr = std::get_if<double>(&*value)) return static_cast<int>(*ptr);
    return defaultVal;
}

bool VariableValue::asBooleanOr(bool defaultVal) const {
    if (!hasValue()) return defaultVal;
    if (auto* ptr = std::get_if<bool>(&*value)) return *ptr;
    if (auto* ptr = std::get_if<int>(&*value)) return *ptr != 0;
    if (auto* ptr = std::get_if<double>(&*value)) return *ptr != 0.0;
    return defaultVal;
}

double VariableValue::asFloatOr(double defaultVal) const {
    if (!hasValue()) return defaultVal;
    if (auto* ptr = std::get_if<double>(&*value)) return *ptr;
    if (auto* ptr = std::get_if<int>(&*value)) return static_cast<double>(*ptr);
    if (auto* ptr = std::get_if<bool>(&*value)) return *ptr ? 1.0 : 0.0;
    return defaultVal;
}

VariableValue VariableValue::toInteger() const {
    if (!hasValue()) return VariableValue();
    return VariableValue(asIntegerOr());
}

VariableValue VariableValue::toBoolean() const {
    if (!hasValue()) return VariableValue();
    return VariableValue(asBooleanOr());
}

VariableValue VariableValue::toFloat() const {
    if (!hasValue()) return VariableValue();
    return VariableValue(asFloatOr());
}

std::string VariableValue::toString() const {
    if (!hasValue()) return "invalid";

    const auto& var = *value;
    
    if (std::holds_alternative<int>(var)) {
        return std::to_string(std::get<int>(var));
        // Hex representation (optional)
        std::stringstream ss;
        ss << "0x" << std::hex << std::uppercase << std::get<int>(var);
        return ss.str();
    } else if (std::holds_alternative<bool>(var)) {
        return std::get<bool>(var) ? "true" : "false";
    } else if (std::holds_alternative<double>(var)) {
        return std::to_string(std::get<double>(var));
    }

    return "unknown";
}

bool VariableValue::operator==(const VariableValue& other) const {
    if (!hasValue() || !other.hasValue()) {
        return (!hasValue() && !other.hasValue());
    }

    const auto& v1 = *value;
    const auto& v2 = *other.value;

    if (v1.index() == v2.index()) {     // Same type
        if (std::holds_alternative<int>(v1)) {
            return std::get<int>(v1) == std::get<int>(v2);
        } else if (std::holds_alternative<bool>(v1)) {
            return std::get<bool>(v1) == std::get<bool>(v2);
        } else if (std::holds_alternative<double>(v1)) {
            return std::abs(std::get<double>(v1) - std::get<double>(v2)) < EPS;
        }
        return false;
    }

    if ((isInteger() || isFloat()) && (other.isInteger() || other.isFloat())) {
        return std::abs(asFloatOr() - other.asFloatOr()) < EPS;
    }
    
    if ((isBoolean() && (other.isInteger() || other.isFloat())) ||
        ((isInteger() || isFloat()) && other.isBoolean())) {
        return asBooleanOr() == other.asBooleanOr();
    }
    
    return false;
}

VariableValue VariableValue::operator+(const VariableValue& other) const {
    if (!hasValue() || !other.hasValue()) return VariableValue();

    if (isFloat() || other.isFloat()) {
        return VariableValue(asFloatOr() + other.asFloatOr());
    }
    if (isInteger() && other.isInteger()) {
        return VariableValue(asInteger() + other.asInteger());
    }
    return VariableValue(asIntegerOr() + other.asIntegerOr());
}

VariableValue VariableValue::operator-(const VariableValue& other) const {
    if (!hasValue() || !other.hasValue()) return VariableValue();

    if (isFloat() || other.isFloat()) {
        return VariableValue(asFloatOr() - other.asFloatOr());
    }
    if (isInteger() && other.isInteger()) {
        return VariableValue(asInteger() - other.asInteger());
    }
    return VariableValue(asIntegerOr() - other.asIntegerOr());
}

VariableValue VariableValue::operator*(const VariableValue& other) const {
    if (!hasValue() || !other.hasValue()) return VariableValue();
    
    if (isFloat() || other.isFloat()) {
        return VariableValue(asFloatOr() * other.asFloatOr());
    }
    if (isInteger() && other.isInteger()) {
        return VariableValue(asInteger() * other.asInteger());
    }
    return VariableValue(asIntegerOr() * other.asIntegerOr());
}

VariableValue VariableValue::operator/(const VariableValue& other) const {
    if (!hasValue() || !other.hasValue()) return VariableValue();

    if (isFloat() || other.isFloat()) {
        double divisor = other.asFloatOr();
        if (std::abs(divisor) < DIVISION_TOLERANCE) {
            return VariableValue(); // Division by zero
        }
        return VariableValue(asFloatOr() / divisor);
    }

    int divisor = other.asIntegerOr();
    if (divisor == 0) {
        return VariableValue(); // Division by zero
    }
    return VariableValue(asIntegerOr() / divisor);
}

VariableValue VariableValue::operator%(const VariableValue& other) const {
    if (!hasValue() || !other.hasValue()) return VariableValue();
    
    int divisor = other.asIntegerOr();
    if (divisor == 0) {
        return VariableValue();
    }
    return VariableValue(asIntegerOr() % divisor);
}

bool VariableValue::operator<(const VariableValue& other) const {
    if (!hasValue() || !other.hasValue()) return false;
    
    if (isFloat() || other.isFloat()) {
        return asFloatOr() < other.asFloatOr();
    }
    return asIntegerOr() < other.asIntegerOr();
}

bool VariableValue::operator>(const VariableValue& other) const {
    if (!hasValue() || !other.hasValue()) return false;
   
    if (isFloat() || other.isFloat()) {
        return asFloatOr() > other.asFloatOr();
    }
    return asIntegerOr() > other.asIntegerOr();
}

bool VariableValue::operator<=(const VariableValue& other) const {
    return *this < other || *this == other;
}

bool VariableValue::operator>=(const VariableValue& other) const {
    return *this > other || *this == other;
}

VariableValue VariableValue::operator&&(const VariableValue& other) const {
    if (!hasValue() || !other.hasValue()) return VariableValue();
    return VariableValue(asBooleanOr() && other.asBooleanOr());
}

VariableValue VariableValue::operator||(const VariableValue& other) const {
    if (!hasValue() || !other.hasValue()) return VariableValue();
    return VariableValue(asBooleanOr() || other.asBooleanOr());
}

VariableValue VariableValue::operator!() const {
    if (!hasValue()) return VariableValue();
    return VariableValue(!asBooleanOr());
}

// RANDOMIZATION RESULT IMPLEMENTATIONS

void RandomizationResult::print() const {
    std::cout << "Randomization " << (success ? "SUCCESS" : "FAILED") << std::endl;
    if (!success) {
        std::cout << "Error: " << error << std::endl;
    } else {
        std::cout << "Values:" << std::endl;
        for (const auto& [name, value] : values) {
            if (value.hasValue()) {
                std::cout << "  " << name << " = " << value.toString() << std::endl;
            } else {
                std::cout << "  " << name << " = [INVALID/UNSET]" << std::endl;
            }
        }
    }
}

// BINARY OPERATION IMPLEMENTATIONS

std::string BinaryOperation::toString() const {
    std::string left_str = left->toString();
    std::string right_str = right->toString();
    
    if (needsParentheses(left.get(), true)) {
        left_str = "(" + left_str + ")";
    }
    if (needsParentheses(right.get(), false)) {
        right_str = "(" + right_str + ")";
    }
    
    return left_str + " " + opr + " " + right_str;
}

VariableValue BinaryOperation::evaluate(const std::map<std::string, VariableValue>& context) const {
    if (!canEvaluate()) return VariableValue();
    
    auto leftVal = left->evaluate(context);
    auto rightVal = right->evaluate(context);

    if (!leftVal.hasValue() || !rightVal.hasValue()) {
        return VariableValue();
    }
    
    if (opr == "Add") return leftVal + rightVal;
    if (opr == "Subtract") return leftVal - rightVal;
    if (opr == "Multiply") return leftVal * rightVal;
    if (opr == "Divide") return leftVal / rightVal;
    if (opr == "Mod") return leftVal % rightVal;
    if (opr == "Equality") return VariableValue(leftVal == rightVal);
    if (opr == "Inequality") return VariableValue(leftVal != rightVal);
    if (opr == "LessThan") return VariableValue(leftVal < rightVal);
    if (opr == "GreaterThan") return VariableValue(leftVal > rightVal);
    if (opr == "LessThanOrEqual") return VariableValue(leftVal <= rightVal);
    if (opr == "GreaterThanOrEqual") return VariableValue(leftVal >= rightVal);
    if (opr == "LogicalAnd") return leftVal && rightVal;
    if (opr == "LogicalOr") return leftVal || rightVal;

    if (opr == "BitwiseAnd") return VariableValue(leftVal.asIntegerOr() & rightVal.asIntegerOr());
    if (opr == "BitwiseOr") return VariableValue(leftVal.asIntegerOr() | rightVal.asIntegerOr());
    if (opr == "BitwiseXor") return VariableValue(leftVal.asIntegerOr() ^ rightVal.asIntegerOr());
    if (opr == "LogicalShiftLeft") return VariableValue(leftVal.asIntegerOr() << rightVal.asIntegerOr());
    if (opr == "LogicalShiftRight") return VariableValue(leftVal.asIntegerOr() >> rightVal.asIntegerOr());

    return VariableValue();
}

bool BinaryOperation::needsParentheses(const ExpressionValue* expr, bool isLeft) const {
    const BinaryOperation* binOp = dynamic_cast<const BinaryOperation*>(expr);
    if (!binOp) return false;
    
    int myPrecedence = getOperatorPrecedence(opr);
    int childPrecedence = getOperatorPrecedence(binOp->getOperator());
    
    if (childPrecedence < myPrecedence) return true;
    
    if (childPrecedence == myPrecedence && !isLeft && !isLeftAssociative(opr)) {
        return true;
    }
    
    return false;
}

int BinaryOperation::getOperatorPrecedence(const std::string& op) const {
    if (op == "LogicalOr") return 1;
    if (op == "LogicalAnd") return 2;
    if (op == "BinaryOr") return 3;
    if (op == "BinaryXor") return 4;
    if (op == "BinaryAnd") return 5;
    if (op == "Equality" || op == "Inequality") return 6;
    if (op == "LessThan" || op == "GreaterThan" || op == "LessThanEqual" || op == "GreaterThanEqual") return 7;
    if (op == "LogicalShiftLeft" || op == "LogicalShiftRight") return 8;
    if (op == "Add" || op == "Subtract") return 9;
    if (op == "Multiply" || op == "Divide" || op == "Mod") return 10;
    return 0;
}

bool BinaryOperation::isLeftAssociative(const std::string& op) const {
    return true;
}

// UNARY OPERATION IMPLEMENTATIONS

std::string UnaryOperation::toString() const {
    std::string operand_str = operand->toString();
    
    if (dynamic_cast<const BinaryOperation*>(operand.get())) {
        operand_str = "(" + operand_str + ")";
    }
    
    if (opr == "Add" || opr == "Subtract" || opr == "LogicalNot" || opr == "BitwiseNot") {
        return opr + operand_str;
    } else {
        return opr + " " + operand_str;
    }
}

VariableValue UnaryOperation::evaluate(const std::map<std::string, VariableValue>& context) const {
    if (!canEvaluate()) return VariableValue();
    
    auto operandVal = operand->evaluate(context);
    
    if (!operandVal.hasValue()) {
        return VariableValue();
    }
    
    if (opr == "Minus") {
        if (operandVal.isFloat()) {
            return VariableValue(-operandVal.asFloat());
        } else {
            return VariableValue(-operandVal.asIntegerOr());
        }
    }
    if (opr == "Plus") {
        return operandVal;
    }
    if (opr == "LogicalNot") {
        return !operandVal;
    }
    if (opr == "BitwiseNot") {
        return VariableValue(~operandVal.asIntegerOr());
    }
    
    return VariableValue();
}

// VARIABLE INFO IMPLEMENTATIONS

Variable::Variable(const Variable& other) 
    : name(other.name), className(other.className), typeName(other.typeName),
      addr(other.addr), variableType(other.variableType), intRange(other.intRange),
      floatRange(other.floatRange), randMode(other.randMode), 
      lifetime(other.lifetime), visibility(other.visibility) {
    if (other.initializer) {
        initializer = other.initializer->clone();
    }
}

Variable& Variable::operator=(const Variable& other) {
    if (this != &other) {
        name = other.name;
        className = other.className;
        typeName = other.typeName;
        addr = other.addr;
        variableType = other.variableType;
        intRange = other.intRange;
        floatRange = other.floatRange;
        randMode = other.randMode;
        lifetime = other.lifetime;
        visibility = other.visibility;
        
        initializer.reset();
        if (other.initializer) {
            initializer = other.initializer->clone();
        }
    }
    return *this;
}

// UTILITY FUNCTION IMPLEMENTATIONS

std::unique_ptr<ExpressionValue> makeIntegerValue(int value) {
    return std::make_unique<IntegerValue>(value);
}

std::unique_ptr<ExpressionValue> makeBooleanValue(bool value) {
    return std::make_unique<BooleanValue>(value);
}

std::unique_ptr<ExpressionValue> makeFloatValue(double value) {
    return std::make_unique<FloatValue>(value);
}

std::unique_ptr<ExpressionValue> makeVariableReference(const std::string& name, uint64_t addr) {
    return std::make_unique<VariableReference>(name, addr);
}

std::unique_ptr<ExpressionValue> makeValueRange(std::unique_ptr<ExpressionValue> left, 
                                                 std::unique_ptr<ExpressionValue> right) {
    return std::make_unique<ValueRange>(std::move(left), std::move(right));
}

std::unique_ptr<ExpressionValue> makeBinaryOperation(const std::string& op,
                                                     std::unique_ptr<ExpressionValue> left,
                                                     std::unique_ptr<ExpressionValue> right) {
    return std::make_unique<BinaryOperation>(op, std::move(left), std::move(right));
}

std::unique_ptr<ExpressionValue> makeUnaryOperation(const std::string& op,
                                                    std::unique_ptr<ExpressionValue> operand) {
    return std::make_unique<UnaryOperation>(op, std::move(operand));
}