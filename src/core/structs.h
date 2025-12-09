#ifndef STRUCTS_H
#define STRUCTS_H

#include <string>
#include <vector>
#include <map>
#include <variant>
#include <optional>
#include <memory>
#include <climits>
#include <limits> 

const int GECODE_MAX_INT = INT_MAX - 1;         //  2147483647  =  2³¹ - 2
const int GECODE_MIN_INT = -GECODE_MAX_INT;     // -2147483648  = -2³¹ - 2
const double EPS = std::numeric_limits<double>::epsilon();
const double DIVISION_TOLERANCE = 1e-9;
const bool randomizeAllReal = true;

// Forward declarations
namespace slang::ast {
    enum class Visibility;
    enum class RandMode;
}

// Enum for variable types
enum class VariableType {
    INTEGER,
    BOOLEAN,
    FLOAT
};

// Optional-variant structure to hold different value types
struct VariableValue {
    std::optional<std::variant<int, bool, double>> value;
    
    // Constructors
    VariableValue() : value(std::nullopt) {}
    VariableValue(int val) : value(val) {}
    VariableValue(bool val) : value(val) {}
    VariableValue(double val) : value(val) {}

    // Validity check
    bool hasValue() const { return value.has_value(); }
    
    // Type queries
    VariableType getType() const {
        if (!hasValue()) return VariableType::INTEGER;
        if (std::holds_alternative<int>(*value)) return VariableType::INTEGER;
        if (std::holds_alternative<bool>(*value)) return VariableType::BOOLEAN;
        if (std::holds_alternative<double>(*value)) return VariableType::FLOAT;
        return VariableType::INTEGER;
    }
    
    bool isInteger() const { return hasValue() && std::holds_alternative<int>(*value); }
    bool isBoolean() const { return hasValue() && std::holds_alternative<bool>(*value); }
    bool isFloat() const { return hasValue() && std::holds_alternative<double>(*value); }
    
    // Value getters (unsafe - throws if invalid or wrong type)
    int asInteger() const { return std::get<int>(*value); }
    bool asBoolean() const { return std::get<bool>(*value); }
    double asFloat() const { return std::get<double>(*value); }
    
    // Safe getters with defaults
    int asIntegerOr(int defaultVal = 0) const;
    bool asBooleanOr(bool defaultVal = false) const;
    double asFloatOr(double defaultVal = 0.0) const;
    
    // Conversion methods
    VariableValue toInteger() const;
    VariableValue toBoolean() const;
    VariableValue toFloat() const;
    
    // Utility methods
    std::string toString() const;
    bool operator==(const VariableValue& other) const;
    bool operator!=(const VariableValue& other) const { return !(*this == other); }
    
    // Arithmetic operators
    VariableValue operator+(const VariableValue& other) const;
    VariableValue operator-(const VariableValue& other) const;
    VariableValue operator*(const VariableValue& other) const;
    VariableValue operator/(const VariableValue& other) const;
    VariableValue operator%(const VariableValue& other) const;
    
    // Comparison operators  
    bool operator<(const VariableValue& other) const;
    bool operator>(const VariableValue& other) const;
    bool operator<=(const VariableValue& other) const;
    bool operator>=(const VariableValue& other) const;
    
    // Logical operators
    VariableValue operator&&(const VariableValue& other) const;
    VariableValue operator||(const VariableValue& other) const;
    VariableValue operator!() const;
};

// Struct to hold the result of randomization
struct RandomizationResult {
    bool success = false;
    std::string error;
    std::map<std::string, VariableValue> values;
    std::map<std::string, VariableValue*> array_sizes;
    
    void print() const;
};

// EXPRESSION VALUE HIERARCHY

// Abstract base class for all expression values
class ExpressionValue {
    public:
        virtual ~ExpressionValue() = default;
        virtual std::unique_ptr<ExpressionValue> clone() const = 0;
        virtual std::string toString() const = 0;
        virtual std::string getType() const = 0;
        
        virtual bool canEvaluate() const { return false; }
        virtual VariableValue evaluate(const std::map<std::string, VariableValue>& context = {}) const {
            return VariableValue();
        }
};

// Integer literal value
class IntegerValue : public ExpressionValue {
    private:
        int value;
        
    public:
        explicit IntegerValue(int v) : value(v) {}
        
        int getValue() const { return value; }
        void setValue(int v) { value = v; }
        
        std::unique_ptr<ExpressionValue> clone() const override {
            return std::make_unique<IntegerValue>(value);
        }
        
        std::string toString() const override {
            return std::to_string(value);
        }
        
        std::string getType() const override {
            return "IntegerValue";
        }
        
        bool canEvaluate() const override { return true; }
        VariableValue evaluate(const std::map<std::string, VariableValue>& = {}) const override {
            return VariableValue(value);
        }
};

// Boolean literal value
class BooleanValue : public ExpressionValue {
    private:
        bool value;
        
    public:
        explicit BooleanValue(bool v) : value(v) {}
        
        bool getValue() const { return value; }
        void setValue(bool v) { value = v; }
        
        std::unique_ptr<ExpressionValue> clone() const override {
            return std::make_unique<BooleanValue>(value);
        }
        
        std::string toString() const override {
            return value ? "true" : "false";
        }
        
        std::string getType() const override {
            return "BooleanValue";
        }
        
        bool canEvaluate() const override { return true; }
        VariableValue evaluate(const std::map<std::string, VariableValue>& = {}) const override {
            return VariableValue(value);
        }
};

// Float literal value
class FloatValue : public ExpressionValue {
    private:
        double value;
        
    public:
        explicit FloatValue(double v) : value(v) {}
        
        double getValue() const { return value; }
        void setValue(double v) { value = v; }
        
        std::unique_ptr<ExpressionValue> clone() const override {
            return std::make_unique<FloatValue>(value);
        }
        
        std::string toString() const override {
            return std::to_string(value);
        }
        
        std::string getType() const override {
            return "FloatValue";
        }
        
        bool canEvaluate() const override { return true; }
        VariableValue evaluate(const std::map<std::string, VariableValue>& = {}) const override {
            return VariableValue(value);
        }
};

// Variable reference
class VariableReference : public ExpressionValue {
    private:
        std::string name;
        uint64_t addr;
        
    public:
        explicit VariableReference(const std::string& n, uint64_t a = 0) : name(n), addr(a) {}
        
        const std::string& getName() const { return name; }
        uint64_t getAddr() const { return addr; }
        void setName(const std::string& n) { name = n; }
        void setAddr(uint64_t a) { addr = a; }
        
        std::unique_ptr<ExpressionValue> clone() const override {
            return std::make_unique<VariableReference>(name, addr);
        }
        
        std::string toString() const override {
            return name;
        }
        
        std::string getType() const override {
            return "VariableReference";
        }
        
        bool canEvaluate() const override { return true; }
        VariableValue evaluate(const std::map<std::string, VariableValue>& context = {}) const override {
            auto it = context.find(name);
            return (it != context.end()) ? it->second : VariableValue();
        }
};

// Value range (for constraints like x inside {[1:10]})
class ValueRange : public ExpressionValue {
    private:
        std::unique_ptr<ExpressionValue> left;
        std::unique_ptr<ExpressionValue> right;
        
    public:
        ValueRange(std::unique_ptr<ExpressionValue> l, std::unique_ptr<ExpressionValue> r)
            : left(std::move(l)), right(std::move(r)) {}
        
        const ExpressionValue* getLeft() const { return left.get(); }
        const ExpressionValue* getRight() const { return right.get(); }
        void setLeft(std::unique_ptr<ExpressionValue> l) { left = std::move(l); }
        void setRight(std::unique_ptr<ExpressionValue> r) { right = std::move(r); }
        
        std::unique_ptr<ExpressionValue> clone() const override {
            return std::make_unique<ValueRange>(left->clone(), right->clone());
        }
        
        std::string toString() const override {
            return "[" + left->toString() + ":" + right->toString() + "]";
        }
        
        std::string getType() const override {
            return "ValueRange";
        }
};

// Concatenation operation
class Concatenation : public ExpressionValue {
    private:
        std::vector<std::unique_ptr<ExpressionValue>> operands;
        
    public:
        explicit Concatenation(std::vector<std::unique_ptr<ExpressionValue>> ops)
            : operands(std::move(ops)) {}
        
        const std::vector<std::unique_ptr<ExpressionValue>>& getOperands() const { return operands; }
        void addOperand(std::unique_ptr<ExpressionValue> op) { operands.push_back(std::move(op)); }
        
        std::unique_ptr<ExpressionValue> clone() const override {
            std::vector<std::unique_ptr<ExpressionValue>> clonedOps;
            for (const auto& op : operands) {
                clonedOps.push_back(op->clone());
            }
            return std::make_unique<Concatenation>(std::move(clonedOps));
        }
        
        std::string toString() const override {
            std::string result = "{";
            for (size_t i = 0; i < operands.size(); i++) {
                if (i > 0) result += ", ";
                result += operands[i]->toString();
            }
            result += "}";
            return result;
        }
        
        std::string getType() const override {
            return "Concatenation";
        }
};

// Array element reference
class ArrayElementReference : public ExpressionValue {
    private:
        std::unique_ptr<ExpressionValue> array;
        std::unique_ptr<ExpressionValue> index;
        
    public:
        ArrayElementReference(std::unique_ptr<ExpressionValue> a, std::unique_ptr<ExpressionValue> i)
            : array(std::move(a)), index(std::move(i)) {}
        
        const ExpressionValue* getArray() const { return array.get(); }
        const ExpressionValue* getIndex() const { return index.get(); }
        void setArray(std::unique_ptr<ExpressionValue> a) { array = std::move(a); }
        void setIndex(std::unique_ptr<ExpressionValue> i) { index = std::move(i); }
        
        std::unique_ptr<ExpressionValue> clone() const override {
            return std::make_unique<ArrayElementReference>(array->clone(), index->clone());
        }
        
        std::string toString() const override {
            return array->toString() + "[" + index->toString() + "]";
        }
        
        std::string getType() const override {
            return "ArrayElementReference";
        }
};

// Binary arithmetic/logical operations
class BinaryOperation : public ExpressionValue {
    private:
        std::string opr;
        std::unique_ptr<ExpressionValue> left;
        std::unique_ptr<ExpressionValue> right;
        
    public:
        BinaryOperation(const std::string& op, 
                        std::unique_ptr<ExpressionValue> l, 
                        std::unique_ptr<ExpressionValue> r)
            : opr(op), left(std::move(l)), right(std::move(r)) {}
        
        const std::string& getOperator() const { return opr; }
        const ExpressionValue* getLeft() const { return left.get(); }
        const ExpressionValue* getRight() const { return right.get(); }
        
        void setOperator(const std::string& op) { opr = op; }
        void setLeft(std::unique_ptr<ExpressionValue> l) { left = std::move(l); }
        void setRight(std::unique_ptr<ExpressionValue> r) { right = std::move(r); }
    
        std::unique_ptr<ExpressionValue> clone() const override {
            return std::make_unique<BinaryOperation>(opr, left->clone(), right->clone());
        }
        
        std::string toString() const override;
        std::string getType() const override { return "BinaryOperation"; }
        
        bool canEvaluate() const override {
            return left->canEvaluate() && right->canEvaluate();
        }
        
        VariableValue evaluate(const std::map<std::string, VariableValue>& context = {}) const override;

    private:
        bool needsParentheses(const ExpressionValue* expr, bool isLeft) const;
        int getOperatorPrecedence(const std::string& op) const;
        bool isLeftAssociative(const std::string& op) const;
};

// Unary arithmetic/logical operations  
class UnaryOperation : public ExpressionValue {
    private:
        std::string opr;
        std::unique_ptr<ExpressionValue> operand;
        
    public:
        UnaryOperation(const std::string& op, std::unique_ptr<ExpressionValue> operand)
            : opr(op), operand(std::move(operand)) {}
        
        const std::string& getOperator() const { return opr; }
        const ExpressionValue* getOperand() const { return operand.get(); }
        
        void setOperator(const std::string& op) { opr = op; }
        void setOperand(std::unique_ptr<ExpressionValue> op) { operand = std::move(op); }
        
        std::unique_ptr<ExpressionValue> clone() const override {
            return std::make_unique<UnaryOperation>(opr, operand->clone());
        }
        
        std::string toString() const override;
        std::string getType() const override { return "UnaryOperation"; }
        
        bool canEvaluate() const override {
            return operand->canEvaluate();
        }
        
        VariableValue evaluate(const std::map<std::string, VariableValue>& context = {}) const override;
};

// Function call
class FunctionCall : public ExpressionValue {
    private:
        std::string functionName;
        std::vector<std::unique_ptr<ExpressionValue>> arguments;
        std::optional<std::string> iteratorVariableName;
        std::unique_ptr<ExpressionValue> iteratorExpression;
    
    public:
        FunctionCall(const std::string& name, std::vector<std::unique_ptr<ExpressionValue>> args)
            : functionName(name), arguments(std::move(args)) {}
        
        FunctionCall(const std::string& name, 
                    std::vector<std::unique_ptr<ExpressionValue>> args,
                    const std::string& iterVarName,
                    std::unique_ptr<ExpressionValue> iterExpr)
            : functionName(name), arguments(std::move(args)), 
            iteratorVariableName(iterVarName), iteratorExpression(std::move(iterExpr)) {}
        
        const std::string& getFunctionName() const { return functionName; }
        const std::vector<std::unique_ptr<ExpressionValue>>& getArguments() const { return arguments; }
        const std::optional<std::string>& getIteratorVariableName() const { return iteratorVariableName; }
        const ExpressionValue* getIteratorExpression() const { return iteratorExpression.get(); }
        
        void setFunctionName(const std::string& name) { functionName = name; }
        void addArgument(std::unique_ptr<ExpressionValue> arg) { arguments.push_back(std::move(arg)); }
        
        bool hasIterator() const {
            return iteratorVariableName.has_value() && iteratorExpression != nullptr;
        }
        
        bool isAggregateFunction() const {
            return functionName == "sum" || functionName == "product" || 
                functionName == "and" || functionName == "or" ||
                functionName == "xor";
        }
    
        std::unique_ptr<ExpressionValue> clone() const override {
            std::vector<std::unique_ptr<ExpressionValue>> clonedArgs;
            for (const auto& arg : arguments) {
                clonedArgs.push_back(arg->clone());
            }
            
            if (hasIterator()) {
                return std::make_unique<FunctionCall>(functionName, std::move(clonedArgs),
                                                    *iteratorVariableName, iteratorExpression->clone());
            } else {
                return std::make_unique<FunctionCall>(functionName, std::move(clonedArgs));
            }
        }
        
        std::string toString() const override {
            std::string result = functionName + "(";
            for (size_t i = 0; i < arguments.size(); i++) {
                if (i > 0) result += ", ";
                result += arguments[i]->toString();
            }
            if (hasIterator()) {
                result += "; " + *iteratorVariableName + " in " + iteratorExpression->toString();
            }
            result += ")";
            return result;
        }
    
        std::string getType() const override {
            return "FunctionCall";
        }
};

// VARIABLE INFO

struct Variable {
    std::string name;
    std::string typeName;
    VariableType variableType = VariableType::INTEGER;
    uint64_t addr;
    std::unique_ptr<ExpressionValue> initializer;
    
    struct {
        int maxValue = GECODE_MAX_INT;
        int minValue = GECODE_MIN_INT;
    } intRange;
    
    struct {
        double maxValue = std::numeric_limits<float>::max();
        double minValue = std::numeric_limits<float>::lowest();
    } floatRange;
    
    // Property-specific fields (empty for global variables)
    std::string className;
    std::string randMode;  
    std::string lifetime;
    std::string visibility;
    
    Variable() = default;
    Variable(const Variable& other);
    Variable& operator=(const Variable& other);
    Variable(Variable&&) = default;
    Variable& operator=(Variable&&) = default;
    
    Variable& setIntRange(int minVal, int maxVal) {
        intRange.minValue = minVal;
        intRange.maxValue = maxVal;
        variableType = VariableType::INTEGER;
        return *this;
    }
    
    Variable& setFloatRange(double minVal, double maxVal) {
        floatRange.minValue = minVal;
        floatRange.maxValue = maxVal;
        variableType = VariableType::FLOAT;
        return *this;
    }
    
    Variable& setBooleanType() {
        variableType = VariableType::BOOLEAN;
        return *this;
    }
    
    // Helper methods to check variable scope
    bool isGlobalVariable() const { return className.empty(); }
    bool isProperty() const { return !className.empty(); }
};

struct EnumType {
    std::string name;
    std::string baseType;
    std::map<std::string, int> members;
    int minValue;
    int maxValue;
    uint64_t addr;
    
    bool hasValue(const std::string& memberName) const {
        return members.find(memberName) != members.end();
    }
    
    int getValue(const std::string& memberName) const {
        auto it = members.find(memberName);
        if (it != members.end()) {
            return it->second;
        }
        return 0; // Default
    }
    
    std::string getName(int value) const {
        for (const auto& [name, val] : members) {
            if (val == value) return name;
        }
        return ""; // Not found
    }
};

// UTILITY FUNCTIONS

std::unique_ptr<ExpressionValue> makeIntegerValue(int value);
std::unique_ptr<ExpressionValue> makeBooleanValue(bool value);
std::unique_ptr<ExpressionValue> makeFloatValue(double value);
std::unique_ptr<ExpressionValue> makeVariableReference(const std::string& name, uint64_t addr = 0);
std::unique_ptr<ExpressionValue> makeValueRange(std::unique_ptr<ExpressionValue> left, 
                                                 std::unique_ptr<ExpressionValue> right);

std::unique_ptr<ExpressionValue> makeBinaryOperation(const std::string& op,
                                                     std::unique_ptr<ExpressionValue> left,
                                                     std::unique_ptr<ExpressionValue> right);
std::unique_ptr<ExpressionValue> makeUnaryOperation(const std::string& op,
                                                    std::unique_ptr<ExpressionValue> operand);

#endif // STRUCTS_H