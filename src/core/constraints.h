#ifndef CONSTRAINTS_H
#define CONSTRAINTS_H

#include "structs.h"
#include <gecode/int.hh>
#include <gecode/float.hh>
#include <gecode/search.hh>

// Forward declaration
class SVModel;

// CONSTRAINT HIERARCHY

// Abstract base class for all constraints
class Constraint {
public:
    bool isSoft = false;
    
    virtual ~Constraint() = default;
    virtual std::unique_ptr<Constraint> clone() const = 0;
    virtual std::string toString() const = 0;
    virtual std::string getType() const = 0;
    
    // Virtual method for applying constraint to model
    virtual void apply(SVModel& model) const = 0;

    // Virtual method for reifying constraint (returns BoolVar representing if constraint holds)
    virtual Gecode::BoolVar reify(SVModel& model) const = 0;
    
    void setSoft(bool soft) { isSoft = soft; }
    bool getSoft() const { return isSoft; }
};

// Binary constraint (comparison operations, logical operations)
class BinaryConstraint : public Constraint {
private:
    std::string op;
    std::unique_ptr<ExpressionValue> leftOperand;
    std::unique_ptr<ExpressionValue> rightOperand;
    std::unique_ptr<Constraint> leftConstraint;
    std::unique_ptr<Constraint> rightConstraint;
    
public:
    BinaryConstraint() = default;
    explicit BinaryConstraint(const std::string& operation) : op(operation) {}
    
    const std::string& getOperator() const { return op; }
    const ExpressionValue* getLeftOperand() const { return leftOperand.get(); }
    const ExpressionValue* getRightOperand() const { return rightOperand.get(); }
    const Constraint* getLeftConstraint() const { return leftConstraint.get(); }
    const Constraint* getRightConstraint() const { return rightConstraint.get(); }
    
    void setOperator(const std::string& operation) { op = operation; }
    void setLeftOperand(std::unique_ptr<ExpressionValue> left) { leftOperand = std::move(left); }
    void setRightOperand(std::unique_ptr<ExpressionValue> right) { rightOperand = std::move(right); }
    void setLeftConstraint(std::unique_ptr<Constraint> left) { leftConstraint = std::move(left); }
    void setRightConstraint(std::unique_ptr<Constraint> right) { rightConstraint = std::move(right); }
    
    std::unique_ptr<Constraint> clone() const override;
    std::string toString() const override;
    std::string getType() const override { return "BinaryConstraint"; }
    void apply(SVModel& model) const override;
    Gecode::BoolVar reify(SVModel& model) const override;
};

// Unary constraint (negation, etc.)
class UnaryConstraint : public Constraint {
private:
    std::string op;
    std::unique_ptr<ExpressionValue> operand;
    std::unique_ptr<Constraint> operandConstraint;
    
public:
    UnaryConstraint() = default;
    explicit UnaryConstraint(const std::string& operation) : op(operation) {}
    
    const std::string& getOperator() const { return op; }
    const ExpressionValue* getOperand() const { return operand.get(); }
    const Constraint* getOperandConstraint() const { return operandConstraint.get(); }
    
    void setOperator(const std::string& operation) { op = operation; }
    void setOperand(std::unique_ptr<ExpressionValue> op) { operand = std::move(op); }
    void setOperandConstraint(std::unique_ptr<Constraint> c) { operandConstraint = std::move(c); }
    
    std::unique_ptr<Constraint> clone() const override;
    std::string toString() const override;
    std::string getType() const override { return "UnaryConstraint"; }
    void apply(SVModel& model) const override;
    Gecode::BoolVar reify(SVModel& model) const override;
};

// Inside constraint (x inside {[1:10], 20, 30})
class InsideConstraint : public Constraint {
private:
    std::unique_ptr<ExpressionValue> variable;
    std::vector<std::unique_ptr<ExpressionValue>> rangeValues;
    
public:
    InsideConstraint() = default;
    InsideConstraint(std::unique_ptr<ExpressionValue> var, 
                     std::vector<std::unique_ptr<ExpressionValue>> ranges) 
        : variable(std::move(var)), rangeValues(std::move(ranges)) {}
    
    const ExpressionValue* getVariable() const { return variable.get(); }
    const std::vector<std::unique_ptr<ExpressionValue>>& getRangeValues() const { return rangeValues; }
    
    void setVariable(std::unique_ptr<ExpressionValue> var) { variable = std::move(var); }
    void addRangeValue(std::unique_ptr<ExpressionValue> range) { rangeValues.push_back(std::move(range)); }
    
    std::unique_ptr<Constraint> clone() const override;
    std::string toString() const override;
    std::string getType() const override { return "InsideConstraint"; }
    void apply(SVModel& model) const override;
    Gecode::BoolVar reify(SVModel& model) const override;
};

// Foreach constraint (foreach loops in constraints)
class ForeachConstraint : public Constraint {
private:
    std::unique_ptr<ExpressionValue> arrayRef;
    std::vector<std::string> loopVars;
    std::vector<std::pair<std::string, std::string>> loopDimensions;
    std::vector<std::unique_ptr<Constraint>> bodyConstraints;
    
public:
    ForeachConstraint() = default;
    
    const ExpressionValue* getArrayRef() const { return arrayRef.get(); }
    const std::vector<std::string>& getLoopVars() const { return loopVars; }
    const std::vector<std::pair<std::string, std::string>>& getLoopDimensions() const { return loopDimensions; }
    const std::vector<std::unique_ptr<Constraint>>& getBodyConstraints() const { return bodyConstraints; }
    
    void setArrayRef(std::unique_ptr<ExpressionValue> array) { arrayRef = std::move(array); }
    void addLoopVar(const std::string& var) { loopVars.push_back(var); }
    void addLoopDimension(const std::string& var, const std::string& range) {
        loopDimensions.push_back(std::pair<std::string, std::string>(var, range)); 
    }
    void addBodyConstraint(std::unique_ptr<Constraint> constraint) {
        bodyConstraints.push_back(std::move(constraint));
    }
    
    std::unique_ptr<Constraint> clone() const override;
    std::string toString() const override;
    std::string getType() const override { return "ForeachConstraint"; }
    void apply(SVModel& model) const override;
    Gecode::BoolVar reify(SVModel& model) const override;
};

// Uniqueness constraint (unique {array})
class UniquenessConstraint : public Constraint {
private:
    std::vector<std::unique_ptr<ExpressionValue>> items;
    
public:
    UniquenessConstraint() = default;
    explicit UniquenessConstraint(std::vector<std::unique_ptr<ExpressionValue>> uniqueItems) 
        : items(std::move(uniqueItems)) {}
    
    const std::vector<std::unique_ptr<ExpressionValue>>& getItems() const { return items; }
    void addItem(std::unique_ptr<ExpressionValue> item) { items.push_back(std::move(item)); }
    
    std::unique_ptr<Constraint> clone() const override;
    std::string toString() const override;
    std::string getType() const override { return "UniquenessConstraint"; }
    void apply(SVModel& model) const override;
    Gecode::BoolVar reify(SVModel& model) const override;
};

// Distribution constraint (var dist { values with weights })
class DistConstraint : public Constraint {
private:
    std::unique_ptr<ExpressionValue> variable;
    
    struct DistItem {
        std::unique_ptr<ExpressionValue> value;  // Can be single value or range
        std::unique_ptr<ExpressionValue> weight;
        bool isPerRange;  // true for ":/" operator, false for ":=" operator
        
        DistItem(std::unique_ptr<ExpressionValue> val, 
                std::unique_ptr<ExpressionValue> wgt, 
                bool perRange)
            : value(std::move(val)), weight(std::move(wgt)), isPerRange(perRange) {}
    };
    
    std::vector<DistItem> items;
    
public:
    DistConstraint() = default;
    DistConstraint(std::unique_ptr<ExpressionValue> var) : variable(std::move(var)) {}
    
    const ExpressionValue* getVariable() const { return variable.get(); }
    const std::vector<DistItem>& getItems() const { return items; }
    
    void setVariable(std::unique_ptr<ExpressionValue> var) { variable = std::move(var); }
    void addItem(std::unique_ptr<ExpressionValue> value, 
                std::unique_ptr<ExpressionValue> weight, 
                bool isPerRange) {
        items.emplace_back(std::move(value), std::move(weight), isPerRange);
    }
    
    std::unique_ptr<Constraint> clone() const override;
    std::string toString() const override;
    std::string getType() const override { return "DistConstraint"; }
    void apply(SVModel& model) const override;
    Gecode::BoolVar reify(SVModel& model) const override;
};

// CONSTRAINT BLOCK AND CLASS TYPE

struct ConstraintBlock {
    std::string name;
    std::string kind;
    uint64_t addr;
    std::vector<std::unique_ptr<Constraint>> constraints;
};

struct ClassType {
    std::string name;
    std::string kind;
    std::map<std::string, Variable> properties;
    std::vector<ConstraintBlock> constraintBlocks;
    uint64_t addr;
    bool isAbstract;
    bool isInterface;
    bool isFinal;
};

// Global structure to hold parsed data
struct ParsedData {
    std::string moduleName;
    std::map<std::string, ClassType> classTypes;
    std::map<std::string, EnumType> enumTypes;
    std::map<std::string, Variable> globalVars;
};

// UTILITY FUNCTIONS FOR CONSTRAINTS

std::unique_ptr<Constraint> makeBinaryConstraint(const std::string& op,
                                                  std::unique_ptr<ExpressionValue> left,
                                                  std::unique_ptr<ExpressionValue> right);
std::unique_ptr<Constraint> makeInsideConstraint(std::unique_ptr<ExpressionValue> var,
                                                  std::vector<std::unique_ptr<ExpressionValue>> ranges);

// PARSING AND RANDOMIZATION FUNCTIONS

ParsedData parseJsonFile(const std::string& filePath);

RandomizationResult randomizeClass(
    const std::string& className,
    const ClassType& classType,
    const std::map<std::string, EnumType>& enums,
    const std::map<std::string, Variable>& globals,
    uint32_t seed
);

void resetClassRandomization(const std::string& className);
void cleanupSolver();

// Function to count randomizable properties by type
struct RandomizablePropertyCounts {
    int integerVars = 0;
    int floatVars = 0;
    int booleanVars = 0;
    int integerArrays = 0;
    int floatArrays = 0;
    int booleanArrays = 0;
    int totalElements = 0;

    int getTotalVars() const {
        return integerVars + floatVars + booleanVars +
               integerArrays + floatArrays + booleanArrays;
    }
};

bool hasRandomizableProperties(const ClassType& classType);
RandomizablePropertyCounts countRandomizableProperties(const ClassType& classType);
void setDebugMode(bool enabled);

#endif // CONSTRAINTS_H