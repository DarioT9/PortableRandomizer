#include "svmodel.h"
#include <iostream>
#include <algorithm>

void SVModel::createVariableForProperty(const Variable& prop, const std::vector<std::unique_ptr<Constraint>>& constraints) {
    std::size_t arrayPos = prop.typeName.find("$[");
    
    if (arrayPos == std::string::npos) {
        // Scalar variable
        createScalarVariable(prop);
    } else {
        // Array variable
        createArrayVariable(prop, arrayPos, constraints);
    }
    
    if (debugMode) {
        std::cout << "Created variable: " << prop.name << " (type: " << prop.typeName << ")" << std::endl;
    }
}

void SVModel::createScalarVariable(const Variable& prop) {
    std::string typeName = prop.typeName;
    if (typeName.find(" ") != std::string::npos) {
        typeName = typeName.substr(typeName.find(" ") + 1);
    }
    if (enumTypes.find(typeName) != enumTypes.end()) {
        EnumType en = enumTypes.at(typeName);

        std::vector<int> domain_values;
        for (const auto& [name, value] : en.members) {
            domain_values.push_back(value);
        }
        Gecode::IntSet domain(domain_values.data(), domain_values.size());
        intVars[prop.name] = Gecode::IntVar(*this, domain);
        return;
    }

    switch (prop.variableType) {
        case VariableType::INTEGER:
            intVars[prop.name] = Gecode::IntVar(*this, prop.intRange.minValue, prop.intRange.maxValue);
            break;
            
        case VariableType::FLOAT:
            floatVars[prop.name] = Gecode::FloatVar(*this, prop.floatRange.minValue, prop.floatRange.maxValue);
            break;
            
        case VariableType::BOOLEAN:
            boolVars[prop.name] = Gecode::BoolVar(*this, 0, 1);
            break;
    }
}

void SVModel::createArrayVariable(const Variable& prop, std::size_t arrayPos, const std::vector<std::unique_ptr<Constraint>>& constraints) {
    std::string arraySpec = prop.typeName.substr(arrayPos);
    
    // Fixed array: "type$[0:size-1]"
    if (arraySpec.compare(0, 4, "$[0:") == 0) {
        size_t endPos = arraySpec.find(']');
        if (endPos != std::string::npos) {
            std::string sizeStr = arraySpec.substr(4, endPos - 4);
            try {
                int size = std::stoi(sizeStr) + 1; // Convert from [0:n-1] to size n
                
                switch (prop.variableType) {
                    case VariableType::INTEGER:
                        intArrayVars[prop.name] = Gecode::IntVarArray(*this, size, 
                            prop.intRange.minValue, prop.intRange.maxValue);
                        break;
                        
                    case VariableType::FLOAT:
                        floatArrayVars[prop.name] = Gecode::FloatVarArray(*this, size, 
                            prop.floatRange.minValue, prop.floatRange.maxValue);
                        break;
                        
                    case VariableType::BOOLEAN:
                        boolArrayVars[prop.name] = Gecode::BoolVarArray(*this, size, 0, 1);
                        break;
                }
            } catch (const std::exception& e) {
                if (debugMode) {
                    std::cout << "Warning: Could not parse array size for " << prop.name << ": " << e.what() << std::endl;
                }
            }
        }
    }
    // Dynamic array: "type$[]"
    else if (arraySpec == "$[]") {
        int minSize = 1;
        int maxSize = determineDynamicArraySize(prop.name, constraints);

        if (debugMode) {
            std::cout << "Creating dynamic array " << prop.typeName << " with max size: " << maxSize << std::endl;
        }

        // Create the array with maximum size
        switch (prop.variableType) {
            case VariableType::INTEGER:
                intArrayVars[prop.name] = Gecode::IntVarArray(*this, maxSize, 
                    prop.intRange.minValue, prop.intRange.maxValue);
                break;
                
            case VariableType::FLOAT:
                floatArrayVars[prop.name] = Gecode::FloatVarArray(*this, maxSize, 
                    prop.floatRange.minValue, prop.floatRange.maxValue);
                break;
                
            case VariableType::BOOLEAN:
                boolArrayVars[prop.name] = Gecode::BoolVarArray(*this, maxSize, 0, 1);
                break;
        }
        
        // Create validity mask for dynamic array
        std::string validityMaskName = prop.name + "_valid";
        boolArrayVars[validityMaskName] = Gecode::BoolVarArray(*this, maxSize, 0, 1);
        
        // Create size variable for the dynamic array
        std::string sizeName = prop.name + "_size";
        intVars[sizeName] = Gecode::IntVar(*this, minSize, maxSize);
        
        // Add constraints to link size with validity mask
        addDynamicArrayConstraints(prop.name, maxSize);
        
        if (debugMode) {
            std::cout << "  Created validity mask: " << validityMaskName << std::endl;
            std::cout << "  Created size variable: " << sizeName << std::endl;
        }
    }
    // Bounded Queue: "type$[$:max_size]"
    else if (arraySpec.compare(0, 4, "$[$:") == 0) {
        if (debugMode) {
            std::cout << "Warning: Bounded Queue type " << prop.typeName << " not supported." << std::endl;
        }
    }
    // Unbounded Queue: "type$[$]"
    else if (arraySpec == "$[$]") {
        if (debugMode) {
            std::cout << "Warning: Unbounded Queue type " << prop.typeName << " not supported." << std::endl;
        }
    }
    // Associative array: "type$[keytype]"
    else {
        if (debugMode) {
            std::cout << "Warning: Associative array type " << prop.typeName << " not supported." << std::endl;
        }
    }
}

int SVModel::determineDynamicArraySize(const std::string& arrayName, const std::vector<std::unique_ptr<Constraint>>& constraints) {
    int maxSize = 10; // Default size
    bool foundSizeConstraint = false;

    if (debugMode) {
        std::cout << "  Analyzing constraints for dynamic array " << arrayName << std::endl;
    }

    // Search through all constraint blocks for size-related constraints
    maxSize = searchForSizeConstraints(arrayName, maxSize, foundSizeConstraint, constraints);

    if (!foundSizeConstraint && debugMode) {
        std::cout << "    No size constraints found for " << arrayName 
                  << ", using default max size: " << maxSize << std::endl;
    }
    
    // Store the max size for this dynamic array
    dynamicArrayMaxSizes[arrayName] = maxSize;
    
    return maxSize;
}

int SVModel::searchForSizeConstraints(
    const std::string& arrayName, 
    int defaultSize, 
    bool& foundConstraint,
    const std::vector<std::unique_ptr<Constraint>>& constraints) {
    
    int maxSize = -1;
    foundConstraint = false;
    
    // Search through stored constraints
    for (const auto& constraint : constraints) {
        if (!constraint) continue;
        
        int constraintMaxSize = analyzeSizeConstraint(arrayName, *constraint);
        if (constraintMaxSize > 0) {
            maxSize = (maxSize < 0) ? constraintMaxSize : std::min(maxSize, constraintMaxSize);
            foundConstraint = true;
            
            if (debugMode) {
                std::cout << "    Found size constraint for " << arrayName 
                          << ": max size " << constraintMaxSize << std::endl;
            }
        }
    }

    if (maxSize < 0) {
        maxSize = defaultSize;
    }
    
    return maxSize;
}

int SVModel::analyzeSizeConstraint(const std::string& arrayName, const Constraint& constraint) {
    std::string constraintType = constraint.getType();
    
    if (constraintType == "BinaryConstraint") {
        const BinaryConstraint* binConstraint = static_cast<const BinaryConstraint*>(&constraint);
        return analyzeBinaryConstraintForSize(arrayName, *binConstraint);
    } else if (constraintType == "InsideConstraint") {
        const InsideConstraint* insideConstraint = static_cast<const InsideConstraint*>(&constraint);
        return analyzeInsideConstraintForSize(arrayName, *insideConstraint);
    }
    
    return -1;
}

int SVModel::analyzeBinaryConstraintForSize(const std::string& arrayName, const BinaryConstraint& constraint) {
    std::string op = constraint.getOperator();

    if (op != "LessThan" && op != "LessThanEqual" && op != "Equality" &&
        op != "GreaterThan" && op != "GreaterThanEqual") {
        return -1;  // Not a size constraint
    }
    
    int size = -1;
    bool sizeOnLeft = false;
    
    // Case 1: arr.size() <op> value
    if (constraint.getLeftOperand() && isSizeFunctionCall(constraint.getLeftOperand(), arrayName)) {
        if (constraint.getRightOperand()) {
            size = extractIntegerValue(constraint.getRightOperand());
            sizeOnLeft = true;
        }
    }
    // Case 2: value <op> arr.size()
    else if (constraint.getRightOperand() && isSizeFunctionCall(constraint.getRightOperand(), arrayName)) {
        if (constraint.getLeftOperand()) {
            size = extractIntegerValue(constraint.getLeftOperand());
            sizeOnLeft = false;
        }
    }
    
    if (size <= 0) {
        return -1;  // Invalid or not found
    }
    
    // Adjust size based on operator and position
    if (sizeOnLeft) {
        // arr.size() <op> N
        if (op == "LessThan") {
            size -= 1;  // arr.size() < 5 -> max size = 4
        } else if (op == "GreaterThan" || op == "GreaterThanEqual") {
            // arr.size() > 5 or arr.size() >= 5 -> no upper bound
            return -1;
        }
    } else {
        // N <op> arr.size() (reversed comparison)
        if (op == "GreaterThan") {
            // 5 > arr.size() -> arr.size() < 5 -> max size = 4
            size -= 1;
        } else if (op == "LessThan" || op == "LessThanEqual") {
            // 5 < arr.size() or 5 <= arr.size() -> no upper bound
            return -1;
        }
    }
    
    return size;
}

int SVModel::analyzeInsideConstraintForSize(const std::string& arrayName, const InsideConstraint& constraint) {
    if (!isSizeFunctionCall(constraint.getVariable(), arrayName)) {
        return -1;
    }
    
    int maxFromRanges = -1;
    
    for (const auto& rangeValue : constraint.getRangeValues()) {
        std::string rangeType = rangeValue->getType();
        
        if (rangeType == "IntegerValue" || rangeType == "VariableReference") {
            // Handle both integer literals and variables
            int value = extractIntegerValue(rangeValue.get());
            if (value > 0) {
                maxFromRanges = (maxFromRanges < 0) ? value : std::max(maxFromRanges, value);
            }
        } else if (rangeType == "ValueRange") {
            const ValueRange* range = static_cast<const ValueRange*>(rangeValue.get());
            // Extract the upper bound of the range
            int value = extractIntegerValue(range->getRight());
            if (value > 0) {
                maxFromRanges = (maxFromRanges < 0) ? value : std::max(maxFromRanges, value);
            }
        }
    }
    
    return maxFromRanges;
}

bool SVModel::isSizeFunctionCall(const ExpressionValue* expr, const std::string& arrayName) {
    if (!expr || expr->getType() != "FunctionCall") {
        return false;
    }
    
    const FunctionCall* funcCall = static_cast<const FunctionCall*>(expr);
    if (funcCall->getFunctionName() != "size" || funcCall->getArguments().empty()) {
        return false;
    }
    
    // Check if the argument is our array
    const ExpressionValue* arg = funcCall->getArguments()[0].get();
    if (arg->getType() == "VariableReference") {
        const VariableReference* varRef = static_cast<const VariableReference*>(arg);
        return varRef->getName() == arrayName;
    }
    
    return false;
}

int SVModel::extractIntegerValue(const ExpressionValue* expr) {
    if (!expr) {
        return -1;
    }
    
    std::string exprType = expr->getType();
    
    // Case 1: Integer literal
    if (exprType == "IntegerValue") {
        const IntegerValue* intVal = static_cast<const IntegerValue*>(expr);
        return intVal->getValue();
    }
    
    // Case 2: Variable reference - lookup in context
    if (exprType == "VariableReference") {
        const VariableReference* varRef = static_cast<const VariableReference*>(expr);
        std::string varName = varRef->getName();

        auto it = evaluationContext.find(varName);
        if (it != evaluationContext.end() && it->second.isInteger()) {
            return it->second.asInteger();
        }
        
        if (debugMode) {
            std::cout << "    Warning: Variable '" << varName 
                      << "' used in size constraint but has no initializer" << std::endl;
        }
        return -1;
    }
    
    // Case 3: Binary operation or other evaluable expression
    if (expr->canEvaluate()) {
        // Try to evaluate the expression
        VariableValue result = expr->evaluate(evaluationContext);
        if (result.hasValue() && result.isInteger()) {
            return result.asInteger();
        }
    }
    
    if (debugMode) {
        std::cout << "    Warning: Cannot extract integer value from expression: " 
                  << expr->toString() << std::endl;
    }
    
    return -1;
}

void SVModel::addDynamicArrayConstraints(const std::string& arrayName, int maxSize) {
    std::string validityMaskName = arrayName + "_valid";
    std::string sizeName = arrayName + "_size";
    
    // Constraint: sum(validity_mask) == size
    Gecode::linear(*this, boolArrayVars[validityMaskName], Gecode::IRT_EQ, intVars[sizeName]);
    
    // Constraint: validity mask must be contiguous from index 0
    // valid[i] => valid[i-1] for i > 0
    for (int i = 1; i < maxSize; i++) {
        // tmp = 1 if i < size else 0
        Gecode::BoolVar tmp(*this, 0, 1);
        Gecode::rel(*this, intVars[sizeName], Gecode::IRT_GR, i, tmp);

        // valid[i] == tmp
        Gecode::rel(*this, boolArrayVars[validityMaskName][i], Gecode::IRT_EQ, tmp);
    }

    // constrainUnusedElements(arrayName, maxSize);
    
    if (debugMode) {
        std::cout << "  Added dynamic array constraints for " << arrayName << std::endl;
    }
}

void SVModel::constrainUnusedElements(const std::string& arrayName, int maxSize) {
    std::string validityMaskName = arrayName + "_valid";
    auto& validityMask = boolArrayVars[validityMaskName];

    if (intArrayVars.count(arrayName)) {
        // Integer array: set unused elements to 0
        auto& array = intArrayVars[arrayName];
        for (int i = 0; i < maxSize; i++) {
            // If not valid, set to 0
            // !valid[i] => array[i] == 0
            Gecode::BoolVar notValid(*this, 0, 1);
            Gecode::rel(*this, validityMask[i], Gecode::BOT_EQV, notValid, 0);

            Gecode::BoolVar arrayIsZero(*this, 0, 1);
            Gecode::rel(*this, array[i], Gecode::IRT_EQ, 0, arrayIsZero);
            Gecode::rel(*this, notValid, Gecode::BOT_IMP, arrayIsZero, 1);
        }
    } else if (floatArrayVars.count(arrayName)) {
        // Float array: set unused elements to 0.0
        auto& array = floatArrayVars[arrayName];
        for (int i = 0; i < maxSize; i++) {
            // If not valid, set to 0.0
            Gecode::BoolVar notValid(*this, 0, 1);
            Gecode::rel(*this, validityMask[i], Gecode::BOT_EQV, notValid, 0);

            Gecode::rel(*this, array[i], Gecode::FRT_EQ, 0.0, notValid);
        }
    } else if (boolArrayVars.count(arrayName)) {
        // Boolean array: set unused elements to false
        auto& array = boolArrayVars[arrayName];
        for (int i = 0; i < maxSize; i++) {
            // If not valid, set to false
            Gecode::BoolVar notValid(*this, 0, 1);
            Gecode::rel(*this, validityMask[i], Gecode::BOT_EQV, notValid, 0);

            Gecode::rel(*this, array[i], Gecode::IRT_EQ, 0, notValid);
        }
    }
}