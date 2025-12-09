#include "svmodel.h"
#include <iostream>
#include <algorithm>
#include <limits>


// POLYMORPHIC APPLY IMPLEMENTATIONS

void BinaryConstraint::apply(SVModel& model) const {
    model.applyBinaryConstraint(*this);
}

void UnaryConstraint::apply(SVModel& model) const {
    model.applyUnaryConstraint(*this);
}

void InsideConstraint::apply(SVModel& model) const {
    model.applyInsideConstraint(*this);
}

void ForeachConstraint::apply(SVModel& model) const {
    model.applyForeachConstraint(*this);
}

void UniquenessConstraint::apply(SVModel& model) const {
    model.applyUniquenessConstraint(*this);
}

void DistConstraint::apply(SVModel& model) const {
    model.applyDistConstraint(*this);
}

// CONSTRAINT APPLICATION METHODS

void SVModel::applyBinaryConstraint(const BinaryConstraint& constraint) {
    std::string op = constraint.getOperator();
    if (op == "Equality" || op == "Inequality" || op == "LessThan" || 
        op == "LessThanEqual" || op == "GreaterThan" || op == "GreaterThanEqual") {
        
        applyComparisonConstraint(constraint);
    } else if (op == "LogicalAnd" || op == "LogicalOr") {
        applyBooleanConstraint(constraint);
    } else {
        if (debugMode) {
            std::cout << "    Skipping non-comparison binary operation: " << op << std::endl;
        }
    }
}

void SVModel::applyUnaryConstraint(const UnaryConstraint& constraint) {
    std::string op = constraint.getOperator();
    
    // Handle logical negation via reification
    if (op == "LogicalNot") {
        if (debugMode) {
            std::cout << "    Applying negation constraint via reification" << std::endl;
        }
        
        // Get the operand as a reified constraint
        Gecode::BoolVar operandBool(*this, 0, 1);
        
        if (constraint.getOperandConstraint()) {
            operandBool = constraint.getOperandConstraint()->reify(*this);
        } else if (constraint.getOperand()) {
            // Operand is a simple expression value (boolean variable or constant)
            EvaluatedValue val = evaluateExpression(constraint.getOperand());
            
            if (val.isConstant && val.constantValue.hasValue()) {
                // It's a constant boolean - apply as a constant constraint
                bool boolVal = val.constantValue.asBooleanOr();
                bool negatedVal = !boolVal;
                
                if (!negatedVal) {
                    // Negation of constant results in contradiction
                    if (debugMode) {
                        std::cout << "      Contradiction: negation of true constant" << std::endl;
                    }
                    // Force contradiction
                    Gecode::IntVar falseVar(*this, 0, 0);
                    Gecode::rel(*this, falseVar, Gecode::IRT_EQ, 1);
                }
                // If negatedVal is true, no constraint needed (always satisfied)
                return;
            } else if (val.isValid && !val.isConstant) {
                // It's a boolean variable reference
                Gecode::BoolVar* var = findBoolVar(val.variableName);
                if (var) {
                    operandBool = *var;
                } else {
                    if (debugMode) {
                        std::cout << "      Warning: Could not find boolean variable: " << val.variableName << std::endl;
                    }
                    return;
                }
            } else {
                if (debugMode) {
                    std::cout << "      Warning: Could not evaluate operand" << std::endl;
                }
                return;
            }
        } else {
            if (debugMode) {
                std::cout << "      Warning: Unary constraint has no operand" << std::endl;
            }
            return;
        }
        
        // Create negated variable
        Gecode::BoolVar negated(*this, 0, 1);
        Gecode::rel(*this, operandBool, Gecode::BOT_EQV, negated, 0);
        
        // Post constraint that negated must be true
        Gecode::rel(*this, negated, Gecode::IRT_EQ, 1);
        
        if (debugMode) {
            std::cout << "      Successfully applied negation constraint" << std::endl;
        }
        
        return;
    }
    
    // For other unary operators (-, +, ~, etc.)
    if (debugMode) {
        std::cout << "    Warning: Unary constraints not implemented for op: " << op << std::endl;
    }
}

void SVModel::applyComparisonConstraint(const BinaryConstraint& constraint) {
    EvaluatedValue leftValue, rightValue;
    
    // Evaluate left operand
    if (constraint.getLeftOperand()) {
        leftValue = evaluateExpression(constraint.getLeftOperand());
    } else if (constraint.getLeftConstraint()) {
        leftValue = evaluateConstraint(*constraint.getLeftConstraint());
    }
    
    // Evaluate right operand
    if (constraint.getRightOperand()) {
        rightValue = evaluateExpression(constraint.getRightOperand());
    } else if (constraint.getRightConstraint()) {
        rightValue = evaluateConstraint(*constraint.getRightConstraint());
    }
    
    if (!leftValue.isValid || !rightValue.isValid) {
        if (debugMode) {
            std::cout << "    Warning: Could not evaluate comparison expression" << std::endl;
        }
        return;
    }
    
    std::string op = constraint.getOperator();
    
    // Case 1: var op constant
    if (!leftValue.isConstant && rightValue.isConstant) {
        applyVariableConstantConstraint(leftValue.variableName, leftValue.type, op, rightValue.constantValue);
    }
    // Case 2: constant op var
    else if (leftValue.isConstant && !rightValue.isConstant) {
        std::string invertedOp = invertComparisonOperator(op);
        applyVariableConstantConstraint(rightValue.variableName, rightValue.type, invertedOp, leftValue.constantValue);
    }
    // Case 3: var1 op var2
    else if (!leftValue.isConstant && !rightValue.isConstant) {
        applyVariableVariableConstraint(leftValue.variableName, leftValue.type, 
                                       op, rightValue.variableName, rightValue.type);
    }
    // Case 4: constant op constant
    else if (leftValue.isConstant && rightValue.isConstant) {
        bool result = evaluateConstantComparison(leftValue.constantValue, op, rightValue.constantValue);
        if (!result) {
            if (debugMode) {
                std::cout << "    Warning: Contradiction detected: " 
                          << leftValue.constantValue.toString() << " " << op << " " 
                          << rightValue.constantValue.toString() << std::endl;
            }
            Gecode::IntVar falseVar(*this, 0, 0);
            Gecode::rel(*this, falseVar, Gecode::IRT_EQ, 1);
        }
    }
}

void SVModel::applyBooleanConstraint(const BinaryConstraint& constraint) {
    EvaluatedValue leftValue, rightValue;
    
    // Evaluate left operand
    if (constraint.getLeftOperand()) {
        leftValue = evaluateExpression(constraint.getLeftOperand());
    } else if (constraint.getLeftConstraint()) {
        leftValue = evaluateConstraint(*constraint.getLeftConstraint());
    }
    
    // Evaluate right operand
    if (constraint.getRightOperand()) {
        rightValue = evaluateExpression(constraint.getRightOperand());
    } else if (constraint.getRightConstraint()) {
        rightValue = evaluateConstraint(*constraint.getRightConstraint());
    }
    
    if (!leftValue.isValid || !rightValue.isValid) {
        if (debugMode) {
            std::cout << "    Warning: Could not evaluate boolean expression" << std::endl;
        }
        return;
    }
    
    std::string op = constraint.getOperator();
    
    Gecode::BoolVar leftVar = getOrCreateVar<Gecode::BoolVar>(leftValue);
    Gecode::BoolVar rightVar = getOrCreateVar<Gecode::BoolVar>(rightValue);

    Gecode::BoolVar resultVar(*this, 1, 1); // Must be true

    if (op == "LogicalAnd") {
        Gecode::rel(*this, leftVar, Gecode::BOT_AND, rightVar, resultVar);
        if (debugMode) {
            std::cout << "    Applied LogicalAnd constraint" << std::endl;
        }
    } else if (op == "LogicalOr") {
        Gecode::rel(*this, leftVar, Gecode::BOT_OR, rightVar, resultVar);
        if (debugMode) {
            std::cout << "    Applied LogicalOr constraint" << std::endl;
        }
    }
}

void SVModel::applyInsideConstraint(const InsideConstraint& constraint) {
    EvaluatedValue varValue = evaluateExpression(constraint.getVariable());
    
    if (!varValue.isValid || varValue.isConstant) {
        if (debugMode) {
            std::cout << "    Warning: Inside constraint variable is not valid" << std::endl;
        }
        return;
    }
    
    std::string varName = varValue.variableName;
    bool isArrayElement = false;
    std::string baseArrayName;
    int arrayIndex = -1;
    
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
            return;
        }
    }
    
    // Evaluate each range value with context to resolve nested expressions
    std::vector<std::unique_ptr<ExpressionValue>> evaluatedRanges;
    
    for (const auto& rangeValue : constraint.getRangeValues()) {
        std::string rangeType = rangeValue->getType();
        
        if (rangeType == "ValueRange") {
            // Try to evaluate range bounds
            const ValueRange* range = static_cast<const ValueRange*>(rangeValue.get());
            
            EvaluatedValue leftEval = evaluateExpression(range->getLeft());
            EvaluatedValue rightEval = evaluateExpression(range->getRight());
            
            // Create new range with evaluated values
            std::unique_ptr<ExpressionValue> newLeft, newRight;
            
            if (leftEval.isConstant) {
                if (leftEval.constantValue.isInteger()) {
                    newLeft = makeIntegerValue(leftEval.constantValue.asInteger());
                } else if (leftEval.constantValue.isFloat()) {
                    newLeft = makeFloatValue(leftEval.constantValue.asFloat());
                } else {
                    newLeft = range->getLeft()->clone();
                }
            } else {
                newLeft = range->getLeft()->clone();
            }
            
            if (rightEval.isConstant) {
                if (rightEval.constantValue.isInteger()) {
                    newRight = makeIntegerValue(rightEval.constantValue.asInteger());
                } else if (rightEval.constantValue.isFloat()) {
                    newRight = makeFloatValue(rightEval.constantValue.asFloat());
                } else {
                    newRight = range->getRight()->clone();
                }
            } else {
                newRight = range->getRight()->clone();
            }
            
            evaluatedRanges.push_back(makeValueRange(std::move(newLeft), std::move(newRight)));
            
        } else {
            // Single value - try to evaluate it
            auto evalResult = evaluateExpression(rangeValue.get());
            
            if (evalResult.isConstant) {
                if (evalResult.constantValue.isInteger()) {
                    evaluatedRanges.push_back(makeIntegerValue(evalResult.constantValue.asInteger()));
                } else if (evalResult.constantValue.isFloat()) {
                    evaluatedRanges.push_back(makeFloatValue(evalResult.constantValue.asFloat()));
                } else if (evalResult.constantValue.isBoolean()) {
                    evaluatedRanges.push_back(makeBooleanValue(evalResult.constantValue.asBoolean()));
                } else {
                    evaluatedRanges.push_back(rangeValue->clone());
                }
            } else {
                evaluatedRanges.push_back(rangeValue->clone());
            }
        }
    }
    
    if (varValue.type == VariableType::INTEGER) {
        applyInsideConstraintImpl<Gecode::IntVar, Gecode::IntVarArray>(
            varName, isArrayElement, baseArrayName, arrayIndex, evaluatedRanges);
    } else if (varValue.type == VariableType::FLOAT) {
        applyInsideConstraintImpl<Gecode::FloatVar, Gecode::FloatVarArray>(
            varName, isArrayElement, baseArrayName, arrayIndex, evaluatedRanges);
    } else if (varValue.type == VariableType::BOOLEAN) {
        applyInsideConstraintImpl<Gecode::BoolVar, Gecode::BoolVarArray>(
            varName, isArrayElement, baseArrayName, arrayIndex, evaluatedRanges);
    }
}

void SVModel::applyForeachConstraint(const ForeachConstraint& constraint) {
    std::string arrayName;
    EvaluatedValue arrayValue = evaluateExpression(constraint.getArrayRef());
    
    if (!arrayValue.isValid || arrayValue.isConstant) {
        if (debugMode) {
            std::cout << "    Warning: Foreach array ref is not a valid variable reference" << std::endl;
        }
        return;
    }
    
    arrayName = arrayValue.variableName;
    
    VariableType arrayType = arrayValue.type;
    int arraySize = 0;
    
    if (intArrayVars.count(arrayName)) {
        arraySize = intArrayVars[arrayName].size();
        arrayType = VariableType::INTEGER;
    } else if (floatArrayVars.count(arrayName)) {
        arraySize = floatArrayVars[arrayName].size();
        arrayType = VariableType::FLOAT;
    } else if (boolArrayVars.count(arrayName)) {
        arraySize = boolArrayVars[arrayName].size();
        arrayType = VariableType::BOOLEAN;
    } else {
        if (debugMode) {
            std::cout << "    Warning: Array " << arrayName << " not found in constraint variables" << std::endl;
        }
        return;
    }

    if (debugMode) {
        std::cout << "    Applying foreach constraint on array: " << arrayName 
                  << " (size: " << arraySize << ", type: " << (int)arrayType << ")" << std::endl;
    }
    
    if (constraint.getLoopDimensions().size() == 1) {
        const auto& [loopVar, range] = constraint.getLoopDimensions()[0];
        auto [startIdx, endIdx] = parseRange(range, arraySize);
        
        if (debugMode) {
            std::cout << "      Loop range: " << loopVar << " in [" << startIdx << ":" << endIdx << "]" << std::endl;
        }

        for (int i = startIdx; i <= endIdx && i < arraySize; i++) {
            for (const auto& bodyConstraint : constraint.getBodyConstraints()) {
                if (bodyConstraint) {
                    applyForeachBody(*bodyConstraint, loopVar, i, arrayName, arrayType);
                }
            }
        }
    } else {
        if (debugMode) {
            std::cout << "    Warning: Foreach constraints with more than 1 dimension not supported yet" << std::endl;
        }
    }
}

void SVModel::applyUniquenessConstraint(const UniquenessConstraint& constraint) {
    for (const auto& item : constraint.getItems()) {
        EvaluatedValue itemValue = evaluateExpression(item.get());
        
        if (itemValue.isValid && !itemValue.isConstant) {
            std::string varName = itemValue.variableName;
            
            if (intArrayVars.count(varName)) {
                Gecode::distinct(*this, intArrayVars[varName]);
                if (debugMode) {
                    std::cout << "    Applied uniqueness constraint to integer array: " << varName << std::endl;
                }
            } else if (boolArrayVars.count(varName)) {
                if (debugMode) {
                    std::cout << "    Warning: Uniqueness on boolean arrays not supported by Gecode: " << varName << std::endl;
                }
            } else if (floatArrayVars.count(varName)) {
                if (debugMode) {
                    std::cout << "    Warning: Uniqueness on float arrays not supported by Gecode" << std::endl;
                }
            }
        }
    }
}

void SVModel::applyDistConstraint(const DistConstraint& constraint) {
    EvaluatedValue varValue = evaluateExpression(constraint.getVariable());
    
    if (!varValue.isValid || varValue.isConstant) {
        if (debugMode) {
            std::cout << "    Warning: Dist constraint variable is not valid" << std::endl;
        }
        return;
    }
    
    std::string varName = varValue.variableName;
    
    // Only support integer variables for now
    if (varValue.type != VariableType::INTEGER) {
        if (debugMode) {
            std::cout << "    Warning: Dist constraint only supports integer variables currently" << std::endl;
        }
        return;
    }
    
    DistributionData distData;
    
    for (const auto& item : constraint.getItems()) {
        if (debugMode) {
            std::cout << "      Processing item: value=" << item.value->toString() 
                      << ", weight=" << item.weight->toString() 
                      << ", isPerRange=" << item.isPerRange << std::endl;
        }
        
        // Evaluate weight - must be constant
        auto weightValue = evaluateExpression(item.weight.get());
        if (!weightValue.isValid || !weightValue.isConstant) {
            if (debugMode) {
                std::cout << "      ERROR: Dist constraint weight must be constant, got: " 
                          << item.weight->toString() << " (valid=" << weightValue.isValid 
                          << ", constant=" << weightValue.isConstant << ")" << std::endl;
            }
            continue;
        }
        
        double weight = weightValue.constantValue.asFloatOr();
        if (weight <= 0) {
            if (debugMode) {
                std::cout << "      WARNING: Skipping item with non-positive weight: " << weight << std::endl;
            }
            continue;
        }
        
        if (debugMode) {
            std::cout << "      Weight evaluated to: " << weight << std::endl;
        }
        
        std::string valueType = item.value->getType();
        
        if (debugMode) {
            std::cout << "      Value type: " << valueType << std::endl;
        }
        
        // Case 1: Simple integer value
        if (valueType == "IntegerValue") {
            const IntegerValue* intVal = static_cast<const IntegerValue*>(item.value.get());
            int value = intVal->getValue();
            
            distData.values.push_back(value);
            distData.weights.push_back(weight);
            
            if (debugMode) {
                std::cout << "        Added integer value: " << value << " with weight " << weight << std::endl;
            }
        }
        // Case 2: Value range (may contain complex expressions)
        else if (valueType == "ValueRange") {
            const ValueRange* range = static_cast<const ValueRange*>(item.value.get());
            
            if (debugMode) {
                std::cout << "        Range: [" << range->getLeft()->toString() 
                          << ":" << range->getRight()->toString() << "]" << std::endl;
            }
            
            // Evaluate range bounds - handle both simple and complex expressions
            auto leftEval = evaluateExpression(range->getLeft());
            auto rightEval = evaluateExpression(range->getRight());
            
            if (debugMode) {
                std::cout << "        Left eval: valid=" << leftEval.isValid 
                          << ", constant=" << leftEval.isConstant;
                if (leftEval.isConstant) {
                    std::cout << ", value=" << leftEval.constantValue.toString();
                }
                std::cout << std::endl;
                
                std::cout << "        Right eval: valid=" << rightEval.isValid 
                          << ", constant=" << rightEval.isConstant;
                if (rightEval.isConstant) {
                    std::cout << ", value=" << rightEval.constantValue.toString();
                }
                std::cout << std::endl;
            }
            
            if (leftEval.isValid && leftEval.isConstant && 
                rightEval.isValid && rightEval.isConstant) {
                
                int start = leftEval.constantValue.asIntegerOr();
                int end = rightEval.constantValue.asIntegerOr();
                
                if (debugMode) {
                    std::cout << "        Evaluated range: [" << start << ":" << end << "]" << std::endl;
                }
                
                if (start <= end) {  // Valid range
                    int rangeSize = end - start + 1;
                    distData.ranges.push_back({start, end});
                    distData.hasRanges = true;
                    
                        if (item.isPerRange) {
                            // Weight is total for range, distribute equally
                            distData.rangeWeights.push_back(weight / rangeSize);
                        } else {
                            // Weight is per value in range
                            distData.rangeWeights.push_back(weight);
                        }
                    
                    if (debugMode) {
                        std::cout << "        Added range [" << start << ":" << end 
                                  << "] with weight " << distData.rangeWeights.back() 
                                  << " (per value)" << std::endl;
                    }
                } else {
                    if (debugMode) {
                        std::cout << "        ERROR: Invalid range [" << start << ":" << end 
                                  << "] - start > end, skipping" << std::endl;
                    }
                }
            } else {
                if (debugMode) {
                    std::cout << "        ERROR: Could not evaluate range bounds to constants, skipping" << std::endl;
                }
            }
        }
        // Case 3: Complex expression that needs evaluation
        else {
            // Try to evaluate the value expression to a constant
            auto valueEval = evaluateExpression(item.value.get());
            
            if (debugMode) {
                std::cout << "        Complex expression: " << item.value->toString() << std::endl;
                std::cout << "        Eval result: valid=" << valueEval.isValid 
                          << ", constant=" << valueEval.isConstant;
                if (valueEval.isConstant) {
                    std::cout << ", value=" << valueEval.constantValue.toString();
                }
                std::cout << std::endl;
            }
            
            if (valueEval.isValid && valueEval.isConstant) {
                int value = valueEval.constantValue.asIntegerOr();
                distData.values.push_back(value);
                distData.weights.push_back(weight);
                
                if (debugMode) {
                    std::cout << "        Added evaluated value: " << value << " with weight " << weight << std::endl;
                }
            } else {
                if (debugMode) {
                    std::cout << "        ERROR: Could not evaluate expression to constant, skipping" << std::endl;
                }
            }
        }
    }
    
    if (!distData.values.empty() || distData.hasRanges) {
        distributionConstraints[varName] = std::move(distData);
        
        if (debugMode) {
            std::cout << "    SUCCESS: Stored distribution data for variable: " << varName 
                      << " (values=" << distributionConstraints[varName].values.size()
                      << ", ranges=" << distributionConstraints[varName].ranges.size() << ")" << std::endl;
            
            // Debug: print stored distribution
            if (!distributionConstraints[varName].values.empty()) {
                std::cout << "      Individual values: ";
                for (size_t i = 0; i < distributionConstraints[varName].values.size(); i++) {
                    if (i > 0) std::cout << ", ";
                    std::cout << distributionConstraints[varName].values[i] 
                              << " (w=" << distributionConstraints[varName].weights[i] << ")";
                }
                std::cout << std::endl;
            }
            
            if (!distributionConstraints[varName].ranges.empty()) {
                std::cout << "      Ranges: ";
                for (size_t i = 0; i < distributionConstraints[varName].ranges.size(); i++) {
                    if (i > 0) std::cout << ", ";
                    std::cout << "[" << distributionConstraints[varName].ranges[i].first 
                              << ":" << distributionConstraints[varName].ranges[i].second 
                              << "] (w=" << distributionConstraints[varName].rangeWeights[i] << ")";
                }
                std::cout << std::endl;
            }
        }
    } else {
        if (debugMode) {
            std::cout << "    ERROR: No valid distribution data found for variable: " << varName << std::endl;
        }
    }
}

// TEMPLATE HELPER: Get Gecode relation type based on operator

template<>
Gecode::IntRelType SVModel::getRelationType<Gecode::IntVar>(const std::string& op) {
    if (op == "Equality") return Gecode::IRT_EQ;
    if (op == "Inequality") return Gecode::IRT_NQ;
    if (op == "LessThan") return Gecode::IRT_LE;
    if (op == "LessThanEqual") return Gecode::IRT_LQ;
    if (op == "GreaterThan") return Gecode::IRT_GR;
    if (op == "GreaterThanEqual") return Gecode::IRT_GQ;
    return Gecode::IRT_EQ; // Default
}

template<>
Gecode::FloatRelType SVModel::getRelationType<Gecode::FloatVar>(const std::string& op) {
    if (op == "Equality") return Gecode::FRT_EQ;
    if (op == "Inequality") return Gecode::FRT_NQ;
    if (op == "LessThan") return Gecode::FRT_LE;
    if (op == "LessThanEqual") return Gecode::FRT_LQ;
    if (op == "GreaterThan") return Gecode::FRT_GR;
    if (op == "GreaterThanEqual") return Gecode::FRT_GQ;
    return Gecode::FRT_EQ; // Default
}

template<>
Gecode::IntRelType SVModel::getRelationType<Gecode::BoolVar>(const std::string& op) {
    // BoolVar uses IntRelType
    if (op == "Equality") return Gecode::IRT_EQ;
    if (op == "Inequality") return Gecode::IRT_NQ;
    return Gecode::IRT_EQ; // Default
}

void SVModel::applyVariableConstantConstraint(const std::string& var, VariableType varType, 
                                              const std::string& op, const VariableValue& value) {
    if (varType == VariableType::INTEGER) {
        applyVariableConstantConstraintImpl<Gecode::IntVar>(var, op, value.asIntegerOr());
    } else if (varType == VariableType::FLOAT) {
        applyVariableConstantConstraintImpl<Gecode::FloatVar>(var, op, value.asFloatOr());
    } else if (varType == VariableType::BOOLEAN) {
        applyVariableConstantConstraintImpl<Gecode::BoolVar>(var, op, value.asBooleanOr() ? 1 : 0);
    }
}

void SVModel::applyVariableVariableConstraint(const std::string& var1, VariableType type1,
                                              const std::string& op, 
                                              const std::string& var2, VariableType type2) {
    if (type1 != type2) {
        if (debugMode) {
            std::cout << "    Warning: Type mismatch in variable-variable constraint" << std::endl;
        }
        return;
    }
    
    if (type1 == VariableType::INTEGER) {
        applyVariableVariableConstraintImpl<Gecode::IntVar>(var1, op, var2);
    } else if (type1 == VariableType::FLOAT) {
        applyVariableVariableConstraintImpl<Gecode::FloatVar>(var1, op, var2);
    } else if (type1 == VariableType::BOOLEAN) {
        applyVariableVariableConstraintImpl<Gecode::BoolVar>(var1, op, var2);
    }
}

// UNIFIED VARIABLE-CONSTANT CONSTRAINT APPLICATION
template<typename VarType, typename ValueType>
void SVModel::applyVariableConstantConstraintImpl(const std::string& var, const std::string& op, 
                                                  ValueType value) {
    VarType* targetVar = nullptr;
    
    if constexpr (std::is_same_v<VarType, Gecode::IntVar>) {
        targetVar = findIntVar(var);
    } else if constexpr (std::is_same_v<VarType, Gecode::FloatVar>) {
        targetVar = findFloatVar(var);
    } else if constexpr (std::is_same_v<VarType, Gecode::BoolVar>) {
        targetVar = findBoolVar(var);
    }
    
    if (!targetVar) {
        if (debugMode) {
            std::string typeName = std::is_same_v<VarType, Gecode::IntVar> ? "Integer" :
                                   std::is_same_v<VarType, Gecode::FloatVar> ? "Float" : "Boolean";
            std::cout << "    Warning: " << typeName << " variable " << var << " not found" << std::endl;
        }
        return;
    }

    auto relType = getRelationType<VarType>(op);
    
    if (debugMode) {
        std::cout << "    Applying: " << var << " " << op << " " << value << std::endl;
    }
    
    // Special handling for float inequality (not directly supported)
    if constexpr (std::is_same_v<VarType, Gecode::FloatVar>) {
        if (op == "Inequality") {
            if (debugMode) {
                std::cout << "    Warning: Float inequality constraints not directly supported" << std::endl;
            }
            return;
        }
    }
    
    Gecode::rel(*this, *targetVar, relType, value);
}

// UNIFIED VARIABLE-VARIABLE CONSTRAINT APPLICATION
template<typename VarType>
void SVModel::applyVariableVariableConstraintImpl(const std::string& var1, const std::string& op, 
                                                  const std::string& var2) {
    VarType* targetVar1 = nullptr;
    VarType* targetVar2 = nullptr;
    
    if constexpr (std::is_same_v<VarType, Gecode::IntVar>) {
        targetVar1 = findIntVar(var1);
        targetVar2 = findIntVar(var2);
    } else if constexpr (std::is_same_v<VarType, Gecode::FloatVar>) {
        targetVar1 = findFloatVar(var1);
        targetVar2 = findFloatVar(var2);
    } else if constexpr (std::is_same_v<VarType, Gecode::BoolVar>) {
        targetVar1 = findBoolVar(var1);
        targetVar2 = findBoolVar(var2);
    }
    
    if (!targetVar1 || !targetVar2) {
        if (debugMode) {
            std::string typeName = std::is_same_v<VarType, Gecode::IntVar> ? "Integer" :
                                   std::is_same_v<VarType, Gecode::FloatVar> ? "Float" : "Boolean";
            std::cout << "    Warning: One or both " << typeName << " variables not found: " 
                      << var1 << ", " << var2 << std::endl;
        }
        return;
    }

    auto relType = getRelationType<VarType>(op);
    
    Gecode::rel(*this, *targetVar1, relType, *targetVar2);
    
    if (debugMode) {
        std::string typeName = std::is_same_v<VarType, Gecode::IntVar> ? "integer" :
                               std::is_same_v<VarType, Gecode::FloatVar> ? "float" : "boolean";
        std::cout << "    Applied " << typeName << " constraint: " << var1 << " " << op << " " << var2 << std::endl;
    }
}

// UNIFIED INSIDE CONSTRAINT APPLICATION
template<typename VarType, typename VarArrayType>
void SVModel::applyInsideConstraintImpl(const std::string& varName, bool isArrayElement,
                                        const std::string& baseArrayName, int arrayIndex,
                                        const std::vector<std::unique_ptr<ExpressionValue>>& rangeValues) {
    if constexpr (std::is_same_v<VarType, Gecode::IntVar>) {
        std::vector<int> allowedValues;
        
        for (const auto& rangeValue : rangeValues) {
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
                    
                    for (int val = leftInt->getValue(); val <= rightInt->getValue(); val++) {
                        allowedValues.push_back(val);
                    }
                }
            }
        }
        
        if (!allowedValues.empty()) {
            std::sort(allowedValues.begin(), allowedValues.end());
            allowedValues.erase(std::unique(allowedValues.begin(), allowedValues.end()), allowedValues.end());
            
            Gecode::IntSet allowedSet(allowedValues.data(), allowedValues.size());
            
            if (isArrayElement && intArrayVars.count(baseArrayName)) {
                if (arrayIndex >= 0 && arrayIndex < intArrayVars[baseArrayName].size()) {
                    Gecode::dom(*this, intArrayVars[baseArrayName][arrayIndex], allowedSet);
                }
            } else if (intVars.count(varName)) {
                Gecode::dom(*this, intVars[varName], allowedSet);
            }
        }
    } else if constexpr (std::is_same_v<VarType, Gecode::FloatVar>) {
        std::vector<std::pair<double, double>> allowedRanges;
        
        for (const auto& rangeValue : rangeValues) {
            std::string rangeType = rangeValue->getType();
            
            if (rangeType == "FloatValue") {
                const FloatValue* floatVal = static_cast<const FloatValue*>(rangeValue.get());
                double val = floatVal->getValue();
                allowedRanges.push_back({val, val});
            } else if (rangeType == "IntegerValue") {
                const IntegerValue* intVal = static_cast<const IntegerValue*>(rangeValue.get());
                double val = static_cast<double>(intVal->getValue());
                allowedRanges.push_back({val, val});
            } else if (rangeType == "ValueRange") {
                const ValueRange* range = static_cast<const ValueRange*>(rangeValue.get());
                
                double start = 0.0, end = 0.0;
                bool validRange = false;
                
                if (range->getLeft()->getType() == "FloatValue" && range->getRight()->getType() == "FloatValue") {
                    const FloatValue* leftFloat = static_cast<const FloatValue*>(range->getLeft());
                    const FloatValue* rightFloat = static_cast<const FloatValue*>(range->getRight());
                    start = leftFloat->getValue();
                    end = rightFloat->getValue();
                    validRange = true;
                } else if (range->getLeft()->getType() == "IntegerValue" && range->getRight()->getType() == "IntegerValue") {
                    const IntegerValue* leftInt = static_cast<const IntegerValue*>(range->getLeft());
                    const IntegerValue* rightInt = static_cast<const IntegerValue*>(range->getRight());
                    start = static_cast<double>(leftInt->getValue());
                    end = static_cast<double>(rightInt->getValue());
                    validRange = true;
                }
                
                if (validRange) {
                    allowedRanges.push_back({start, end});
                }
            }
        }
        
        if (!allowedRanges.empty()) {
            auto [minVal, maxVal] = allowedRanges[0];
            for (size_t i = 1; i < allowedRanges.size(); i++) {
                minVal = std::min(minVal, allowedRanges[i].first);
                maxVal = std::max(maxVal, allowedRanges[i].second);
            }
            
            if (isArrayElement && floatArrayVars.count(baseArrayName)) {
                if (arrayIndex >= 0 && arrayIndex < floatArrayVars[baseArrayName].size()) {
                    Gecode::dom(*this, floatArrayVars[baseArrayName][arrayIndex], minVal, maxVal);
                }
            } else if (floatVars.count(varName)) {
                Gecode::dom(*this, floatVars[varName], minVal, maxVal);
            }
        }
    } else if constexpr (std::is_same_v<VarType, Gecode::BoolVar>) {
        std::vector<bool> allowedValues;
        
        for (const auto& rangeValue : rangeValues) {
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
            std::sort(allowedValues.begin(), allowedValues.end());
            allowedValues.erase(std::unique(allowedValues.begin(), allowedValues.end()), allowedValues.end());
            
            if (allowedValues.size() == 1) {
                bool value = allowedValues[0];
                
                if (isArrayElement && boolArrayVars.count(baseArrayName)) {
                    if (arrayIndex >= 0 && arrayIndex < boolArrayVars[baseArrayName].size()) {
                        Gecode::rel(*this, boolArrayVars[baseArrayName][arrayIndex], Gecode::IRT_EQ, value);
                    }
                } else if (boolVars.count(varName)) {
                    Gecode::rel(*this, boolVars[varName], Gecode::IRT_EQ, value);
                }
            }
        }
    }
}

// FOREACH CONSTRAINT HELPERS

void SVModel::applyForeachBody(const Constraint& body, const std::string& loopVar, 
                               int loopValue, const std::string& arrayName, VariableType arrayType) {
    std::string constraintType = body.getType();
    
    if (constraintType == "BinaryConstraint") {
        const BinaryConstraint& binConstraint = static_cast<const BinaryConstraint&>(body);
        applySubstitutedBinaryConstraint(binConstraint, loopVar, loopValue, arrayName, arrayType);
    } else if (constraintType == "UnaryConstraint") {
        const UnaryConstraint& unaryConstraint = static_cast<const UnaryConstraint&>(body);
        applySubstitutedUnaryConstraint(unaryConstraint, loopVar, loopValue, arrayName, arrayType);
    } else if (constraintType == "InsideConstraint") {
        const InsideConstraint& insideConstraint = static_cast<const InsideConstraint&>(body);
        applySubstitutedInsideConstraint(insideConstraint, loopVar, loopValue, arrayName, arrayType);
    } else if (constraintType == "DistConstraint") {
        const DistConstraint& distConstraint = static_cast<const DistConstraint&>(body);
        applySubstitutedDistConstraint(distConstraint, loopVar, loopValue, arrayName, arrayType);
    } else {
        if (debugMode) {
            std::cout << "      Warning: Unsupported constraint type in foreach body: " 
                      << constraintType << std::endl;
        }
    }
}

std::unique_ptr<Constraint> SVModel::substituteConstraint(const Constraint& constraint,
                                                          const std::string& loopVar,
                                                          int loopValue,
                                                          const std::string& arrayName) {
    std::string constraintType = constraint.getType();
    
    if (constraintType == "BinaryConstraint") {
        const BinaryConstraint& binConstraint = static_cast<const BinaryConstraint&>(constraint);
        auto newConstraint = std::make_unique<BinaryConstraint>(binConstraint.getOperator());
        
        auto loopContext = evaluationContext; // Copy current context
        loopContext[loopVar] = VariableValue(loopValue);
        
        // Substitute left operand
        if (binConstraint.getLeftOperand()) {
            EvaluatedValue leftValue = evaluateWithLoopSubstitution(binConstraint.getLeftOperand(), 
                                                                loopVar, loopValue);
            if (!leftValue.isValid || (!leftValue.isConstant && leftValue.variableName.empty())) {
                leftValue = evaluateExpression(binConstraint.getLeftOperand(), &loopContext);
            }
            
            if (leftValue.isValid) {
                if (leftValue.isConstant) {
                    if (leftValue.constantValue.isInteger()) {
                        newConstraint->setLeftOperand(makeIntegerValue(leftValue.constantValue.asInteger()));
                    } else if (leftValue.constantValue.isFloat()) {
                        newConstraint->setLeftOperand(makeFloatValue(leftValue.constantValue.asFloat()));
                    } else if (leftValue.constantValue.isBoolean()) {
                        newConstraint->setLeftOperand(makeBooleanValue(leftValue.constantValue.asBoolean()));
                    }
                } else {
                    newConstraint->setLeftOperand(std::make_unique<VariableReference>(leftValue.variableName));
                }
            }
        } else if (binConstraint.getLeftConstraint()) {
            // Recursively substitute nested constraint
            newConstraint->setLeftConstraint(substituteConstraint(*binConstraint.getLeftConstraint(), 
                                                                  loopVar, loopValue, arrayName));
        }
        
        // Substitute right operand
        if (binConstraint.getRightOperand()) {
            EvaluatedValue rightValue = evaluateWithLoopSubstitution(binConstraint.getRightOperand(), 
                                                                 loopVar, loopValue);
            if (!rightValue.isValid || (!rightValue.isConstant && rightValue.variableName.empty())) {
                rightValue = evaluateExpression(binConstraint.getRightOperand(), &loopContext);
            }
            
            if (rightValue.isValid) {
                if (rightValue.isConstant) {
                    if (rightValue.constantValue.isInteger()) {
                        newConstraint->setRightOperand(makeIntegerValue(rightValue.constantValue.asInteger()));
                    } else if (rightValue.constantValue.isFloat()) {
                        newConstraint->setRightOperand(makeFloatValue(rightValue.constantValue.asFloat()));
                    } else if (rightValue.constantValue.isBoolean()) {
                        newConstraint->setRightOperand(makeBooleanValue(rightValue.constantValue.asBoolean()));
                    }
                } else {
                    newConstraint->setRightOperand(std::make_unique<VariableReference>(rightValue.variableName));
                }
            }
        } else if (binConstraint.getRightConstraint()) {
            // Recursively substitute nested constraint
            newConstraint->setRightConstraint(substituteConstraint(*binConstraint.getRightConstraint(), 
                                                                   loopVar, loopValue, arrayName));
        }
        
        return newConstraint;
    } else if (constraintType == "UnaryConstraint") {
        const UnaryConstraint& unaryConstraint = static_cast<const UnaryConstraint&>(constraint);
        auto newConstraint = std::make_unique<UnaryConstraint>(unaryConstraint.getOperator());
        
        auto loopContext = evaluationContext; // Copy current context
        loopContext[loopVar] = VariableValue(loopValue);
        
        // Substitute operand
        if (unaryConstraint.getOperand()) {
            EvaluatedValue operandValue = evaluateWithLoopSubstitution(unaryConstraint.getOperand(), 
                                                                   loopVar, loopValue);
            if (!operandValue.isValid || (!operandValue.isConstant && operandValue.variableName.empty())) {
                operandValue = evaluateExpression(unaryConstraint.getOperand(), &loopContext);
            }
            
            if (operandValue.isValid) {
                if (operandValue.isConstant) {
                    if (operandValue.constantValue.isBoolean()) {
                        newConstraint->setOperand(makeBooleanValue(operandValue.constantValue.asBoolean()));
                    } else if (operandValue.constantValue.isInteger()) {
                        newConstraint->setOperand(makeIntegerValue(operandValue.constantValue.asInteger()));
                    } else if (operandValue.constantValue.isFloat()) {
                        newConstraint->setOperand(makeFloatValue(operandValue.constantValue.asFloat()));
                    }
                } else {
                    newConstraint->setOperand(std::make_unique<VariableReference>(operandValue.variableName));
                }
            }
        } else if (unaryConstraint.getOperandConstraint()) {
            // Recursively substitute nested constraint
            newConstraint->setOperandConstraint(substituteConstraint(*unaryConstraint.getOperandConstraint(), 
                                                                     loopVar, loopValue, arrayName));
        }
        
        return newConstraint;
    } else if (constraintType == "InsideConstraint") {
        const InsideConstraint& insideConstraint = static_cast<const InsideConstraint&>(constraint);
        
        EvaluatedValue varValue = evaluateWithLoopSubstitution(insideConstraint.getVariable(), 
                                                           loopVar, loopValue);
        
        if (!varValue.isValid) {
            if (debugMode) {
                std::cout << "          Warning: Could not substitute variable in inside constraint" << std::endl;
            }
            return nullptr;
        }
        
        auto newVarRef = std::make_unique<VariableReference>(varValue.variableName);
        
        std::vector<std::unique_ptr<ExpressionValue>> newRangeValues;
        for (const auto& range : insideConstraint.getRangeValues()) {
            newRangeValues.push_back(range->clone());
        }
        
        return std::make_unique<InsideConstraint>(std::move(newVarRef), std::move(newRangeValues));
    } else if (constraintType == "DistConstraint") {
        const DistConstraint& distConstraint = static_cast<const DistConstraint&>(constraint);
        
        EvaluatedValue varValue = evaluateWithLoopSubstitution(distConstraint.getVariable(), 
                                                           loopVar, loopValue);
        
        if (!varValue.isValid) {
            if (debugMode) {
                std::cout << "          Warning: Could not substitute variable in dist constraint" << std::endl;
            }
            return nullptr;
        }
        
        auto newConstraint = std::make_unique<DistConstraint>();
        newConstraint->setVariable(std::make_unique<VariableReference>(varValue.variableName));
        
        for (const auto& item : distConstraint.getItems()) {
            newConstraint->addItem(item.value->clone(), item.weight->clone(), item.isPerRange);
        }
        
        return newConstraint;
    } else if (constraintType == "ForeachConstraint") {
        // Nested foreach - clone without substitution (complex case)
        if (debugMode) {
            std::cout << "          Warning: Nested foreach constraints not fully supported" << std::endl;
        }
        return constraint.clone();
    } else if (constraintType == "UniquenessConstraint") {
        // Clone uniqueness constraint (substitution on items if needed)
        const UniquenessConstraint& uniqueConstraint = static_cast<const UniquenessConstraint&>(constraint);
        auto newConstraint = std::make_unique<UniquenessConstraint>();
        
        for (const auto& item : uniqueConstraint.getItems()) {
            newConstraint->addItem(item->clone());
        }
        
        return newConstraint;
    }
    
    // Default: return clone
    if (debugMode) {
        std::cout << "          Warning: Unhandled constraint type in substitution: " 
                  << constraintType << std::endl;
    }
    return constraint.clone();
}

void SVModel::applySubstitutedBinaryConstraint(const BinaryConstraint& constraint, const std::string& loopVar, 
                                               int loopValue, const std::string& arrayName, VariableType arrayType) {
    if (debugMode) {
        std::cout << "        Applying substituted binary constraint for " << loopVar << " = " << loopValue << std::endl;
    }
    
    auto substitutedConstraint = substituteConstraint(constraint, loopVar, loopValue, arrayName);
    
    if (substitutedConstraint && substitutedConstraint->getType() == "BinaryConstraint") {
        const BinaryConstraint& binConstr = static_cast<const BinaryConstraint&>(*substitutedConstraint);
        applyBinaryConstraint(binConstr);
    } else if (debugMode) {
        std::cout << "          Warning: Failed to substitute binary constraint" << std::endl;
    }
}

void SVModel::applySubstitutedUnaryConstraint(const UnaryConstraint& constraint, const std::string& loopVar,
                                              int loopValue, const std::string& arrayName, VariableType arrayType) {
    if (debugMode) {
        std::cout << "        Applying substituted unary constraint for " << loopVar << " = " << loopValue << std::endl;
    }
    
    // Use recursive substitution
    auto substitutedConstraint = substituteConstraint(constraint, loopVar, loopValue, arrayName);
    
    if (substitutedConstraint && substitutedConstraint->getType() == "UnaryConstraint") {
        const UnaryConstraint& unaryConstr = static_cast<const UnaryConstraint&>(*substitutedConstraint);
        applyUnaryConstraint(unaryConstr);
    } else if (debugMode) {
        std::cout << "          Warning: Failed to substitute unary constraint" << std::endl;
    }
}

void SVModel::applySubstitutedInsideConstraint(const InsideConstraint& constraint, const std::string& loopVar,
                                               int loopValue, const std::string& arrayName, VariableType arrayType) {
    if (debugMode) {
        std::cout << "        Applying substituted inside constraint for " << loopVar << " = " << loopValue << std::endl;
    }
    
    auto substitutedConstraint = substituteConstraint(constraint, loopVar, loopValue, arrayName);
    
    if (substitutedConstraint && substitutedConstraint->getType() == "InsideConstraint") {
        const InsideConstraint& insideConstr = static_cast<const InsideConstraint&>(*substitutedConstraint);
        applyInsideConstraint(insideConstr);
    } else if (debugMode) {
        std::cout << "          Warning: Failed to substitute inside constraint" << std::endl;
    }
}

void SVModel::applySubstitutedDistConstraint(const DistConstraint& constraint, const std::string& loopVar,
                                             int loopValue, const std::string& arrayName, VariableType arrayType) {
    if (debugMode) {
        std::cout << "        Applying substituted dist constraint for " << loopVar << " = " << loopValue << std::endl;
    }
    
    auto substitutedConstraint = substituteConstraint(constraint, loopVar, loopValue, arrayName);
    
    if (substitutedConstraint && substitutedConstraint->getType() == "DistConstraint") {
        const DistConstraint& distConstr = static_cast<const DistConstraint&>(*substitutedConstraint);
        applyDistConstraint(distConstr);
    } else if (debugMode) {
        std::cout << "          Warning: Failed to substitute dist constraint" << std::endl;
    }
}

// EXPRESSION EVALUATION METHODS

SVModel::EvaluatedValue SVModel::evaluateExpression(
    const ExpressionValue* expr,
    const std::map<std::string, VariableValue>* context
) {
    if (!expr) {
        return EvaluatedValue();
    }

    // Try to evaluate to a constant first
    VariableValue constantResult = tryEvaluateToConstant(expr, context);
    if (constantResult.hasValue()) {
        if (constantResult.isInteger()) {
            return EvaluatedValue(constantResult.asInteger());
        } else if (constantResult.isFloat()) {
            return EvaluatedValue(constantResult.asFloat());
        } else if (constantResult.isBoolean()) {
            return EvaluatedValue(constantResult.asBoolean());
        }
    }

    // Handle as a Gecode variable
    return evaluateAsGecodeVariable(expr, context);
}

SVModel::EvaluatedValue SVModel::evaluateAsGecodeVariable(
    const ExpressionValue* expr,
    const std::map<std::string, VariableValue>* context
) {
    if (!expr) {
        return EvaluatedValue();
    }

    std::string exprType = expr->getType();

    if (exprType == "VariableReference") {
        const VariableReference* varRef = static_cast<const VariableReference*>(expr);
        std::string varName = varRef->getName();

        // Determine variable type
        VariableType varType = VariableType::INTEGER;
        if (floatVars.count(varName) || floatArrayVars.count(varName) ||
            internalFloatVars.count(varName) || globalFloatVars.count(varName)) {
            varType = VariableType::FLOAT;
        } else if (boolVars.count(varName) || boolArrayVars.count(varName) ||
                   internalBoolVars.count(varName) || globalBoolVars.count(varName)) {
            varType = VariableType::BOOLEAN;
        }
        
        return EvaluatedValue(varName, varType);
    }

    if (exprType == "ArrayElementReference") {
        const ArrayElementReference* arrayRef = static_cast<const ArrayElementReference*>(expr);
        
        EvaluatedValue arrayValue = evaluateExpression(arrayRef->getArray(), context);
        EvaluatedValue indexValue = evaluateExpression(arrayRef->getIndex(), context);
        
        if (arrayValue.isValid && !arrayValue.isConstant && 
            indexValue.isValid && indexValue.isConstant && indexValue.constantValue.isInteger()) {
            
            std::string elementName = arrayValue.variableName + "[" + std::to_string(indexValue.constantValue.asInteger()) + "]";
            return EvaluatedValue(elementName, arrayValue.type);
        }

        return EvaluatedValue();
    }

    if (exprType == "BinaryOperation") {
        const BinaryOperation* binOp = static_cast<const BinaryOperation*>(expr);
        return evaluateBinaryAsGecode(binOp, context);
    }
    
    if (exprType == "UnaryOperation") {
        const UnaryOperation* unOp = static_cast<const UnaryOperation*>(expr);
        return evaluateUnaryAsGecode(unOp, context);
    }
    
    if (exprType == "FunctionCall") {
        const FunctionCall* funcCall = static_cast<const FunctionCall*>(expr);
        return evaluateFunctionAsGecode(funcCall, context);
    }
    
    if (debugMode) {
        std::cout << "    Warning: Cannot evaluate expression type " << exprType 
                    << " as Gecode variable" << std::endl;
    }
    
    return EvaluatedValue();
}

SVModel::EvaluatedValue SVModel::evaluateBinaryAsGecode(
    const BinaryOperation* binOp,
    const std::map<std::string, VariableValue>* context
) {
    EvaluatedValue leftVal = evaluateExpression(binOp->getLeft(), context);
    EvaluatedValue rightVal = evaluateExpression(binOp->getRight(), context);
    
    if (!leftVal.isValid || !rightVal.isValid) {
        return EvaluatedValue();
    }
    
    std::string op = binOp->getOperator();
    
    // If both sides are constants, should have been handled earlier
    if (leftVal.isConstant && rightVal.isConstant) {
        VariableValue result = binOp->evaluate(
            context ? *context : evaluationContext
        );
        if (result.hasValue()) {
            if (result.isInteger()) return EvaluatedValue(result.asInteger());
            if (result.isFloat()) return EvaluatedValue(result.asFloat());
            if (result.isBoolean()) return EvaluatedValue(result.asBoolean());
        }
    }

    if (op == "Add" || op == "Subtract" || op == "Multiply" ||
        op == "Divide" || op == "Mod") {
        
        return createArithmeticVariable(leftVal, op, rightVal);
    }

    if (op == "Equality" || op == "Inequality" ||
        op == "LessThan" || op == "GreaterThan" ||
        op == "LessThanOrEqual" || op == "GreaterThanOrEqual") {
        
        std::string resultName = "cmp_" + op + "_" + std::to_string(functionResultCounter++);

        if (debugMode) {
            std::cout << "    Creating comparison variable: " << resultName << std::endl;
        }

        Gecode::BoolVar resultVar(*this, 0, 1);
        internalBoolVars[resultName] = resultVar;

        if (leftVal.type == VariableType::INTEGER && rightVal.type == VariableType::INTEGER) {
            Gecode::IntVar leftVar = getOrCreateVar<Gecode::IntVar>(leftVal);
            Gecode::IntVar rightVar = getOrCreateVar<Gecode::IntVar>(rightVal);

            Gecode::IntRelType relType;
            relType = getRelationType<Gecode::IntVar>(op);

            Gecode::rel(*this, leftVar, relType, rightVar, resultVar);

        } else if (leftVal.type == VariableType::FLOAT && rightVal.type == VariableType::FLOAT) {
            Gecode::FloatVar leftVar = getOrCreateVar<Gecode::FloatVar>(leftVal);
            Gecode::FloatVar rightVar = getOrCreateVar<Gecode::FloatVar>(rightVal);

            Gecode::FloatRelType relType;
            relType = getRelationType<Gecode::FloatVar>(op);

            Gecode::rel(*this, leftVar, relType, rightVar, resultVar);

        } else {
            if (debugMode) {
                std::cout << "    Warning: Comparison between incompatible types" << std::endl;
            }
            return EvaluatedValue();
        }

        return EvaluatedValue(resultName, VariableType::BOOLEAN);
    }

    if (op == "LogicalAnd" || op == "LogicalOr") {
        std::string resultName = "logic_" + op + "_" + std::to_string(functionResultCounter++);

        if (debugMode) {
            std::cout << "    Creating logical variable: " << resultName << std::endl;
        }

        Gecode::BoolVar leftVar = getOrCreateVar<Gecode::BoolVar>(leftVal);
        Gecode::BoolVar rightVar = getOrCreateVar<Gecode::BoolVar>(rightVal);
        Gecode::BoolVar resultVar(*this, 0, 1);
        internalBoolVars[resultName] = resultVar;

        if (op == "LogicalAnd") {
            Gecode::rel(*this, leftVar, Gecode::BOT_AND, rightVar, resultVar);
        } else if (op == "LogicalOr") {
            Gecode::rel(*this, leftVar, Gecode::BOT_OR, rightVar, resultVar);
        }

        return EvaluatedValue(resultName, VariableType::BOOLEAN);
    }

    if (debugMode) {
        std::cout << "    Warning: Binary operation " << op
                  << " not implemented for Gecode variable evaluation" << std::endl;
    }

    return EvaluatedValue();
}

SVModel::EvaluatedValue SVModel::evaluateUnaryAsGecode(
    const UnaryOperation* unOp,
    const std::map<std::string, VariableValue>* context
) {
    EvaluatedValue operandVal = evaluateExpression(unOp->getOperand(), context);
    
    if (!operandVal.isValid) {
        return EvaluatedValue();
    }
    
    std::string op = unOp->getOperator();
    
    // If operand is constant, should have been handled earlier
    if (operandVal.isConstant) {
        VariableValue result = unOp->evaluate(
            context ? *context : evaluationContext
        );
        if (result.hasValue()) {
            if (result.isInteger()) return EvaluatedValue(result.asInteger());
            if (result.isFloat()) return EvaluatedValue(result.asFloat());
            if (result.isBoolean()) return EvaluatedValue(result.asBoolean());
        }
    }

    // Intermediate variable creation for unary operations
    std::string resultName = "unary_" + op + "_" + std::to_string(functionResultCounter++);

    if (debugMode) {
        std::cout << "    Creating intermediate variable for unary " << op << ": " << resultName << std::endl;
    }

    if (operandVal.type == VariableType::INTEGER) {
        Gecode::IntVar operandVar = getOrCreateVar<Gecode::IntVar>(operandVal);
        Gecode::IntVar resultVar(*this, GECODE_MIN_INT, GECODE_MAX_INT);
        internalIntVars[resultName] = resultVar;

        if (op == "Minus") {
            Gecode::IntVarArgs vars;
            vars << resultVar << operandVar;
            Gecode::linear(*this, vars, Gecode::IRT_EQ, 0);
        } else if (op == "Plus") {
            Gecode::rel(*this, resultVar, Gecode::IRT_EQ, operandVar);
        } 

        return EvaluatedValue(resultName, VariableType::INTEGER);
    }

    if (operandVal.type == VariableType::FLOAT) {
        Gecode::FloatVar operandVar = getOrCreateVar<Gecode::FloatVar>(operandVal);
        Gecode::FloatVar resultVar(*this, -std::numeric_limits<float>::max(), 
                                         std::numeric_limits<float>::max());
        internalFloatVars[resultName] = resultVar;

        if (op == "Minus") {
            Gecode::FloatVarArgs vars(2);
            vars[0] = resultVar;
            vars[1] = operandVar;
            Gecode::linear(*this, vars, Gecode::FRT_EQ, 0.0);
        } else if (op == "Plus") {
            Gecode::rel(*this, resultVar, Gecode::FRT_EQ, operandVar);
        } 

        return EvaluatedValue(resultName, VariableType::FLOAT);
    }

    if (operandVal.type == VariableType::BOOLEAN) {
        Gecode::BoolVar operandVar = getOrCreateVar<Gecode::BoolVar>(operandVal);
        Gecode::BoolVar resultVar(*this, 0, 1);
        internalBoolVars[resultName] = resultVar;
        
        if (op == "LogicalNot") {
            Gecode::rel(*this, resultVar, Gecode::IRT_NQ, operandVar);
        }
        
        return EvaluatedValue(resultName, VariableType::BOOLEAN);
    }
    
    return EvaluatedValue();
}

SVModel::EvaluatedValue SVModel::evaluateFunctionAsGecode(
    const FunctionCall* funcCall,
    const std::map<std::string, VariableValue>* context
) {
    std::string funcName = funcCall->getFunctionName();
    
    if (funcCall->hasIterator()) {
        if (debugMode) {
            std::cout << "    Warning: Iterator-based function call not implemented: " << funcName << std::endl;
        }
        return EvaluatedValue();
    }

    if (funcName == "sum") {
        return evaluateSumFunction(funcCall, context);
    } else if (funcName == "size") {
        return evaluateSizeFunction(funcCall, context);
    }

    if (debugMode) {
        std::cout << "    Warning: Function " << funcName << " not implemented" << std::endl;
    }

    return EvaluatedValue();
}

SVModel::EvaluatedValue SVModel::evaluateWithLoopSubstitution(
    const ExpressionValue* expr,
    const std::string& loopVar,
    int loopValue
) {
    // Create a temporary context with the loop variable substituted
    std::map<std::string, VariableValue> tempContext = evaluationContext;
    tempContext[loopVar] = VariableValue(loopValue);

    return evaluateExpression(expr, &tempContext);
}

SVModel::EvaluatedValue SVModel::evaluateSumFunction(
    const FunctionCall* call,
    const std::map<std::string, VariableValue>* context
) {
    if (call->getArguments().empty()) {
        if (debugMode) {
            std::cout << "    Warning: sum() function has no arguments" << std::endl;
        }
        return EvaluatedValue();
    }
    
    EvaluatedValue arrayValue = evaluateExpression(call->getArguments()[0].get(), context);
    if (!arrayValue.isValid || arrayValue.isConstant) {
        if (debugMode) {
            std::cout << "    Warning: sum() argument is not a valid array variable" << std::endl;
        }
        return EvaluatedValue();
    }
    
    std::string arrayName = arrayValue.variableName;
    std::string sumVarName = "sum_" + arrayName + "_" + std::to_string(functionResultCounter++);
    
    // Check if this is a dynamic array
    bool isDynamicArray = dynamicArrayMaxSizes.count(arrayName) > 0;

    if (intArrayVars.count(arrayName)) {
        Gecode::IntVar sumVar(*this, GECODE_MIN_INT, GECODE_MAX_INT); 
        internalIntVars[sumVarName] = sumVar;
        if (isDynamicArray) {
            std::string validityMaskName = arrayName + "_valid";
            if (boolArrayVars.count(validityMaskName)) {
                // Create intermediate variables: product[i] = valid[i] ? array[i] : 0
                auto& array = intArrayVars[arrayName];
                auto& validityMask = boolArrayVars[validityMaskName];
                Gecode::IntVarArgs products;
                
                for (int i = 0; i < array.size(); i++) {
                    Gecode::IntVar product(*this, GECODE_MIN_INT, GECODE_MAX_INT);
                    Gecode::IntVar zeroVar(*this, 0, 0);
                    
                    // product = valid[i] ? array[i] : 0
                    Gecode::ite(*this, validityMask[i], array[i], zeroVar, product);
                    products << product;
                }
                
                // Sum all products
                Gecode::linear(*this, products, Gecode::IRT_EQ, sumVar);
                
                if (debugMode) {
                    std::cout << "    Created conditional sum for dynamic int array: " << sumVarName << std::endl;
                }
            } else {
                if (debugMode) {
                    std::cout << "    Warning: Validity mask " << validityMaskName 
                              << " not found for dynamic array sum()" << std::endl;
                }
                return EvaluatedValue();
            }
        } else {
            Gecode::linear(*this, intArrayVars[arrayName], Gecode::IRT_EQ, sumVar);
        }
        return EvaluatedValue(sumVarName, VariableType::INTEGER);
    } else if (floatArrayVars.count(arrayName)) {
        Gecode::FloatVar sumVar(*this, -std::numeric_limits<float>::max(), 
                                         std::numeric_limits<float>::max());
        internalFloatVars[sumVarName] = sumVar;

        if (isDynamicArray) {
            std::string validityMaskName = arrayName + "_valid";
            if (boolArrayVars.count(validityMaskName)) {
                Gecode::FloatVarArgs products;
                auto& array = floatArrayVars[arrayName];
                auto& validityMask = boolArrayVars[validityMaskName];

                for (int i = 0; i < array.size(); i++) {
                    Gecode::FloatVar product(*this, -std::numeric_limits<float>::max(), 
                                                  std::numeric_limits<float>::max());
                    Gecode::FloatVar zeroVar(*this, 0.0, 0.0);
                    Gecode::ite(*this, validityMask[i], array[i], zeroVar, product);
                    products << product;
                }
                Gecode::linear(*this, products, Gecode::FRT_EQ, sumVar);
            } else {
                if (debugMode) {
                    std::cout << "    Warning: Validity mask " << validityMaskName 
                              << " not found for dynamic array sum()" << std::endl;
                }
                return EvaluatedValue();
            }
        } else {
            Gecode::linear(*this, floatArrayVars[arrayName], Gecode::FRT_EQ, sumVar);
        }
        return EvaluatedValue(sumVarName, VariableType::FLOAT);
    } else if (boolArrayVars.count(arrayName)) {
        Gecode::IntVar sumVar(*this, 0, boolArrayVars[arrayName].size()); 
        internalIntVars[sumVarName] = sumVar;

        if (isDynamicArray) {
            std::string validityMaskName = arrayName + "_valid";
            if (boolArrayVars.count(validityMaskName)) {
                // For bool arrays with dynamic size, we need AND of array[i] and valid[i]
                Gecode::BoolVarArgs activeElements;
                auto& array = boolArrayVars[arrayName];
                auto& validityMask = boolArrayVars[validityMaskName];

                for (int i = 0; i < array.size(); i++) {
                    Gecode::BoolVar andResult(*this, 0, 1);
                    Gecode::rel(*this, array[i], Gecode::BOT_AND, validityMask[i], andResult);
                    activeElements << andResult;
                }
                Gecode::linear(*this, activeElements, Gecode::IRT_EQ, sumVar);
            } else {
                if (debugMode) {
                    std::cout << "    Warning: Validity mask " << validityMaskName 
                              << " not found for dynamic array sum()" << std::endl;
                }
                return EvaluatedValue();
            }
        } else {
            Gecode::linear(*this, boolArrayVars[arrayName], Gecode::IRT_EQ, sumVar);
        }
        return EvaluatedValue(sumVarName, VariableType::INTEGER);
    }
    
    if (debugMode) {
        std::cout << "    Warning: Array " << arrayName << " not found for sum() function" << std::endl;
    }
    return EvaluatedValue();
}

SVModel::EvaluatedValue SVModel::evaluateSizeFunction(
    const FunctionCall* call,
    const std::map<std::string, VariableValue>* context
) {
    if (call->getArguments().empty()) {
        if (debugMode) {
            std::cout << "    Warning: size() function has no arguments" << std::endl;
        }
        return EvaluatedValue();
    }
    
    EvaluatedValue arrayValue = evaluateExpression(call->getArguments()[0].get(), context);
    if (!arrayValue.isValid || arrayValue.isConstant) {
        if (debugMode) {
            std::cout << "    Warning: size() argument is not a valid array variable" << std::endl;
        }
        return EvaluatedValue();
    }
    
    std::string arrayName = arrayValue.variableName;

    // Dynamic array - return size variable
    if (dynamicArrayMaxSizes.count(arrayName)) {
        std::string sizeName = arrayName + "_size";
        
        if (debugMode) {
            std::cout << "    size() function for dynamic array " << arrayName 
                      << " returns variable: " << sizeName << std::endl;
        }
        
        return EvaluatedValue(sizeName, VariableType::INTEGER);
    }
    
    // Static array - return constant size
    int arraySize = 0;
    if (intArrayVars.count(arrayName)) {
        arraySize = intArrayVars[arrayName].size();
    } else if (floatArrayVars.count(arrayName)) {
        arraySize = floatArrayVars[arrayName].size();
    } else if (boolArrayVars.count(arrayName)) {
        arraySize = boolArrayVars[arrayName].size();
    } else {
        if (debugMode) {
            std::cout << "    Warning: Array " << arrayName << " not found for size() function" << std::endl;
        }
        return EvaluatedValue();
    }
    
    if (debugMode) {
        std::cout << "    size() function for array " << arrayName << " returns constant: " << arraySize << std::endl;
    }
    
    return EvaluatedValue(arraySize);
}

SVModel::EvaluatedValue SVModel::evaluateConstraint(const Constraint& constraint) {
    if (debugMode) {
        std::cout << "    Warning: General constraint expression evaluation not implemented" << std::endl;
    }
    
    return EvaluatedValue();
}

// TRY TO EVALUATE EXPRESSION TO CONSTANT
VariableValue SVModel::tryEvaluateToConstant(
    const ExpressionValue* expr, 
    const std::map<std::string, VariableValue>* customContext
) {
    
    if (!expr || !expr->canEvaluate()) {
        return VariableValue();
    }

    // Use custom context if provided, otherwise use internal context
    const std::map<std::string, VariableValue>& context =
        customContext ? *customContext : evaluationContext;
    
    std::string exprType = expr->getType();
    
    // Case 1: Already a literal
    if (exprType == "IntegerValue") {
        const IntegerValue* intVal = static_cast<const IntegerValue*>(expr);
        return VariableValue(intVal->getValue());
    } else if (exprType == "FloatValue") {
        const FloatValue* floatVal = static_cast<const FloatValue*>(expr);
        return VariableValue(floatVal->getValue());
    } else if (exprType == "BooleanValue") {
        const BooleanValue* boolVal = static_cast<const BooleanValue*>(expr);
        return VariableValue(boolVal->getValue());
    }
    
    // Case 2: Variable reference - look up in context
    if (exprType == "VariableReference") {
        const VariableReference* varRef = static_cast<const VariableReference*>(expr);
        std::string varName = varRef->getName();
        
        auto it = context.find(varName);
        if (it != context.end()) {
            if (debugMode) {
                std::cout << "      Resolved " << varName << " = " << it->second.toString() 
                          << " from context" << std::endl;
            }
            return it->second;
        }

        // Check if it's an enum member
        for (const auto& [enumName, enumType] : enumTypes) {
            if (enumType.hasValue(varName)) {
                return VariableValue(enumType.getValue(varName));
            }
        }
        
        // Not in context, cannot evaluate
        return VariableValue();
    }

    // For other expression types, use generic evaluation
    VariableValue result = expr->evaluate(context);
    if (result.hasValue() && debugMode) {
        std::cout << "      Evaluated: " << expr->toString() 
                  << " = " << result.toString() << std::endl;
    }
    return result;
}

template<typename VarType>
SVModel::EvaluatedValue SVModel::createArithmeticVariableImpl(
    const EvaluatedValue& leftVal, 
    const std::string& op, 
    const EvaluatedValue& rightVal,
    VariableType resultType) {
    
    // Create unique name for intermediate result
    std::string resultName = op + "_result_" + std::to_string(functionResultCounter++);
    
    if (debugMode) {
        std::cout << "    Creating intermediate variable for " << op << ": " << resultName << std::endl;
    }
    
    // Create result variable based on type
    VarType resultVar;
    if constexpr (std::is_same_v<VarType, Gecode::IntVar>) {
        resultVar = Gecode::IntVar(*this, GECODE_MIN_INT, GECODE_MAX_INT);
        internalIntVars[resultName] = resultVar;
    } else if constexpr (std::is_same_v<VarType, Gecode::FloatVar>) {
        resultVar = Gecode::FloatVar(*this, -std::numeric_limits<float>::max(), 
                                           std::numeric_limits<float>::max());
        internalFloatVars[resultName] = resultVar;
    }
    
    // Get operand variables
    VarType leftVar = getOrCreateVar<VarType>(leftVal);
    VarType rightVar = getOrCreateVar<VarType>(rightVal);
    
    // Post appropriate constraint based on operation
    if (op == "Add") {
        if constexpr (std::is_same_v<VarType, Gecode::IntVar>) {
            Gecode::IntVarArgs vars;
            vars << leftVar << rightVar;
            Gecode::linear(*this, vars, Gecode::IRT_EQ, resultVar);
        } else {
            Gecode::FloatVarArgs vars;
            vars << leftVar << rightVar;
            Gecode::linear(*this, vars, Gecode::FRT_EQ, resultVar);
        }
    } else if (op == "Subtract") {
        if constexpr (std::is_same_v<VarType, Gecode::IntVar>) {
            Gecode::IntVarArgs vars;
            vars << leftVar << rightVar;
            Gecode::IntArgs coeffs;
            coeffs << 1 << -1;
            Gecode::linear(*this, coeffs, vars, Gecode::IRT_EQ, resultVar);
        } else {
            Gecode::FloatVarArgs vars;
            vars << leftVar << rightVar;
            Gecode::FloatValArgs coeffs;
            coeffs << 1 << -1;
            Gecode::linear(*this, coeffs, vars, Gecode::FRT_EQ, resultVar);
        }
    } else if (op == "Multiply") {
        Gecode::mult(*this, leftVar, rightVar, resultVar);
    } else if (op == "Divide") {
        Gecode::div(*this, leftVar, rightVar, resultVar);
    } else if (op == "Mod") {
        if constexpr (std::is_same_v<VarType, Gecode::IntVar>) {
            Gecode::mod(*this, leftVar, rightVar, resultVar);
        } else {
            if (debugMode) {
                std::cout << "    Warning: Modulo not supported for float variables" << std::endl;
            }
            return EvaluatedValue();
        }
    }
    
    return EvaluatedValue(resultName, resultType);
}

// Public wrapper with type dispatch
SVModel::EvaluatedValue SVModel::createArithmeticVariable(
    const EvaluatedValue& leftVal, 
    const std::string& op, 
    const EvaluatedValue& rightVal) {
    
    // Determine result type
    VariableType resultType = VariableType::INTEGER;
    if (leftVal.type == VariableType::FLOAT || rightVal.type == VariableType::FLOAT) {
        resultType = VariableType::FLOAT;
    }
    
    // Dispatch to appropriate template
    if (resultType == VariableType::INTEGER) {
        return createArithmeticVariableImpl<Gecode::IntVar>(leftVal, op, rightVal, resultType);
    } else {
        return createArithmeticVariableImpl<Gecode::FloatVar>(leftVal, op, rightVal, resultType);
    }
}

// Explicit template instantiations
template SVModel::EvaluatedValue SVModel::createArithmeticVariableImpl<Gecode::IntVar>(
    const EvaluatedValue&, const std::string&, const EvaluatedValue&, VariableType);
template SVModel::EvaluatedValue SVModel::createArithmeticVariableImpl<Gecode::FloatVar>(
    const EvaluatedValue&, const std::string&, const EvaluatedValue&, VariableType);

// Unified template implementation
template<typename VarType>
VarType SVModel::getOrCreateVar(const EvaluatedValue& val) {
    if (val.isConstant) {
        // Create a constant variable based on type
        if constexpr (std::is_same_v<VarType, Gecode::IntVar>) {
            int constVal = val.constantValue.asIntegerOr();
            return Gecode::IntVar(*this, constVal, constVal);
        } else if constexpr (std::is_same_v<VarType, Gecode::FloatVar>) {
            double constVal = val.constantValue.asFloatOr();
            return Gecode::FloatVar(*this, constVal, constVal);
        } else if constexpr (std::is_same_v<VarType, Gecode::BoolVar>) {
            int constVal = val.constantValue.asBooleanOr() ? 1 : 0;
            return Gecode::BoolVar(*this, constVal, constVal);
        }
    } else {
        // Return existing variable based on type
        VarType* var = nullptr;
        
        if constexpr (std::is_same_v<VarType, Gecode::IntVar>) {
            var = findIntVar(val.variableName);
        } else if constexpr (std::is_same_v<VarType, Gecode::FloatVar>) {
            var = findFloatVar(val.variableName);
        } else if constexpr (std::is_same_v<VarType, Gecode::BoolVar>) {
            var = findBoolVar(val.variableName);
        }
        
        if (var) {
            return *var;
        }
        
        // Variable not found - create default fallback
        if (debugMode) {
            std::cout << "    Error: Variable " << val.variableName << " not found" << std::endl;
        }
        
        if constexpr (std::is_same_v<VarType, Gecode::IntVar>) {
            return Gecode::IntVar(*this, GECODE_MIN_INT, GECODE_MAX_INT);
        } else if constexpr (std::is_same_v<VarType, Gecode::FloatVar>) {
            return Gecode::FloatVar(*this, -std::numeric_limits<float>::max(), 
                                          std::numeric_limits<float>::max());
        } else if constexpr (std::is_same_v<VarType, Gecode::BoolVar>) {
            return Gecode::BoolVar(*this, 0, 1);
        }
    }
}

// Explicit template instantiations
template Gecode::IntVar SVModel::getOrCreateVar<Gecode::IntVar>(const EvaluatedValue& val);
template Gecode::FloatVar SVModel::getOrCreateVar<Gecode::FloatVar>(const EvaluatedValue& val);
template Gecode::BoolVar SVModel::getOrCreateVar<Gecode::BoolVar>(const EvaluatedValue& val);