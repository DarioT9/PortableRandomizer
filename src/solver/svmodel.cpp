#include "svmodel.h"
#include <iostream>

bool debugMode = false;

// Initialize static member
int SVModel::functionResultCounter = 0;

SVModel::SVModel(const std::vector<Variable>& properties,
                const std::vector<std::unique_ptr<Constraint>>& constraints,
                const std::map<std::string, EnumType>& enums,
                const std::map<std::string, Variable>& globals,
                uint32_t seed) : rnd(seed) {

    enumTypes = enums;
    globalVarInfo = globals;

    createGlobalVariables(globals);

    buildEvaluationContext();
    
    // Create variables for each property, first scalars
    for (const auto& prop : properties) {
        varInfo[prop.name] = prop;  // Store property information for all kinds of properties

        if ((prop.randMode == "Rand" || prop.randMode == "RandC") &&
            prop.typeName.find("$[") == std::string::npos) {

            createVariableForProperty(prop, constraints);
        }
    }

    // Then arrays
    for (const auto& prop : properties) {
        if ((prop.randMode == "Rand" || prop.randMode == "RandC") &&
            prop.typeName.find("$[") != std::string::npos) {

            createVariableForProperty(prop, constraints);
        }
    }
    
    // Apply constraints
    for (const auto& constraint : constraints) {
        if (constraint) {
            constraint->apply(*this);
        }
    }

    setupRandomBranching();
}

SVModel::SVModel(SVModel& other) : Gecode::Space(other), rnd(other.rnd) {
    updateVariables(intVars, other.intVars);
    updateVariables(intArrayVars, other.intArrayVars);
    updateVariables(floatVars, other.floatVars);
    updateVariables(floatArrayVars, other.floatArrayVars);
    updateVariables(boolVars, other.boolVars);
    updateVariables(boolArrayVars, other.boolArrayVars);
    updateVariables(internalIntVars, other.internalIntVars);
    updateVariables(internalFloatVars, other.internalFloatVars);
    updateVariables(internalBoolVars, other.internalBoolVars);

    updateVariables(globalIntVars, other.globalIntVars);
    updateVariables(globalFloatVars, other.globalFloatVars);
    updateVariables(globalBoolVars, other.globalBoolVars);

    evaluationContext = other.evaluationContext;

    enumTypes = other.enumTypes;
    globalVarInfo = other.globalVarInfo;

    varInfo = other.varInfo;
    dynamicArrayMaxSizes = other.dynamicArrayMaxSizes;
}

Gecode::Space* SVModel::copy() {
    return new SVModel(*this);
}

bool SVModel::isConsistent() const {
    return checkVariables(intVars, "Integer") &&
           checkVariables(floatVars, "Float") &&
           checkVariables(boolVars, "Boolean") &&
           checkArrayVariables(intArrayVars, "Integer Array") &&
           checkArrayVariables(floatArrayVars, "Float Array") &&
           checkArrayVariables(boolArrayVars, "Boolean Array");
}

Gecode::IntVar* SVModel::findIntVar(const std::string& varName) {
    auto* var = findVariable(intVars, internalIntVars, intArrayVars, varName);
    if (var) return var;
    
    if (globalIntVars.count(varName)) {
        return &globalIntVars[varName];
    }
    
    return nullptr;
}

Gecode::FloatVar* SVModel::findFloatVar(const std::string& varName) {
    auto* var = findVariable(floatVars, internalFloatVars, floatArrayVars, varName);
    if (var) return var;

    if (globalFloatVars.count(varName)) {
        return &globalFloatVars[varName];
    }
    return nullptr;
}

Gecode::BoolVar* SVModel::findBoolVar(const std::string& varName) {
    auto* var = findVariable(boolVars, internalBoolVars, boolArrayVars, varName);
    if (var) return var;

    if (globalBoolVars.count(varName)) {
        return &globalBoolVars[varName];
    }
    return nullptr;
}

void SVModel::setupRandomBranching() {
    Gecode::IntVarArgs sizeVars = collectSizeVariables();
    Gecode::IntVarArgs otherIntVars;
    Gecode::FloatVarArgs randFloatVars;
    Gecode::BoolVarArgs randBoolVars;

    collectRandVariables(intVars, otherIntVars);
    collectRandVariables(floatVars, randFloatVars);
    collectRandVariables(boolVars, randBoolVars);
    collectRandArrays(intArrayVars, otherIntVars);
    collectRandArrays(floatArrayVars, randFloatVars);
    collectRandArrays(boolArrayVars, randBoolVars);

    if (sizeVars.size() > 0) {
        if (debugMode) {
            std::cout << "Setting up random branching for " << sizeVars.size() << " dynamic array size variables" << std::endl;
        }
        Gecode::branch(*this, sizeVars,
            Gecode::INT_VAR_NONE(),
            Gecode::INT_VAL_RND(rnd));
    }

    // First setup distribution branching for variables with dist constraints
    setupDistributionBranching();
    
    // Setup random branching for variables that are marked as rand
    if (otherIntVars.size() > 0) {
        if (debugMode) {
            std::cout << "Setting up random branching for " << otherIntVars.size() << " integer variables" << std::endl;
        }
        Gecode::branch(*this, otherIntVars, 
            Gecode::INT_VAR_NONE(),
            Gecode::INT_VAL_RND(rnd));
    }
    
    if (randFloatVars.size() > 0) {
        if (debugMode) {
            std::cout << "Setting up random branching for " << randFloatVars.size() << " float variables" << std::endl;
        }
        Gecode::branch(*this, randFloatVars, 
            Gecode::FLOAT_VAR_RND(rnd),
            Gecode::FLOAT_VAL_SPLIT_RND(rnd));
    }
    
    if (randBoolVars.size() > 0) {
        if (debugMode) {
            std::cout << "Setting up random branching for " << randBoolVars.size() << " boolean variables" << std::endl;
        }
        Gecode::branch(*this, randBoolVars, 
            Gecode::BOOL_VAR_RND(rnd),
            Gecode::BOOL_VAL_RND(rnd));
    }
}

template<typename VarType>
void SVModel::updateVariables(std::map<std::string, VarType>& targetVars, const std::map<std::string, VarType>& sourceVars) {
    targetVars.clear();
    for (const auto& [name, var] : sourceVars) {
        targetVars[name].update(*this, const_cast<VarType&>(var));
    }
}

template<typename VarType>
bool SVModel::checkVariables(const std::map<std::string, VarType>& vars, const std::string& typeName) const {
    for (const auto& [name, var] : vars) {
        if (var.size() == 0) {
            if (debugMode) {
                std::cout << typeName << " variable " << name << " has empty domain!" << std::endl;
            }
            return false;
        }
    }
    return true;
}

template<typename VarArrayType>
bool SVModel::checkArrayVariables(const std::map<std::string, VarArrayType>& arrays, const std::string& typeName) const {
    for (const auto& [name, arr] : arrays) {
        for (int i = 0; i < arr.size(); i++) {
            if (arr[i].size() == 0) {
                if (debugMode) {
                    std::cout << typeName << " array variable " << name 
                              << "[" << i << "] has empty domain!" << std::endl;
                }
                return false;
            }
        }
    }
    return true;
}

template<typename VarType, typename VarArrayType>
VarType* SVModel::findVariable(
    std::map<std::string, VarType>& vars,
    std::map<std::string, VarType>& internalVars,
    std::map<std::string, VarArrayType>& arrayVars,
    const std::string& varName) {
    
    if (vars.count(varName)) {
        return &vars[varName];
    } else if (internalVars.count(varName)) {
        return &internalVars[varName];
    } else if (varName.find('[') != std::string::npos) {
        auto [arrayName, index] = parseArrayElementName(varName);
        if (arrayVars.count(arrayName) && index >= 0 && index < arrayVars[arrayName].size()) {
            return &arrayVars[arrayName][index];
        }
    }
    return nullptr;
}

Gecode::IntVarArgs SVModel::collectSizeVariables() {
    Gecode::IntVarArgs sizeVars;
    for (const auto& [name, var] : intVars) {
        if (name.find("_size") != std::string::npos) {
            sizeVars << var;
        }
    }
    return sizeVars;
}

template<typename VarType, typename VarArgs>
void SVModel::collectRandVariables(const std::map<std::string, VarType>& vars, VarArgs& args) {
    for (const auto& [name, var] : vars) {
        // Do not check varInfo because internal variables may not be listed there
        if (name.find("_size") == std::string::npos &&
            !distributionConstraints.count(name)) {
            args << var;
        }
    }
}

template<typename VarArrayType, typename VarArgs>
void SVModel::collectRandArrays(const std::map<std::string, VarArrayType>& arrays, VarArgs& args) {
    for (const auto& [name, arr] : arrays) {
        if (varInfo.count(name)) {
            for (int i = 0; i < arr.size(); i++) {
                std::string elementName = name + "[" + std::to_string(i) + "]";
                if (!distributionConstraints.count(elementName)) {  // Only add if no dist constraint
                    args << arr[i];
                }
            }
        }
    }
}

std::pair<int, int> SVModel::parseRange(const std::string& range, int arraySize) {
    int startIdx = 0;
    int endIdx = arraySize - 1;
    
    // Remove brackets and parse
    std::string cleanRange = range;
    if (cleanRange.front() == '[') cleanRange = cleanRange.substr(1);
    if (cleanRange.back() == ']') cleanRange = cleanRange.substr(0, cleanRange.length() - 1);
    
    size_t colonPos = cleanRange.find(':');
    if (colonPos != std::string::npos) {
        try {
            startIdx = std::stoi(cleanRange.substr(0, colonPos));
            endIdx = std::stoi(cleanRange.substr(colonPos + 1));
        } catch (const std::exception& e) {
            if (debugMode) {
                std::cout << "        Warning: Could not parse range '" << range << "', using default [0:" << (arraySize-1) << "]" << std::endl;
            }
        }
    }
    
    return {startIdx, endIdx};
}

std::pair<std::string, int> SVModel::parseArrayElementName(const std::string& elementName) {
    size_t bracketPos = elementName.find('[');
    if (bracketPos == std::string::npos) {
        return {"", -1};
    }
    
    std::string arrayName = elementName.substr(0, bracketPos);
    std::string indexStr = elementName.substr(bracketPos + 1);
    indexStr = indexStr.substr(0, indexStr.find(']'));
    
    try {
        int index = std::stoi(indexStr);
        return {arrayName, index};
    } catch (const std::exception&) {
        return {arrayName, -1};
    }
}

std::string SVModel::invertComparisonOperator(const std::string& op) {
    if (op == "Equality") return "Equality";
    if (op == "Inequality") return "Inequality";
    if (op == "LessThan") return "GreaterThan";
    if (op == "LessThanEqual") return "GreaterThanEqual";
    if (op == "GreaterThan") return "LessThan";
    if (op == "GreaterThanEqual") return "LessThanEqual";
    return op;
}

bool SVModel::evaluateConstantComparison(const VariableValue& left, const std::string& op, const VariableValue& right) {
    if (!left.hasValue() || !right.hasValue()) {
        return true; // Default to true for invalid values
    }
    
    if (op == "Equality") return left == right;
    if (op == "Inequality") return left != right;
    if (op == "LessThan") return left < right;
    if (op == "LessThanEqual") return left <= right;
    if (op == "GreaterThan") return left > right;
    if (op == "GreaterThanEqual") return left >= right;
    return true; // Default to true for unknown operators
}

void SVModel::createGlobalVariables(const std::map<std::string, Variable>& globals) {
    for (const auto& [name, globalVar] : globals) {
        switch (globalVar.variableType) {
            case VariableType::INTEGER:
                globalIntVars[name] = Gecode::IntVar(*this, 
                    globalVar.intRange.minValue, globalVar.intRange.maxValue);
                break;
            case VariableType::FLOAT:
                globalFloatVars[name] = Gecode::FloatVar(*this, 
                    globalVar.floatRange.minValue, globalVar.floatRange.maxValue);
                break;
            case VariableType::BOOLEAN:
                globalBoolVars[name] = Gecode::BoolVar(*this, 0, 1);
                break;
        }
        
        if (debugMode) {
            std::cout << "Created global variable: " << name << std::endl;
        }
    }
}

void SVModel::buildEvaluationContext() {
    if (debugMode) {
        std::cout << "\n=== Building Evaluation Context ===" << std::endl;
    }
    
    // Step 1: Add enum members
    for (const auto& [enumName, enumType] : enumTypes) {
        for (const auto& [memberName, memberValue] : enumType.members) {
            evaluationContext[memberName] = VariableValue(memberValue);
            
            if (debugMode) {
                std::cout << "  Enum: " << memberName << " = " << memberValue 
                          << " (from " << enumName << ")" << std::endl;
            }
        }
    }
    
    // Step 2: Add global variables with initializer
    for (const auto& [name, globalVar] : globalVarInfo) {
        if (globalVar.initializer && globalVar.initializer->canEvaluate()) {
            VariableValue val = globalVar.initializer->evaluate(evaluationContext);
            if (val.hasValue()) {
                evaluationContext[name] = val;
                
                if (debugMode) {
                    std::cout << "  Global: " << name << " = " << val.toString() << std::endl;
                }
            }
        }
    }
    
    // Step 3: Add NON-RAND properties with initializer
    // IMPORTANT: Only NON-rand variables, because rand ones do not have deterministic values
    for (const auto& [name, prop] : varInfo) {
        // Skip if rand or randc
        if (prop.randMode == "Rand" || prop.randMode == "RandC") {
            continue;
        }
        
        if (prop.initializer && prop.initializer->canEvaluate()) {
            // Evaluate recursively using the context already built
            VariableValue val = prop.initializer->evaluate(evaluationContext);
            if (val.hasValue()) {
                evaluationContext[name] = val;
                
                if (debugMode) {
                    std::cout << "  Property: " << name << " = " << val.toString() << std::endl;
                }
            }
        }
    }
    
    if (debugMode) {
        std::cout << "=== Context built with " << evaluationContext.size() 
                  << " values ===" << std::endl;
    }
}