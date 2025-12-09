#include "constraints.h"
#include <iostream>

// CONSTRAINT IMPLEMENTATIONS

// BinaryConstraint implementations
std::unique_ptr<Constraint> BinaryConstraint::clone() const {
    auto cloned = std::make_unique<BinaryConstraint>(op);
    cloned->isSoft = this->isSoft;
    
    if (leftOperand) {
        cloned->leftOperand = leftOperand->clone();
    }
    if (rightOperand) {
        cloned->rightOperand = rightOperand->clone();
    }
    if (leftConstraint) {
        cloned->leftConstraint = leftConstraint->clone();
    }
    if (rightConstraint) {
        cloned->rightConstraint = rightConstraint->clone();
    }
    
    return cloned;
}

std::string BinaryConstraint::toString() const {
    std::string left_str, right_str;
    
    if (leftOperand) {
        left_str = leftOperand->toString();
    } else if (leftConstraint) {
        left_str = "(" + leftConstraint->toString() + ")";
    } else {
        left_str = "null";
    }
    
    if (rightOperand) {
        right_str = rightOperand->toString();
    } else if (rightConstraint) {
        right_str = "(" + rightConstraint->toString() + ")";
    } else {
        right_str = "null";
    }
    
    return left_str + " " + op + " " + right_str;
}

// UnaryConstraint implementations
std::unique_ptr<Constraint> UnaryConstraint::clone() const {
    auto cloned = std::make_unique<UnaryConstraint>(op);
    cloned->isSoft = this->isSoft;
    
    if (operand) {
        cloned->operand = operand->clone();
    }
    if (operandConstraint) {
        cloned->operandConstraint = operandConstraint->clone();
    }
    
    return cloned;
}

std::string UnaryConstraint::toString() const {
    std::string operand_str;
    
    if (operand) {
        operand_str = operand->toString();
    } else if (operandConstraint) {
        operand_str = "(" + operandConstraint->toString() + ")";
    } else {
        operand_str = "null";
    }
    
    return op + " " + operand_str;
}

// InsideConstraint implementations
std::unique_ptr<Constraint> InsideConstraint::clone() const {
    auto cloned = std::make_unique<InsideConstraint>();
    cloned->isSoft = this->isSoft;
    
    if (variable) {
        cloned->variable = variable->clone();
    }
    
    for (const auto& range : rangeValues) {
        cloned->rangeValues.push_back(range->clone());
    }
    
    return cloned;
}

std::string InsideConstraint::toString() const {
    std::string result;
    
    if (variable) {
        result = variable->toString();
    } else {
        result = "null";
    }
    
    result += " inside {";
    for (size_t i = 0; i < rangeValues.size(); i++) {
        if (i > 0) result += ", ";
        result += rangeValues[i]->toString();
    }
    result += "}";
    
    return result;
}

// ForeachConstraint implementations
std::unique_ptr<Constraint> ForeachConstraint::clone() const {
    auto cloned = std::make_unique<ForeachConstraint>();
    cloned->isSoft = this->isSoft;
    
    if (arrayRef) {
        cloned->arrayRef = arrayRef->clone();
    }
    
    cloned->loopVars = loopVars;
    cloned->loopDimensions = loopDimensions;
    
    for (const auto& constraint : bodyConstraints) {
        if (constraint) {
            cloned->addBodyConstraint(constraint->clone());
        }
    }
    
    return cloned;
}

std::string ForeachConstraint::toString() const {
    std::string result = "foreach (";
    
    for (size_t i = 0; i < loopVars.size(); i++) {
        if (i > 0) result += ", ";
        result += loopVars[i];
    }
    
    if (arrayRef) {
        result += " in " + arrayRef->toString();
    }
    
    result += ") ";
    
    for (size_t i = 0; i < bodyConstraints.size(); i++) {
        if (i > 0) result += "; ";
        result += bodyConstraints[i]->toString();
    }
    
    return result;
}

// UniquenessConstraint implementations
std::unique_ptr<Constraint> UniquenessConstraint::clone() const {
    auto cloned = std::make_unique<UniquenessConstraint>();
    cloned->isSoft = this->isSoft;
    
    for (const auto& item : items) {
        cloned->items.push_back(item->clone());
    }
    
    return cloned;
}

std::string UniquenessConstraint::toString() const {
    std::string result = "unique {";
    
    for (size_t i = 0; i < items.size(); i++) {
        if (i > 0) result += ", ";
        result += items[i]->toString();
    }
    
    result += "}";
    return result;
}

// DistConstraint implementations
std::unique_ptr<Constraint> DistConstraint::clone() const {
    auto cloned = std::make_unique<DistConstraint>();
    cloned->isSoft = this->isSoft;
    
    if (variable) {
        cloned->variable = variable->clone();
    }
    
    for (const auto& item : items) {
        cloned->addItem(item.value->clone(), item.weight->clone(), item.isPerRange);
    }
    
    return cloned;
}

std::string DistConstraint::toString() const {
    std::string result;
    
    if (variable) {
        result = variable->toString();
    } else {
        result = "null";
    }
    
    result += " dist { ";
    for (size_t i = 0; i < items.size(); i++) {
        if (i > 0) result += ", ";
        result += items[i].value->toString();
        result += (items[i].isPerRange ? " :/ " : " := ");
        result += items[i].weight->toString();
    }
    result += " }";
    
    return result;
}

// UTILITY FUNCTION IMPLEMENTATIONS

std::unique_ptr<Constraint> makeBinaryConstraint(const std::string& op,
                                                  std::unique_ptr<ExpressionValue> left,
                                                  std::unique_ptr<ExpressionValue> right) {
    auto constraint = std::make_unique<BinaryConstraint>(op);
    constraint->setLeftOperand(std::move(left));
    constraint->setRightOperand(std::move(right));
    return constraint;
}

std::unique_ptr<Constraint> makeInsideConstraint(std::unique_ptr<ExpressionValue> var,
                                                  std::vector<std::unique_ptr<ExpressionValue>> ranges) {
    return std::make_unique<InsideConstraint>(std::move(var), std::move(ranges));
}