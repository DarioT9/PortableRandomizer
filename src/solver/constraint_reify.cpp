#include "svmodel.h"
#include <iostream>
#include <algorithm>

// Helper: Convert comparison operator string to Gecode IntRelType
static Gecode::IntRelType getIntRelType(const std::string& op) {
    if (op == "Equality") return Gecode::IRT_EQ;
    if (op == "Inequality") return Gecode::IRT_NQ;
    if (op == "LessThan") return Gecode::IRT_LE;
    if (op == "LessThanOrEqual") return Gecode::IRT_LQ;
    if (op == "GreaterThan") return Gecode::IRT_GR;
    if (op == "GreaterThanOrEqual") return Gecode::IRT_GQ;
    return Gecode::IRT_EQ; // Default
}

// Helper: Convert comparison operator string to Gecode FloatRelType
static Gecode::FloatRelType getFloatRelType(const std::string& op) {
    if (op == "Equality") return Gecode::FRT_EQ;
    if (op == "Inequality") return Gecode::FRT_NQ;
    if (op == "LessThan") return Gecode::FRT_LE;
    if (op == "LessThanOrEqual") return Gecode::FRT_LQ;
    if (op == "GreaterThan") return Gecode::FRT_GR;
    if (op == "GreaterThanOrEqual") return Gecode::FRT_GQ;
    return Gecode::FRT_EQ; // Default
}

Gecode::BoolVar InsideConstraint::reify(SVModel& model) const {
    SVModel::EvaluatedValue varValue = model.evaluateExpression(getVariable());
    
    if (!varValue.isValid || varValue.isConstant) {
        if (debugMode) {
            std::cout << "    Warning: Inside constraint variable is not valid for reification" << std::endl;
        }
        return Gecode::BoolVar(model, 0, 1);
    }
    
    std::string varName = varValue.variableName;
    bool isArrayElement = false;
    std::string baseArrayName;
    int arrayIndex = -1;
    
    // Parse array element notation if present
    if (varName.find('[') != std::string::npos) {
        size_t bracketPos = varName.find('[');
        baseArrayName = varName.substr(0, bracketPos);
        std::string indexStr = varName.substr(bracketPos + 1);
        indexStr = indexStr.substr(0, indexStr.find(']'));
        try {
            arrayIndex = std::stoi(indexStr);
            isArrayElement = true;
        } catch (const std::exception&) {
            if (debugMode) {
                std::cout << "    Warning: Could not parse array index from: " << varName << std::endl;
            }
            return Gecode::BoolVar(model, 0, 1);
        }
    }
    
    // Create result boolean variable
    Gecode::BoolVar result(model, 0, 1);
    
    // Handle based on variable type
    if (varValue.type == VariableType::INTEGER) {
        // Build list of allowed integer values
        std::vector<int> allowedValues;
        
        for (const auto& rangeValue : getRangeValues()) {
            std::string rangeType = rangeValue->getType();
            
            if (rangeType == "IntegerValue") {
                const IntegerValue* intVal = static_cast<const IntegerValue*>(rangeValue.get());
                allowedValues.push_back(intVal->getValue());
            } else if (rangeType == "ValueRange") {
                const ValueRange* range = static_cast<const ValueRange*>(rangeValue.get());
                
                if (range->getLeft()->getType() == "IntegerValue" && 
                    range->getRight()->getType() == "IntegerValue") {
                    
                    const IntegerValue* leftInt = static_cast<const IntegerValue*>(range->getLeft());
                    const IntegerValue* rightInt = static_cast<const IntegerValue*>(range->getRight());
                    
                    int start = leftInt->getValue();
                    int end = rightInt->getValue();
                    
                    for (int val = start; val <= end; val++) {
                        allowedValues.push_back(val);
                    }
                }
            }
        }
        
        if (!allowedValues.empty()) {
            // Remove duplicates and sort
            std::sort(allowedValues.begin(), allowedValues.end());
            allowedValues.erase(std::unique(allowedValues.begin(), allowedValues.end()), allowedValues.end());
            
            // Create IntSet
            Gecode::IntSet allowedSet(allowedValues.data(), allowedValues.size());
            
            // Get the variable
            Gecode::IntVar* var = nullptr;
            if (isArrayElement && model.intArrayVars.count(baseArrayName)) {
                if (arrayIndex >= 0 && arrayIndex < model.intArrayVars[baseArrayName].size()) {
                    var = &model.intArrayVars[baseArrayName][arrayIndex];
                }
            } else {
                var = model.findIntVar(varName);
            }
            
            if (var) {
                // Post reified domain constraint: result = (var in allowedSet)
                Gecode::dom(model, *var, allowedSet, result);
                return result;
            }
        }
    } else if (varValue.type == VariableType::FLOAT) {
        // For float, we can only check if value is in min/max range
        // Full reification of float inside constraints is limited in Gecode
        if (debugMode) {
            std::cout << "    Warning: Float inside reification has limited support" << std::endl;
        }
        // Return a free boolean (not ideal, but float inside reification is complex)
        return Gecode::BoolVar(model, 0, 1);
    } else if (varValue.type == VariableType::BOOLEAN) {
        // For boolean, inside constraint is simple equality
        std::vector<bool> allowedValues;
        
        for (const auto& rangeValue : getRangeValues()) {
            std::string rangeType = rangeValue->getType();
            
            if (rangeType == "BooleanValue") {
                const BooleanValue* boolVal = static_cast<const BooleanValue*>(rangeValue.get());
                allowedValues.push_back(boolVal->getValue());
            } else if (rangeType == "IntegerValue") {
                const IntegerValue* intVal = static_cast<const IntegerValue*>(rangeValue.get());
                allowedValues.push_back(intVal->getValue() != 0);
            }
        }
        
        if (!allowedValues.empty()) {
            // Get the variable
            Gecode::BoolVar* var = nullptr;
            if (isArrayElement && model.boolArrayVars.count(baseArrayName)) {
                if (arrayIndex >= 0 && arrayIndex < model.boolArrayVars[baseArrayName].size()) {
                    var = &model.boolArrayVars[baseArrayName][arrayIndex];
                }
            } else {
                var = model.findBoolVar(varName);
            }
            
            if (var && allowedValues.size() == 1) {
                // Boolean inside with single value: result = (var == value)
                int value = allowedValues[0] ? 1 : 0;
                Gecode::rel(model, *var, Gecode::IRT_EQ, value, result);
                return result;
            } else if (var && allowedValues.size() == 2) {
                // Both true and false allowed: always true
                result = Gecode::BoolVar(model, 1, 1);
                return result;
            }
        }
    }
    
    if (debugMode) {
        std::cout << "    Warning: Could not reify inside constraint for variable: " << varName << std::endl;
    }
    return Gecode::BoolVar(model, 0, 1);
}

Gecode::BoolVar UnaryConstraint::reify(SVModel& model) const {
    std::string op = getOperator();
    
    if (op == "LogicalNot") {
        // Get the operand as a reified constraint
        Gecode::BoolVar operandBool(model, 0, 1);
        
        if (getOperandConstraint()) {
            operandBool = getOperandConstraint()->reify(model);
        } else if (getOperand()) {
            // Operand is a simple expression value
            SVModel::EvaluatedValue val = model.evaluateExpression(getOperand());
            
            if (val.isConstant && val.constantValue.hasValue()) {
                // It's a constant boolean
                bool boolVal = val.constantValue.asBooleanOr();
                operandBool = Gecode::BoolVar(model, boolVal ? 1 : 1, boolVal ? 1 : 1);
            } else if (val.isValid && !val.isConstant) {
                // It's a boolean variable reference
                Gecode::BoolVar* var = model.findBoolVar(val.variableName);
                if (var) {
                    operandBool = *var;
                }
            }
        }
        
        // Create negated result
        Gecode::BoolVar result(model, 0, 1);
        Gecode::rel(model, operandBool, Gecode::BOT_EQV, result, 0);
        
        return result;
    }
    
    // For other unary operators (-, +, ~), reification doesn't make sense
    if (debugMode) {
        std::cout << "    Warning: Reification not supported for unary operator: " << op << std::endl;
    }
    return Gecode::BoolVar(model, 0, 1);
}

Gecode::BoolVar BinaryConstraint::reify(SVModel& model) const {\
    if (debugMode) {
        std::cout << "    Warning: Reification of binary constraints not yet implemented" << std::endl;
    }
    return Gecode::BoolVar(model, 0, 1);
}

Gecode::BoolVar ForeachConstraint::reify(SVModel& model) const {
    if (debugMode) {
        std::cout << "    Warning: Reification of foreach constraints not yet implemented" << std::endl;
    }
    return Gecode::BoolVar(model, 0, 1);
}

Gecode::BoolVar UniquenessConstraint::reify(SVModel& model) const {
    if (debugMode) {
        std::cout << "    Warning: Reification of uniqueness constraints not yet implemented" << std::endl;
    }
    return Gecode::BoolVar(model, 0, 1);
}

Gecode::BoolVar DistConstraint::reify(SVModel& model) const {
    if (debugMode) {
        std::cout << "    Warning: Reification of dist constraints not yet implemented" << std::endl;
    }
    return Gecode::BoolVar(model, 0, 1);
}